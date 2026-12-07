#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int senderIntervalMs = 2;
constexpr double replyTimeoutMs = 1500.0;   // per request
constexpr double quietAfterInputMs = 20.0;  // nothing goes out while the unit is still talking
constexpr double retryPauseMs = 500.0;     // before each request of a backup retry round
constexpr int maxBackupRounds = 5;
constexpr double afterAnswerMs = 150.0;     // the JP-8000 ignores a request sent ~40 ms after its answer
constexpr int maxRun = 16;                  // bytes per live-edit DT1

namespace StateIDs
{
const juce::Identifier image { "image" }, lastRead { "lastRead" }, known { "soundKnown" }, part { "editPart" };
}

juce::String findDevice (const juce::Array<juce::MidiDeviceInfo>& devices, const juce::String& id, const juce::String& name)
{
    for (const auto& d : devices)
        if (id.isNotEmpty() && d.identifier == id)
            return d.identifier;
    for (const auto& d : devices)
        if (name.isNotEmpty() && d.name == name)
            return d.identifier;
    // Nothing chosen yet: a port named after the unit.
    if (id.isEmpty() && name.isEmpty())
        for (const auto& d : devices)
            if (d.name.toLowerCase().removeCharacters (" -").contains ("jp80"))
                return d.identifier;
    return {};
}

juce::MidiMessage toMidi (const jp::Bytes& b) { return juce::MidiMessage (b.data(), (int) b.size()); }

// The performance as one flat block: common, part U, part L, patch U, patch L.
constexpr int flatBytes = jp::Library::perfImageBytes;
void toFlat (const jp::Performance& p, uint8_t* out)
{
    std::memcpy (out, p.common.data(), jp::commonBytes);
    out += jp::commonBytes;
    for (int i = 0; i < 2; ++i) { std::memcpy (out, p.part[(size_t) i].data(), jp::partBytes); out += jp::partBytes; }
    for (int i = 0; i < 2; ++i) { std::memcpy (out, p.patch[(size_t) i].data(), jp::patchBytes); out += jp::patchBytes; }
}
void fromFlat (jp::Performance& p, const uint8_t* in)
{
    std::memcpy (p.common.data(), in, jp::commonBytes);
    in += jp::commonBytes;
    for (int i = 0; i < 2; ++i) { std::memcpy (p.part[(size_t) i].data(), in, jp::partBytes); in += jp::partBytes; }
    for (int i = 0; i < 2; ++i) { std::memcpy (p.patch[(size_t) i].data(), in, jp::patchBytes); in += jp::patchBytes; }
}
juce::String perfToHex (const jp::Performance& p)
{
    std::array<uint8_t, flatBytes> b {};
    toFlat (p, b.data());
    return juce::String::toHexString (b.data(), flatBytes, 0);
}
bool perfFromHex (const juce::String& s, jp::Performance& p)
{
    juce::MemoryBlock mb;
    mb.loadFromHexString (s);
    if ((int) mb.getSize() != flatBytes)
        return false;
    fromFlat (p, static_cast<const uint8_t*> (mb.getData()));
    return true;
}

// Values marked # in the manual take two bytes: an edit must send both.
int pairStart (jp::Location::Kind kind, int off)
{
    if (kind == jp::Location::perfPatch || kind == jp::Location::userPatch)
    {
        if (off >= 0x4a && off < 0x118) return off - ((off - 0x4a) & 1);
        if (off == 0x119 || off == 0x11a) return 0x119;
        if (off >= 0x11c && off < 0x16c) return off - ((off - 0x11c) & 1);
    }
    if (kind == jp::Location::perfCommon && off >= 0x20 && off < 0x24)
        return off - (off & 1);
    return -1;
}

juce::String hexLine (const uint8_t* p, int n)
{
    juce::String s;
    for (int i = 0; i < juce::jmin (n, 40); ++i)
        s << juce::String::toHexString ((int) p[i]).paddedLeft ('0', 2).toUpperCase() << " ";
    if (n > 40)
        s << "... (" << n << " bytes)";
    return s.trimEnd();
}
} // namespace

//==============================================================================

JpProcessor::JpProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "JP8000State", createLayout())
{
    for (int i = 0; i < jp::numParams; ++i)
    {
        values.push_back (apvts.getRawParameterValue (jp::params[i].id));
        apvts.addParameterListener (jp::params[i].id, this);
    }

    juce::PropertiesFile::Options options;
    options.applicationName = "JP-8000 Editor";
    options.folderName = "Slopebox Audio";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);
    auto* settings = appProperties.getUserSettings();
    deviceIdCached = juce::jlimit (17, 32, settings->getIntValue ("deviceId", 17));
    modelCached = juce::jlimit (0, 1, settings->getIntValue ("model", 0));
    totalRecall = settings->getBoolValue ("totalRecall", false);
    followProgramChange = settings->getBoolValue ("followProgramChange", false);

    // A neutral image until GET: parameter defaults in both patches.
    for (int part = 0; part < 2; ++part)
    {
        for (int i = 0; i < jp::numParams; ++i)
            if (jp::params[i].area != jp::Area::system)
                writeParam (image, system, i, part, jp::params[i].def);
        jp::setName (image.patch[(size_t) part].data(), "INIT PATCH");
    }
    jp::setName (image.common.data(), "INIT PERFORM");
    lastSent = lastRead = image;

    library = std::make_unique<jp::Library>();
    libraryB = std::make_unique<jp::Library>();
    // The banks on show: the latest backup, and the last bank opened on the right.
    {
        const juce::File right (appProperties.getUserSettings()->getValue ("bankRight"));
        if (right.getFileName() == "Patches" || right == getPresetFolder())
            loadPresetFolderAsBank (1);
        else if (right.existsAsFile())
            loadBank (right, 1);
    }
    juce::Array<juce::File> backups;
    getDataFolder().getChildFile ("Backups").findChildFiles (backups, juce::File::findFiles, false, "Backup *.syx");
    backups.sort();
    if (! backups.isEmpty())
        loadBank (backups.getLast());

    openPortsFromState();
    juce::Timer::startTimerHz (30);
    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

JpProcessor::~JpProcessor()
{
    juce::HighResolutionTimer::stopTimer();
    juce::Timer::stopTimer();
    for (int i = 0; i < jp::numParams; ++i)
        apvts.removeParameterListener (jp::params[i].id, this);
    if (midiIn != nullptr)
        midiIn->stop();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiIn.reset();
    midiOut.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout JpProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < jp::numParams; ++i)
    {
        const auto& d = jp::params[i];
        const String prefix = d.area == jp::Area::system ? "System " : d.area == jp::Area::perf ? "Perf " : d.area == jp::Area::part ? "Part " : "";
        const auto* def = &d;
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { d.id, 1 }, prefix + d.label, d.min, d.max,
                                                         jlimit (d.min, d.max, d.def),
            AudioParameterIntAttributes().withStringFromValueFunction ([def] (int v, int)
            {
                if (def->values != nullptr && v >= 0)
                    for (int k = 0; def->values[k] != nullptr; ++k)
                        if (k == v)
                            return String (def->values[k]);
                return String (v);
            })));
    }
    return layout;
}

bool JpProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void JpProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // No audio: the JP-8000 comes back through the audio interface.
    buffer.clear();
    midi.clear();
}

double JpProcessor::now() const { return testNowMs >= 0.0 ? testNowMs : juce::Time::getMillisecondCounterHiRes(); }

//==============================================================================
// Parameters <-> image

int JpProcessor::paramIndex (const juce::String& id)
{
    for (int i = 0; i < jp::numParams; ++i)
        if (id == jp::params[i].id)
            return i;
    return -1;
}

int JpProcessor::readParam (const jp::Performance& p, const jp::System& s, int idx, int part) const
{
    const auto& d = jp::params[idx];
    const uint8_t* b = nullptr;
    switch (d.area)
    {
        case jp::Area::patch:  b = p.patch[(size_t) part].data() + d.index; break;
        case jp::Area::perf:   b = p.common.data() + d.index; break;
        case jp::Area::part:   b = p.part[(size_t) part].data() + d.index; break;
        case jp::Area::system: b = s.data() + d.index; break;
    }
    return d.twoBytes ? jp::get2 (b) : (int) *b;
}

void JpProcessor::writeParam (jp::Performance& p, jp::System& s, int idx, int part, int raw)
{
    const auto& d = jp::params[idx];
    raw = juce::jlimit (d.min, d.max, raw);
    uint8_t* b = nullptr;
    switch (d.area)
    {
        case jp::Area::patch:  b = p.patch[(size_t) part].data() + d.index; break;
        case jp::Area::perf:   b = p.common.data() + d.index; break;
        case jp::Area::part:   b = p.part[(size_t) part].data() + d.index; break;
        case jp::Area::system: b = s.data() + d.index; break;
    }
    if (d.twoBytes)
        jp::set2 (b, raw);
    else
        *b = (uint8_t) raw;
}

jp::Address JpProcessor::addressOf (int idx, int part) const
{
    const auto& d = jp::params[idx];
    switch (d.area)
    {
        case jp::Area::patch:  return jp::addOffset (jp::patchInPerfAddr (jp::tempPerf, part), d.index);
        case jp::Area::perf:   return jp::addOffset (jp::tempPerf, d.index);
        case jp::Area::part:   return jp::addOffset (jp::partAddr (jp::tempPerf, part), d.index);
        case jp::Area::system: return jp::addOffset (jp::systemAddr, d.index);
    }
    return 0;
}

int JpProcessor::getValue (int idx) const
{
    if (idx < 0 || idx >= jp::numParams)
        return 0;
    return juce::roundToInt (values[(size_t) idx]->load());
}

void JpProcessor::setValue (int idx, int raw)
{
    if (idx < 0 || idx >= jp::numParams)
        return;
    if (auto* p = apvts.getParameter (jp::params[idx].id))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (jp::params[idx].min, jp::params[idx].max, raw)));
}

juce::String JpProcessor::valueText (int idx, int raw) const
{
    if (idx < 0 || idx >= jp::numParams)
        return {};
    const auto& d = jp::params[idx];
    if (d.values != nullptr && raw >= 0)
        for (int k = 0; d.values[k] != nullptr; ++k)
            if (k == raw)
                return d.values[k];
    return juce::String (raw);
}

// A host or panel change: into the image; the sender sends what differs from what the unit has.
void JpProcessor::parameterChanged (const juce::String& id, float value)
{
    if (applying.load())
        return;
    const int idx = paramIndex (id);
    if (idx < 0)
        return;
    const juce::SpinLock::ScopedLockType lock (imageLock);
    writeParam (image, system, idx, editPart.load(), juce::roundToInt (value));
}

void JpProcessor::applyImage()
{
    jp::Performance p;
    jp::System s;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        p = image;
        s = system;
    }
    applying = true;
    const int part = editPart.load();
    for (int i = 0; i < jp::numParams; ++i)
        if (auto* prm = apvts.getParameter (jp::params[i].id))
        {
            const int v = juce::jlimit (jp::params[i].min, jp::params[i].max, readParam (p, s, i, part));
            const float norm = prm->convertTo0to1 ((float) v);
            if (std::abs (prm->getValue() - norm) > 1.0e-6f)
                prm->setValueNotifyingHost (norm);
        }
    applying = false;
    sendChangeMessage();
}

jp::Performance JpProcessor::getPerformance() const
{
    const juce::SpinLock::ScopedLockType lock (imageLock);
    return image;
}

jp::System JpProcessor::getSystem() const
{
    const juce::SpinLock::ScopedLockType lock (imageLock);
    return system;
}

juce::String JpProcessor::getPatchName (int part) const
{
    const juce::SpinLock::ScopedLockType lock (imageLock);
    return jp::nameOf (image.patch[(size_t) juce::jlimit (0, 1, part)].data());
}

juce::String JpProcessor::getPerformanceName() const
{
    const juce::SpinLock::ScopedLockType lock (imageLock);
    return jp::nameOf (image.common.data());
}

void JpProcessor::setPatchName (const juce::String& s)
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        jp::setName (image.patch[(size_t) editPart.load()].data(), s.toStdString());
    }
    sendChangeMessage();
}

void JpProcessor::setPerformanceName (const juce::String& s)
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        jp::setName (image.common.data(), s.toStdString());
    }
    sendChangeMessage();
}

int JpProcessor::getPartValue (int part, int offset) const
{
    if (offset < 0 || offset >= jp::partBytes)
        return 0;
    const juce::SpinLock::ScopedLockType lock (imageLock);
    return image.part[(size_t) juce::jlimit (0, 1, part)][(size_t) offset];
}

void JpProcessor::setPartValue (int part, int offset, int raw)
{
    if (offset < 0 || offset >= jp::partBytes)
        return;
    part = juce::jlimit (0, 1, part);
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        image.part[(size_t) part][(size_t) offset] = (uint8_t) juce::jlimit (0, 127, raw);
    }
    if (part == editPart.load())
        applyImage();
    else
        sendChangeMessage();
}

int JpProcessor::getSystemValue (int offset) const
{
    if (offset < 0 || offset >= jp::systemBytes)
        return 0;
    const juce::SpinLock::ScopedLockType lock (imageLock);
    return system[(size_t) offset];
}

void JpProcessor::setSystemValue (int offset, int raw)
{
    if (offset < 0 || offset >= jp::systemBytes)
        return;
    if (! systemKnown.load())
    {
        status ("Read the system settings first (UTILITIES, GET)");
        return;
    }
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        system[(size_t) offset] = (uint8_t) juce::jlimit (0, 127, raw);
    }
    applyImage();
}

//==============================================================================
// Settings and MIDI ports

void JpProcessor::setOutputPort (const juce::String& identifier)
{
    std::unique_ptr<juce::MidiOutput> port;
    juce::String name;
    if (identifier.isNotEmpty())
        if ((port = juce::MidiOutput::openDevice (identifier)) != nullptr)
            name = port->getName();
    {
        const juce::SpinLock::ScopedLockType lock (portLock);
        std::swap (midiOut, port);
    }
    outPortId = identifier;
    outPortName = name;
    rememberSettings();
    sendChangeMessage();
}

void JpProcessor::setInputPort (const juce::String& identifier)
{
    if (midiIn != nullptr)
        midiIn->stop();
    {
        const juce::SpinLock::ScopedLockType lock (portLock);
        midiIn.reset();
    }
    juce::String name;
    if (identifier.isNotEmpty())
        if (auto port = juce::MidiInput::openDevice (identifier, this))
        {
            name = port->getName();
            port->start();
            const juce::SpinLock::ScopedLockType lock (portLock);
            midiIn = std::move (port);
        }
    inPortId = identifier;
    inPortName = name;
    rememberSettings();
    sendChangeMessage();
}

bool JpProcessor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }
bool JpProcessor::isInputOpen() const { return midiIn != nullptr || testSink != nullptr; }

// Plug-in validators load the plug-in and move every parameter: with the hardware ports open that
// could send SysEx to the unit, so under a validator no port is ever opened.
bool JpProcessor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval") || host.contains ("_test") || host.contains ("_snapshot");
}

void JpProcessor::openPortsFromState()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    setOutputPort (findDevice (juce::MidiOutput::getAvailableDevices(), s->getValue ("outPort"), s->getValue ("outPortName")));
    setInputPort (findDevice (juce::MidiInput::getAvailableDevices(), s->getValue ("inPort"), s->getValue ("inPortName")));
}

void JpProcessor::rememberSettings()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    s->setValue ("outPort", outPortId);
    s->setValue ("outPortName", outPortName);
    s->setValue ("inPort", inPortId);
    s->setValue ("inPortName", inPortName);
    s->setValue ("deviceId", deviceIdCached.load());
    s->setValue ("model", modelCached.load());
    s->setValue ("totalRecall", totalRecall);
    s->setValue ("followProgramChange", followProgramChange);
    s->saveIfNeeded();
}

void JpProcessor::setDeviceId (int id)
{
    deviceIdCached = juce::jlimit (17, 32, id);
    rememberSettings();
    sendChangeMessage();
}

void JpProcessor::setModel (jp::Model m)
{
    modelCached = (int) m;
    rememberSettings();
    sendChangeMessage();
}

void JpProcessor::setTotalRecall (bool b)
{
    totalRecall = b;
    rememberSettings();
}

void JpProcessor::setFollowProgramChange (bool b)
{
    followProgramChange = b;
    rememberSettings();
}

void JpProcessor::setEditPart (int p)
{
    p = juce::jlimit (0, 1, p);
    if (p == editPart.load())
        return;
    editPart = p;
    {
        // Panel Select on the unit follows, so its knobs edit the same part.
        const juce::SpinLock::ScopedLockType lock (imageLock);
        image.common[0x12] = (uint8_t) p;
    }
    applyImage();
}

void JpProcessor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

//==============================================================================
// Sending

void JpProcessor::send (const juce::MidiMessage& m)
{
    {
        const juce::SpinLock::ScopedLockType lock (portLock);
        if (testSink != nullptr)
            testSink (m);
        else if (midiOut != nullptr)
            midiOut->sendMessageNow (m);
        else
            return;
    }
    midiOutActivity = true;
    monitor (true, m.getRawData(), m.getRawDataSize());
}

void JpProcessor::queue (const jp::Bytes& msg)
{
    const juce::ScopedLock sl (queueLock);
    Out o;
    o.msg = msg;
    outQueue.push_back (std::move (o));
}

void JpProcessor::queueRequest (jp::Address a, int size, int tag)
{
    const juce::ScopedLock sl (queueLock);
    Out o;
    o.msg = jp::rq1 (device(), a, size);
    o.awaitFrom = a;
    o.awaitSize = size;
    o.tag = tag;
    outQueue.push_back (std::move (o));
    ++pending[(size_t) tag];
}

void JpProcessor::queueBlock (jp::Address a, const uint8_t* data, int size)
{
    // At most 256 data bytes per DT1 (a whole patch is one message), each followed by the pause.
    for (int off = 0; off < size; off += 256)
        queue (jp::dt1 (device(), jp::addOffset (a, off), data + off, (size_t) juce::jmin (256, size - off)));
}

void JpProcessor::queuePerformance (jp::Address base, const jp::Performance& p)
{
    const auto m = getModel();
    queueBlock (jp::commonAddr (base), p.common.data(), jp::commonSize (m));
    for (int part = 0; part < 2; ++part)
        queueBlock (jp::partAddr (base, part), p.part[(size_t) part].data(), jp::partSize (m));
    // Patches last: a part's patch bank/number may load a stored patch, the image then overrides it.
    for (int part = 0; part < 2; ++part)
        queueBlock (jp::patchInPerfAddr (base, part), p.patch[(size_t) part].data(), jp::patchSize (m));
}

void JpProcessor::finishRequest (bool answered)
{
    awaiting = false;
    if (! answered && current.tries < 1)
    {
        // Once more, right away, before giving up on it.
        auto again = current;
        ++again.tries;
        outQueue.push_front (again);
        current = {};
        return;
    }
    if (current.tag > tagNone)
    {
        --pending[(size_t) current.tag];
        if (! answered)
        {
            ++failed[(size_t) current.tag];
            if (current.tag == tagBackup)
                backup.retry.push_back (current);
        }
    }
    current = {};
}

void JpProcessor::senderTick (double nowMs)
{
    if (! isOutputOpen())
        return;
    {
        const juce::ScopedLock sl (queueLock);
        if (awaiting)
        {
            if (nowMs < awaitUntilMs)
                return;
            finishRequest (false);   // no answer: go on, the operation reports it
        }
    }
    if (nowMs < nextSendMs || nowMs < lastInMs.load() + quietAfterInputMs)
        return;

    Out next;
    {
        const juce::ScopedLock sl (queueLock);
        if (! outQueue.empty())
        {
            if (outQueue.front().pauseMs > 0.0)
            {
                // A request asked again: give the unit a longer rest before it.
                nextSendMs = nowMs + outQueue.front().pauseMs;
                outQueue.front().pauseMs = 0.0;
                return;
            }
            next = std::move (outQueue.front());
            outQueue.pop_front();
            if (next.awaitSize > 0)
            {
                awaiting = true;
                awaitFrom = next.awaitFrom;
                awaitSize = next.awaitSize;
                awaitHave.assign ((size_t) next.awaitSize, false);
                current = next;
                awaitUntilMs = nowMs + (double) next.msg.size() * 0.32 + replyTimeoutMs;
            }
        }
    }
    if (! next.msg.empty())
    {
        send (toMidi (next.msg));
        // 3125 bytes/s on the cable, then a pause for the unit.
        nextSendMs = nowMs + (double) next.msg.size() * 0.32 + gapMs;
        return;
    }
    if (applying.load() || getting)
        return;

    // Live edits: the first run of bytes that differ from what the unit holds, as one DT1.
    const auto m = getModel();
    struct Region { jp::Address a; jp::Location::Kind kind; uint8_t* img; uint8_t* sent; int size; };
    jp::Bytes msg;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        std::vector<Region> regions;
        if (soundKnown.load())
        {
            regions.push_back ({ jp::commonAddr (jp::tempPerf), jp::Location::perfCommon, image.common.data(), lastSent.common.data(), jp::commonSize (m) });
            for (int part = 0; part < 2; ++part)
                regions.push_back ({ jp::partAddr (jp::tempPerf, part), jp::Location::perfPart, image.part[(size_t) part].data(),
                                     lastSent.part[(size_t) part].data(), jp::partSize (m) });
            for (int part = 0; part < 2; ++part)
                regions.push_back ({ jp::patchInPerfAddr (jp::tempPerf, part), jp::Location::perfPatch, image.patch[(size_t) part].data(),
                                     lastSent.patch[(size_t) part].data(), jp::patchSize (m) });
        }
        if (systemKnown.load())
            regions.push_back ({ jp::systemAddr, jp::Location::system, system.data(), systemSent.data(), jp::systemSize (m) });
        for (auto& r : regions)
        {
            int i = 0;
            while (i < r.size && r.img[i] == r.sent[i])
                ++i;
            if (i == r.size)
                continue;
            int start = i;
            if (const int ps = pairStart (r.kind, i); ps >= 0)
                start = ps;
            int end = i + 1;
            while (end < r.size && end - start < maxRun && r.img[end] != r.sent[end])
                ++end;
            if (const int ps = pairStart (r.kind, end - 1); ps >= 0)
                end = juce::jmin (r.size, ps + 2);
            msg = jp::dt1 (device(), jp::addOffset (r.a, start), r.img + start, (size_t) (end - start));
            std::memcpy (r.sent + start, r.img + start, (size_t) (end - start));
            break;
        }
    }
    if (! msg.empty())
    {
        send (toMidi (msg));
        nextSendMs = nowMs + (double) msg.size() * 0.32 + gapMs;
    }
}

//==============================================================================
// Actions (message thread)

void JpProcessor::requestGet()
{
    if (! isOutputOpen() || ! isInputOpen())
    {
        status ("GET needs both MIDI ports: choose the ports to the JP-8000");
        return;
    }
    if (getting)
        return;
    const auto m = getModel();
    incoming = {};
    getting = true;
    queueRequest (jp::commonAddr (jp::tempPerf), jp::commonSize (m), tagGet);
    for (int part = 0; part < 2; ++part)
        queueRequest (jp::partAddr (jp::tempPerf, part), jp::partSize (m), tagGet);
    for (int part = 0; part < 2; ++part)
        queueRequest (jp::patchInPerfAddr (jp::tempPerf, part), jp::patchSize (m), tagGet);
    status ("GET: reading the performance and both patches");
}

void JpProcessor::checkGet()
{
    int left = 0, fails = 0;
    {
        const juce::ScopedLock sl (queueLock);
        left = pending[tagGet];
        fails = failed[tagGet];
        if (left == 0)
            failed[tagGet] = 0;
    }
    if (! getting || left > 0)
        return;
    getting = false;
    const auto m = getModel();
    bool complete = incoming.tempHasPatch (0) && incoming.tempHasPatch (1);
    for (int i = 0; i < jp::commonSize (m) && complete; ++i)
        complete = incoming.tempHave[(size_t) i];
    for (int part = 0; part < 2 && complete; ++part)
        for (int i = 0; i < jp::partSize (m) && complete; ++i)
            complete = incoming.tempHave[(size_t) (jp::commonBytes + part * jp::partBytes + i)];
    if (! complete)
    {
        status (fails > 0 ? "No answer to GET: check MIDI IN, the Device ID (17) and Rx Exclusive on the JP-8000"
                          : "GET incomplete: some data did not arrive");
        return;
    }
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        // Bytes the model does not have (JP-8080 extras on a JP-8000) keep their old value.
        auto got = incoming.temp;
        for (int part = 0; part < 2; ++part)
            for (int i = jp::patchSize (m); i < jp::patchBytes; ++i)
                got.patch[(size_t) part][(size_t) i] = image.patch[(size_t) part][(size_t) i];
        // UNDO goes back to the sound as the unit had it before the editor changed it: a GET that only
        // reads back the editor's own edits keeps that reference.
        const bool ownEdits = soundKnown.load() && got.patch == image.patch && got.common == image.common;
        image = lastSent = got;
        if (! ownEdits)
            lastRead = got;
        // Panel Select tells which part the unit's knobs edit: the editor follows it.
        if (got.common[0x12] <= 1)
            editPart = got.common[0x12];
    }
    soundKnown = true;
    applyImage();
    status ("Read: " + getPerformanceName() + " / Upper " + getPatchName (0) + " / Lower " + getPatchName (1));
}

void JpProcessor::requestSystem()
{
    if (! isOutputOpen() || ! isInputOpen())
    {
        status ("Reading the system needs both MIDI ports");
        return;
    }
    systemKnown = false;
    queueRequest (jp::systemAddr, jp::systemSize (getModel()), tagSystem);
}

void JpProcessor::sendToUnit()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the port to the JP-8000");
        return;
    }
    jp::Performance p;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        p = lastSent = image;
    }
    queuePerformance (jp::tempPerf, p);
    soundKnown = true;
    status ("Performance and both patches sent to the temporary area (not written)");
}

void JpProcessor::undoEdits()
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        image = lastRead;
        image.common[0x12] = (uint8_t) editPart.load();   // the panel stays on the part in edit
    }
    applyImage();   // the sender sends back what differs
    status ("Edits undone: the sound as read before the edits");
}

void JpProcessor::stepProgram (int delta, bool performance)
{
    if (! isOutputOpen() || ! isInputOpen())
    {
        status ("No MIDI ports: choose the ports to the JP-8000");
        return;
    }
    if (performance)
    {
        // System: performance bank (00) and number (01); the unit loads it into the temporary area.
        if (! systemKnown.load())
        {
            requestSystem();
            status ("Reading the system first: press again");
            return;
        }
        const int n = (getSystemValue (0x01) + delta + jp::userPerformances) % jp::userPerformances;
        const uint8_t data[2] = { (uint8_t) getSystemValue (0x00), (uint8_t) n };
        {
            const juce::SpinLock::ScopedLockType lock (imageLock);
            system[0x01] = systemSent[0x01] = (uint8_t) n;
        }
        queueBlock (jp::addOffset (jp::systemAddr, 0x00), data, 2);
        status ("Performance " + juce::String (jp::perfLabel (n)));
    }
    else
    {
        // Part: patch bank USER and number, for the part in edit.
        const int part = editPart.load();
        int bank = getPartValue (part, 0), number = getPartValue (part, 1);
        if (bank == 0)   // patch inside the performance: start from the user bank
            bank = 1;
        number = (number + delta + jp::userPatches) % jp::userPatches;
        const uint8_t data[2] = { (uint8_t) bank, (uint8_t) number };
        {
            const juce::SpinLock::ScopedLockType lock (imageLock);
            image.part[(size_t) part][0] = lastSent.part[(size_t) part][0] = (uint8_t) bank;
            image.part[(size_t) part][1] = lastSent.part[(size_t) part][1] = (uint8_t) number;
        }
        queueBlock (jp::partAddr (jp::tempPerf, part), data, 2);
        status ((part == 0 ? "Upper: patch " : "Lower: patch ") + juce::String (jp::patchLabel (number)));
    }
    regetAtMs = now() + 400.0;
}

//==============================================================================
// Backup and write

juce::String JpProcessor::busyText() const
{
    return backup.active ? "BACKUP is still running: wait for \"Backup saved\""
         : write.stage != Write::idle ? "WRITE is still running: wait for it to finish"
         : "GET is still running: wait for it to finish";
}

void JpProcessor::requestBackup()
{
    if (! isOutputOpen() || ! isInputOpen())
    {
        status ("BACKUP needs both MIDI ports");
        return;
    }
    if (isBusy())
    {
        status (busyText());
        return;
    }
    {
        const juce::ScopedLock sl (queueLock);
        backup = {};
    }
    backup.active = true;
    badMessages = 0;
    const auto m = getModel();
    // One request at a time, each waits for its answer.
    queueRequest (jp::systemAddr, jp::systemSize (m), tagBackup);
    for (int n = 0; n < jp::userPatches; ++n)
        queueRequest (jp::userPatchAddr (n), jp::patchSize (m), tagBackup);
    for (int n = 0; n < jp::userPerformances; ++n)
    {
        const auto base = jp::userPerfAddr (n);
        queueRequest (jp::commonAddr (base), jp::commonSize (m), tagBackup);
        for (int part = 0; part < 2; ++part)
            queueRequest (jp::partAddr (base, part), jp::partSize (m), tagBackup);
        for (int part = 0; part < 2; ++part)
            queueRequest (jp::patchInPerfAddr (base, part), jp::patchSize (m), tagBackup);
    }
    {
        const juce::ScopedLock sl (queueLock);
        backup.total = pending[tagBackup];
    }
    status ("Backup: reading 128 patches and 64 performances (about a minute, do not play)");
}

float JpProcessor::getBackupProgress() const
{
    if (! backup.active || backup.total == 0)
        return 0.0f;
    const juce::ScopedLock sl (queueLock);
    return 1.0f - (float) pending[tagBackup] / (float) backup.total;
}

void JpProcessor::finishBackup()
{
    backup.active = false;
    int fails = 0;
    {
        const juce::ScopedLock sl (queueLock);
        fails = failed[tagBackup];
        failed[tagBackup] = 0;
    }
    if (backup.messages.empty())
    {
        status ("Backup: no answer from the unit (check MIDI IN and Device ID)");
        return;
    }
    const auto folder = getDataFolder().getChildFile ("Backups");
    folder.createDirectory();
    const auto file = folder.getChildFile ("Backup " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".syx");
    juce::MemoryBlock all;
    for (const auto& msg : backup.messages)
        all.append (msg.data(), msg.size());
    file.replaceWithData (all.getData(), all.getSize());
    loadBank (file);
    juce::ignoreUnused (fails);
    const int bad = badMessages.load();
    status ("Backup saved: " + file.getFileName() + " (" + juce::String (library->countPatches()) + "/128 patches, "
            + juce::String (library->countPerfs()) + "/64 performances"
            + (bad > 0 ? ", " + juce::String (bad) + " damaged messages from the unit)" : ")"));
}

void JpProcessor::writePatch (int slot)
{
    if (! isOutputOpen() || ! isInputOpen())
    {
        status ("WRITE needs both MIDI ports: the slot is read first and kept as a copy");
        return;
    }
    if (! soundKnown.load() || isBusy())
    {
        status ("WRITE: press GET (or SEND) first");
        return;
    }
    write = {};
    write.stage = Write::reading;
    write.slot = juce::jlimit (0, jp::userPatches - 1, slot);
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        write.patch = image.patch[(size_t) editPart.load()];
    }
    queueRequest (jp::userPatchAddr (write.slot), jp::patchSize (getModel()), tagWrite);
    status ("Write: reading " + juce::String (jp::patchLabel (write.slot)) + " first");
}

void JpProcessor::writePerformance (int slot)
{
    if (! isOutputOpen() || ! isInputOpen())
    {
        status ("WRITE needs both MIDI ports: the slot is read first and kept as a copy");
        return;
    }
    if (! soundKnown.load() || isBusy())
    {
        status ("WRITE: press GET (or SEND) first");
        return;
    }
    write = {};
    write.stage = Write::reading;
    write.isPerf = true;
    write.slot = juce::jlimit (0, jp::userPerformances - 1, slot);
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        write.perf = image;
    }
    const auto m = getModel();
    const auto base = jp::userPerfAddr (write.slot);
    queueRequest (jp::commonAddr (base), jp::commonSize (m), tagWrite);
    for (int part = 0; part < 2; ++part)
        queueRequest (jp::partAddr (base, part), jp::partSize (m), tagWrite);
    for (int part = 0; part < 2; ++part)
        queueRequest (jp::patchInPerfAddr (base, part), jp::patchSize (m), tagWrite);
    status ("Write: reading performance " + juce::String (jp::perfLabel (write.slot)) + " first");
}

void JpProcessor::checkWrite()
{
    if (write.stage == Write::idle)
        return;
    int left = 0;
    {
        const juce::ScopedLock sl (queueLock);
        left = pending[tagWrite];
        if (left == 0)
            failed[tagWrite] = 0;
    }
    if (left > 0)
        return;

    const auto m = getModel();
    const auto label = write.isPerf ? "performance " + juce::String (jp::perfLabel (write.slot))
                                    : "patch " + juce::String (jp::patchLabel (write.slot));
    jp::Library got;
    for (const auto& b : (write.stage == Write::reading ? write.before : write.after))
        if (auto p = jp::parse (b.data(), b.size()))
            got.add (*p);
    const bool complete = write.isPerf ? (got.hasPerf (write.slot) && got.perfHasPatch (write.slot, 0) && got.perfHasPatch (write.slot, 1))
                                       : got.hasPatch (write.slot);

    if (write.stage == Write::reading)
    {
        if (! complete)
        {
            status ("Write cancelled: the " + label + " did not arrive (check MIDI IN). Nothing was written.");
            write.stage = Write::idle;
            return;
        }
        // Keep the old contents, then store what the editor holds.
        const auto folder = getDataFolder().getChildFile ("Before write");
        folder.createDirectory();
        juce::MemoryBlock all;
        for (const auto& b : write.before)
            all.append (b.data(), b.size());
        folder.getChildFile (label + " " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".syx")
            .replaceWithData (all.getData(), all.getSize());

        if (write.isPerf)
        {
            const auto base = jp::userPerfAddr (write.slot);
            queuePerformance (base, write.perf);
            queueRequest (jp::commonAddr (base), jp::commonSize (m), tagWrite);
            for (int part = 0; part < 2; ++part)
                queueRequest (jp::partAddr (base, part), jp::partSize (m), tagWrite);
            for (int part = 0; part < 2; ++part)
                queueRequest (jp::patchInPerfAddr (base, part), jp::patchSize (m), tagWrite);
        }
        else
        {
            queueBlock (jp::userPatchAddr (write.slot), write.patch.data(), jp::patchSize (m));
            queueRequest (jp::userPatchAddr (write.slot), jp::patchSize (m), tagWrite);
        }
        write.stage = Write::verifying;
        status ("Write: storing " + label + " (old contents kept in Before write)");
        return;
    }

    // Read back and compare.
    bool same = complete;
    if (same && write.isPerf)
    {
        const auto& p = got.perfs[(size_t) write.slot];
        same = std::equal (p.common.begin(), p.common.begin() + jp::commonSize (m), write.perf.common.begin());
        for (int part = 0; part < 2 && same; ++part)
            same = std::equal (p.patch[(size_t) part].begin(), p.patch[(size_t) part].begin() + jp::patchSize (m), write.perf.patch[(size_t) part].begin());
    }
    else if (same)
        same = std::equal (got.patches[(size_t) write.slot].begin(), got.patches[(size_t) write.slot].begin() + jp::patchSize (m), write.patch.begin());
    if (same)
    {
        if (write.isPerf)
        {
            ++libraryRevision;
            library->perfs[(size_t) write.slot] = write.perf;
            library->perfHave[(size_t) write.slot].assign ((size_t) jp::Library::perfImageBytes, true);
        }
        else
        {
            ++libraryRevision;
            library->patches[(size_t) write.slot] = write.patch;
            library->patchHave[(size_t) write.slot].assign ((size_t) jp::patchBytes, true);
        }
    }
    status (same ? "Written and verified: " + label
                 : "Write sent, but the read-back of " + label + " differs (memory protect? check the unit)");
    write.stage = Write::idle;
    sendChangeMessage();
}

//==============================================================================
// Library, presets, files

static juce::File& dataFolderOverride()
{
    static juce::File f;
    return f;
}

void JpProcessor::setDataFolderForTest (const juce::File& folder) { dataFolderOverride() = folder; }

juce::File JpProcessor::getDataFolder() const
{
    if (dataFolderOverride() != juce::File())
        return dataFolderOverride();
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("JP-8000 Editor");
}

std::vector<jp::Bytes> JpProcessor::readSysexFile (const juce::File& f)
{
    std::vector<jp::Bytes> messages;
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb))
        return messages;
    if (mb.getSize() > 4 && std::memcmp (mb.getData(), "MThd", 4) == 0)
    {
        // Standard MIDI file: its SysEx events.
        juce::MemoryInputStream in (mb, false);
        juce::MidiFile mf;
        if (mf.readFrom (in))
            for (int tr = 0; tr < mf.getNumTracks(); ++tr)
                for (const auto* e : *mf.getTrack (tr))
                    if (e->message.isSysEx())
                    {
                        const auto* d = e->message.getRawData();
                        messages.emplace_back (d, d + e->message.getRawDataSize());
                    }
    }
    else
        messages = jp::splitSysex (static_cast<const uint8_t*> (mb.getData()), mb.getSize());
    return messages;
}

void JpProcessor::setLibrary (std::unique_ptr<jp::Library> l, const juce::String& source, const juce::File& file, int side)
{
    side &= 1;
    (side ? libraryB : library) = std::move (l);
    librarySource[(size_t) side] = source;
    libraryFile[(size_t) side] = file;
    ++libraryRevision;
    libraryModified[(size_t) side] = false;
    if (side == 1 && appProperties.getUserSettings() != nullptr)
        appProperties.getUserSettings()->setValue ("bankRight", file.getFullPathName());
    sendChangeMessage();
}

std::unique_ptr<jp::Library> JpProcessor::readBank (const juce::File& f)
{
    auto l = std::make_unique<jp::Library>();
    for (const auto& msg : readSysexFile (f))
        if (auto p = jp::parse (msg.data(), msg.size()))
            l->add (*p);

    // Half banks: AURA saves each 64-patch bank ("... Patch A" / "... Patch B") with the
    // addresses of A11-A88. A "B" file goes to B11-B88, and its "A" twin, when present,
    // fills A11-A88, so the pair opens as one 128-patch bank.
    const int half = jp::userPatches / 2;
    auto onlyFirstHalf = [half] (const jp::Library& b)
    {
        if (b.countPerfs() > 0 || b.countPatches() == 0) return false;
        for (int i = half; i < jp::userPatches; ++i)
            if (b.hasPatch (i)) return false;
        return true;
    };
    const auto stem = f.getFileNameWithoutExtension().trimEnd();
    const auto letter = stem.getLastCharacter();
    const bool lettered = stem.length() > 2 && juce::CharacterFunctions::isWhitespace (stem[stem.length() - 2]);
    if (lettered && (letter == 'A' || letter == 'B' || letter == 'a' || letter == 'b') && onlyFirstHalf (*l))
    {
        const bool isB = (letter == 'B' || letter == 'b');
        const auto twinName = stem.dropLastCharacters (1) + (isB ? (letter == 'B' ? "A" : "a") : (letter == 'A' ? "B" : "b"));
        auto twin = std::make_unique<jp::Library>();
        const auto twinFile = f.getSiblingFile (twinName + f.getFileExtension());
        if (twinFile.existsAsFile())
            for (const auto& msg : readSysexFile (twinFile))
                if (auto p = jp::parse (msg.data(), msg.size()))
                    twin->add (*p);
        const bool haveTwin = onlyFirstHalf (*twin);
        auto merged = std::make_unique<jp::Library>();
        const jp::Library* lowHalf = isB ? (haveTwin ? twin.get() : nullptr) : l.get();
        const jp::Library* highHalf = isB ? l.get() : (haveTwin ? twin.get() : nullptr);
        for (int i = 0; i < half; ++i)
        {
            if (lowHalf != nullptr && lowHalf->hasPatch (i))
            {
                merged->patches[(size_t) i] = lowHalf->patches[(size_t) i];
                merged->patchHave[(size_t) i] = lowHalf->patchHave[(size_t) i];
            }
            if (highHalf != nullptr && highHalf->hasPatch (i))
            {
                merged->patches[(size_t) (i + half)] = highHalf->patches[(size_t) i];
                merged->patchHave[(size_t) (i + half)] = highHalf->patchHave[(size_t) i];
            }
        }
        return merged;
    }

    if (l->countPatches() == 0 && l->countPerfs() == 0)
    {
        // A file with only a temporary sound (a single preset): show it as the first patch.
        int part = l->tempHasPatch (0) ? 0 : l->tempHasPatch (1) ? 1 : -1;
        if (part < 0)
            return nullptr;
        l->patches[0] = l->temp.patch[(size_t) part];
        l->patchHave[0].assign ((size_t) jp::patchBytes, true);
    }
    return l;
}

bool JpProcessor::loadBank (const juce::File& f, int side)
{
    auto l = readBank (f);
    if (l == nullptr)
    {
        status (f.getFileName() + ": no JP-8000 patch or performance in the file");
        return false;
    }
    const int patches = l->countPatches(), perfs = l->countPerfs();
    setLibrary (std::move (l), f.getFileNameWithoutExtension(), f, side);
    status ("Bank " + f.getFileName() + ": " + juce::String (patches) + " patches, " + juce::String (perfs) + " performances");
    return true;
}

bool JpProcessor::loadPresetFolderAsBank (int side)
{
    juce::Array<juce::File> files;
    getPresetFolder().findChildFiles (files, juce::File::findFiles, false, "*.syx");
    files.sort();
    auto l = std::make_unique<jp::Library>();
    int n = 0;
    for (const auto& f : files)
    {
        if (n >= jp::userPatches)
            break;
        if (auto one = readBank (f))
            for (int i = 0; i < jp::userPatches; ++i)
                if (one->hasPatch (i))
                {
                    l->patches[(size_t) n] = one->patches[(size_t) i];
                    l->patchHave[(size_t) n++].assign ((size_t) jp::patchBytes, true);
                    break;
                }
    }
    setLibrary (std::move (l), "Presets (" + juce::String (n) + " single patches)", getPresetFolder(), side);
    return n > 0;
}

bool JpProcessor::saveBank (const juce::File& f, int side)
{
    const auto m = getModel();
    const int dev = deviceIdCached.load() - 1;
    const auto& L = *lib (side);
    juce::MemoryBlock all;
    auto add = [&all] (const jp::Bytes& b) { all.append (b.data(), b.size()); };
    for (int n = 0; n < jp::userPatches; ++n)
        if (L.hasPatch (n))
            add (jp::dt1 (dev, jp::userPatchAddr (n), L.patches[(size_t) n].data(), (size_t) jp::patchSize (m)));
    for (int n = 0; n < jp::userPerformances; ++n)
        if (L.hasPerf (n))
        {
            const auto& p = L.perfs[(size_t) n];
            const auto base = jp::userPerfAddr (n);
            add (jp::dt1 (dev, jp::commonAddr (base), p.common.data(), (size_t) jp::commonSize (m)));
            for (int part = 0; part < 2; ++part)
                add (jp::dt1 (dev, jp::partAddr (base, part), p.part[(size_t) part].data(), (size_t) jp::partSize (m)));
            for (int part = 0; part < 2; ++part)
                if (L.perfHasPatch (n, part))
                    add (jp::dt1 (dev, jp::patchInPerfAddr (base, part), p.patch[(size_t) part].data(), (size_t) jp::patchSize (m)));
        }
    if (all.getSize() == 0 || ! f.replaceWithData (all.getData(), all.getSize()))
        return false;
    side &= 1;
    librarySource[(size_t) side] = f.getFileNameWithoutExtension();
    libraryFile[(size_t) side] = f;
    ++libraryRevision;
    libraryModified[(size_t) side] = false;
    if (side == 1)
        appProperties.getUserSettings()->setValue ("bankRight", f.getFullPathName());
    sendChangeMessage();
    return true;
}

void JpProcessor::loadLibraryPatch (int n, int side)
{
    const auto& L = *lib (side);
    if (n < 0 || n >= jp::userPatches || ! L.hasPatch (n))
        return;
    loadPatchData (L.patches[(size_t) n], jp::patchLabel (n));
}

void JpProcessor::loadPatchData (const jp::Patch& patch, const juce::String& label)
{
    const int part = editPart.load();
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        image.patch[(size_t) part] = patch;
        if (soundKnown.load())
            lastSent.patch[(size_t) part] = patch;
    }
    if (soundKnown.load() && isOutputOpen())
        queueBlock (jp::patchInPerfAddr (jp::tempPerf, part), patch.data(), jp::patchSize (getModel()));
    applyImage();
    status (label + " " + jp::nameOf (patch.data()) + (soundKnown.load() ? " sent to " : " loaded in ")
            + (part == 0 ? "Upper" : "Lower") + (soundKnown.load() ? " (not written)" : ": SEND plays it"));
}

void JpProcessor::loadLibraryPerformance (int n, int side)
{
    const auto& L = *lib (side);
    if (n < 0 || n >= jp::userPerformances || ! L.hasPerf (n))
        return;
    loadPerformanceData (L.perfs[(size_t) n], L.perfHasPatch (n, 0), L.perfHasPatch (n, 1), "Performance " + juce::String (jp::perfLabel (n)));
}

void JpProcessor::loadPerformanceData (const jp::Performance& perf, bool haveUpper, bool haveLower, const juce::String& label)
{
    auto p = perf;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        for (int part = 0; part < 2; ++part)
            if (! (part == 0 ? haveUpper : haveLower))
                p.patch[(size_t) part] = image.patch[(size_t) part];
        image = p;
        if (soundKnown.load())
            lastSent = p;
    }
    if (soundKnown.load() && isOutputOpen())
        queuePerformance (jp::tempPerf, p);
    applyImage();
    status (label + " " + jp::nameOf (p.common.data()) + (soundKnown.load() ? " sent (not written)" : " loaded: SEND plays it"));
}

void JpProcessor::copyPatch (const jp::Library& from, int n, int toSide, int to)
{
    if (n < 0 || n >= jp::userPatches || to < 0 || to >= jp::userPatches || ! from.hasPatch (n))
        return;
    const auto patch = from.patches[(size_t) n];   // from may be the destination
    const auto have = from.patchHave[(size_t) n];
    auto& L = *lib (toSide);
    L.patches[(size_t) to] = patch;
    L.patchHave[(size_t) to] = have;
    ++libraryRevision;
    libraryModified[(size_t) (toSide & 1)] = true;
    status (jp::nameOf (patch.data()) + " copied to " + jp::patchLabel (to) + ": SAVE BANK keeps it, WRITE stores it in the JP");
    sendChangeMessage();
}

void JpProcessor::copyPerformance (const jp::Library& from, int n, int toSide, int to)
{
    if (n < 0 || n >= jp::userPerformances || to < 0 || to >= jp::userPerformances || ! from.hasPerf (n))
        return;
    const auto perf = from.perfs[(size_t) n];
    const auto have = from.perfHave[(size_t) n];
    auto& L = *lib (toSide);
    L.perfs[(size_t) to] = perf;
    L.perfHave[(size_t) to] = have;
    ++libraryRevision;
    libraryModified[(size_t) (toSide & 1)] = true;
    status (jp::nameOf (perf.common.data()) + " copied to " + jp::perfLabel (to) + ": SAVE BANK keeps it");
    sendChangeMessage();
}

juce::StringArray JpProcessor::getExtraBankFolders()
{
    juce::StringArray a;
    a.addTokens (appProperties.getUserSettings()->getValue ("extraBankFolders"), "\n", {});
    a.removeEmptyStrings();
    return a;
}

void JpProcessor::setExtraBankFolders (const juce::StringArray& a)
{
    appProperties.getUserSettings()->setValue ("extraBankFolders", a.joinIntoString ("\n"));
    sendChangeMessage();
}

bool JpProcessor::savePreset (const juce::File& f) const
{
    jp::Patch patch;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        patch = image.patch[(size_t) editPart.load()];
    }
    const auto msg = jp::dt1 (deviceIdCached.load() - 1, jp::patchInPerfAddr (jp::tempPerf, 0), patch.data(), (size_t) jp::patchSize (getModel()));
    return f.replaceWithData (msg.data(), msg.size());
}

bool JpProcessor::loadPreset (const juce::File& f)
{
    jp::Library lib;
    for (const auto& msg : readSysexFile (f))
        if (auto p = jp::parse (msg.data(), msg.size()))
            lib.add (*p);
    const jp::Patch* found = nullptr;
    for (int part = 0; part < 2 && found == nullptr; ++part)
        if (lib.tempHasPatch (part))
            found = &lib.temp.patch[(size_t) part];
    for (int n = 0; n < jp::userPatches && found == nullptr; ++n)
        if (lib.hasPatch (n))
            found = &lib.patches[(size_t) n];
    for (int n = 0; n < jp::userPerformances && found == nullptr; ++n)
        if (lib.perfHasPatch (n, 0))
            found = &lib.perfs[(size_t) n].patch[0];
    if (found == nullptr)
    {
        status (f.getFileName() + ": no JP-8000 patch in the file");
        return false;
    }
    const int part = editPart.load();
    const auto patch = *found;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        image.patch[(size_t) part] = patch;
        if (soundKnown.load())
            lastSent.patch[(size_t) part] = patch;
    }
    if (soundKnown.load() && isOutputOpen())
        queueBlock (jp::patchInPerfAddr (jp::tempPerf, part), patch.data(), jp::patchSize (getModel()));
    applyImage();
    status ("Preset " + f.getFileNameWithoutExtension() + (soundKnown.load() ? " sent (not written)" : " loaded: SEND plays it"));
    return true;
}

//==============================================================================
// Incoming

void JpProcessor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (m.isActiveSense() || m.isMidiClock())
        return;
    lastInMs = now();
    midiInActivity = true;
    const juce::ScopedLock sl (inLock);
    if (m.isSysEx())
        incomingRaw.emplace_back (m.getRawData(), (size_t) m.getRawDataSize());
    else if (m.isController())
        incomingCc.push_back ({ m.getChannel(), m.getControllerNumber(), m.getControllerValue() });
    else if (m.isProgramChange())
        incomingCc.push_back ({ m.getChannel(), -1, m.getProgramChangeNumber() });
}

void JpProcessor::timerCallback()
{
    std::vector<juce::MemoryBlock> raws;
    std::vector<std::array<int, 3>> ccs;
    {
        const juce::ScopedLock sl (inLock);
        std::swap (raws, incomingRaw);
        std::swap (ccs, incomingCc);
    }
    for (const auto& raw : raws)
    {
        const auto* d = static_cast<const uint8_t*> (raw.getData());
        monitor (false, d, (int) raw.getSize());
        if (auto p = jp::parse (d, raw.getSize()))
            handle (*p, raw);
        else if (raw.getSize() > 8 && d[1] == 0x41 && d[3] == 0x00 && d[4] == 0x06)
        {
            ++badMessages;
            const juce::ScopedLock sl (monitorLock);
            monitorLines.add ("         ^ DAMAGED: wrong checksum or length, ignored (" + juce::String ((int) raw.getSize()) + " bytes)");
        }
    }
    for (const auto& c : ccs)
        handleCc (c[0], c[1], c[2]);

    checkGet();
    checkWrite();
    if (backup.active)
    {
        const juce::ScopedLock sl (queueLock);
        if (pending[tagBackup] == 0)
        {
            if (! backup.retry.empty() && backup.round < maxBackupRounds)
            {
                // Ask again, one at a time and after a rest, for what did not arrive intact. The
                // JP-8000 skips about half of the patch requests whatever the pause, so from the
                // second round on a patch is also asked for in two halves.
                ++backup.round;
                const int n = (int) backup.retry.size();
                for (auto& o : backup.retry)
                {
                    const auto queueOne = [&] (jp::Address a, int size)
                    {
                        Out r;
                        r.msg = jp::rq1 (device(), a, size);
                        r.awaitFrom = a;
                        r.awaitSize = size;
                        r.tag = tagBackup;
                        r.pauseMs = retryPauseMs;
                        outQueue.push_back (std::move (r));
                        ++pending[tagBackup];
                    };
                    if (backup.round >= 2 && o.awaitSize > 128)
                    {
                        const int half = o.awaitSize / 2;
                        queueOne (o.awaitFrom, half);
                        queueOne (jp::addOffset (o.awaitFrom, half), o.awaitSize - half);
                    }
                    else
                        queueOne (o.awaitFrom, o.awaitSize);
                }
                backup.retry.clear();
                const juce::ScopedUnlock ul (queueLock);
                status ("Backup: asking again for " + juce::String (n) + " items that did not arrive intact");
            }
            else
            {
                const juce::ScopedUnlock ul (queueLock);
                finishBackup();
            }
        }
    }
    if (! systemKnown.load())
    {
        const juce::ScopedLock sl (queueLock);
        if (pending[tagSystem] == 0 && failed[tagSystem] > 0)
        {
            failed[tagSystem] = 0;
            const juce::ScopedUnlock ul (queueLock);
            status ("No answer to the system request (check MIDI IN and Device ID)");
        }
    }

    const auto t = now();
    if (regetAtMs > 0.0 && t >= regetAtMs && ! isBusy())
    {
        regetAtMs = 0.0;
        requestGet();
    }
    if (recallPending && isOutputOpen())
    {
        recallPending = false;
        sendToUnit();
    }
    const bool in = midiInActivity.exchange (false), out = midiOutActivity.exchange (false);
    if (in || out)
        sendChangeMessage();
}

void JpProcessor::handle (const jp::Parsed& p, const juce::MemoryBlock& raw)
{
    if (p.command != 0x12)
        return;
    if (p.device != device())
        status ("The unit answers as Device ID " + juce::String (p.device + 1) + ", the editor uses " + juce::String (deviceIdCached.load()));

    // The request being waited for: mark the bytes it covers.
    {
        const juce::ScopedLock sl (queueLock);
        if (awaiting)
        {
            for (size_t i = 0; i < p.data.size(); ++i)
            {
                const auto a = jp::addOffset (p.address, (int) i);
                if (a >= awaitFrom && a < awaitFrom + (jp::Address) awaitSize)
                    awaitHave[(size_t) (a - awaitFrom)] = true;
            }
            if (std::all_of (awaitHave.begin(), awaitHave.end(), [] (bool b) { return b; }))
            {
                finishRequest (true);
                nextSendMs = juce::jmax (nextSendMs, now() + afterAnswerMs);
            }
        }
    }

    jp::Bytes bytes (static_cast<const uint8_t*> (raw.getData()), static_cast<const uint8_t*> (raw.getData()) + raw.getSize());
    if (backup.active)
        backup.messages.push_back (bytes);
    if (write.stage == Write::reading)
        write.before.push_back (bytes);
    else if (write.stage == Write::verifying)
        write.after.push_back (bytes);

    const auto first = jp::locate (p.address);
    if (getting && first.kind != jp::Location::system && first.perf < 0)
    {
        incoming.add (p);
        return;
    }
    // Anything else in the temporary area or the system: the unit's panel (or a dump); the unit
    // already holds these values, so they go into the image without being sent back.
    bool touched = false;
    for (size_t i = 0; i < p.data.size(); ++i)
    {
        const auto l = jp::locate (jp::addOffset (p.address, (int) i));
        if (l.kind == jp::Location::system || (l.perf < 0 && l.kind != jp::Location::none && l.kind != jp::Location::userPatch))
        {
            setFromUnit (l, p.data[i]);
            touched = true;
        }
    }
    if (first.kind == jp::Location::system && p.data.size() >= (size_t) jp::systemSize (getModel()) - 1)
    {
        systemKnown = true;
        if (! backup.active)
            status ("System settings read");
    }
    if (touched)
        applyImage();
}

void JpProcessor::setFromUnit (const jp::Location& l, uint8_t v)
{
    const juce::SpinLock::ScopedLockType lock (imageLock);
    switch (l.kind)
    {
        case jp::Location::system:
            system[(size_t) l.offset] = systemSent[(size_t) l.offset] = v;
            break;
        case jp::Location::perfCommon:
            image.common[(size_t) l.offset] = lastSent.common[(size_t) l.offset] = v;
            break;
        case jp::Location::perfPart:
            image.part[(size_t) l.index][(size_t) l.offset] = lastSent.part[(size_t) l.index][(size_t) l.offset] = v;
            break;
        case jp::Location::perfPatch:
            image.patch[(size_t) l.index][(size_t) l.offset] = lastSent.patch[(size_t) l.index][(size_t) l.offset] = v;
            break;
        case jp::Location::none:
        case jp::Location::userPatch:
            break;
    }
}

void JpProcessor::handleCc (int channel, int cc, int value)
{
    // Which part listens on this channel (part byte 02: 0-15, 16 = off).
    int part = -1;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        for (int i = 0; i < 2 && part < 0; ++i)
            if (image.part[(size_t) i][2] == channel - 1)
                part = i;
    }
    if (part < 0 || ! soundKnown.load())
        return;
    if (cc < 0)
    {
        // A program change on the unit: read the new sound once, after it has settled.
        if (followProgramChange && ! isBusy())
            regetAtMs = now() + 600.0;
        return;
    }
    for (const auto& c : jp::ccMap)
        if (c.cc == cc)
        {
            const int idx = paramIndex (c.param);
            if (idx < 0)
                return;
            const auto& d = jp::params[idx];
            const int raw = d.max == 127 ? value : juce::jlimit (d.min, d.max, d.min + (value * (d.max - d.min) + 63) / 127);
            jp::Location l;
            l.kind = jp::Location::perfPatch;
            l.index = part;
            l.offset = d.index;
            setFromUnit (l, (uint8_t) raw);
            if (part == editPart.load())
                applyImage();
            return;
        }
}

//==============================================================================
// Status and monitor

void JpProcessor::status (const juce::String& s)
{
    statusQueue.add (s);
    sendChangeMessage();
}

juce::String JpProcessor::takeStatus()
{
    if (statusQueue.isEmpty())
        return {};
    const auto s = statusQueue[statusQueue.size() - 1];
    statusQueue.clear();
    return s;
}

void JpProcessor::monitor (bool out, const uint8_t* p, int n)
{
    const juce::ScopedLock sl (monitorLock);
    monitorLines.add (juce::Time::getCurrentTime().formatted ("%H:%M:%S ") + (out ? "OUT " : "IN  ") + hexLine (p, n));
    if (monitorLines.size() > 300)
        monitorLines.removeRange (0, monitorLines.size() - 300);
}

juce::StringArray JpProcessor::getMonitor() const
{
    const juce::ScopedLock sl (monitorLock);
    return monitorLines;
}

//==============================================================================
// State: the image and the UNDO reference. Nothing is sent on load, unless total recall is on.

void JpProcessor::storeState()
{
    auto& s = apvts.state;
    const juce::SpinLock::ScopedLockType lock (imageLock);
    s.setProperty (StateIDs::image, perfToHex (image), nullptr);
    s.setProperty (StateIDs::lastRead, perfToHex (lastRead), nullptr);
    s.setProperty (StateIDs::known, soundKnown.load(), nullptr);
    s.setProperty (StateIDs::part, editPart.load(), nullptr);
}

void JpProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    storeState();
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void JpProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    applying = true;
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    const auto& s = apvts.state;
    bool had = false;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        had = perfFromHex (s.getProperty (StateIDs::image).toString(), image);
        if (! perfFromHex (s.getProperty (StateIDs::lastRead).toString(), lastRead))
            lastRead = image;
        lastSent = image;
    }
    editPart = juce::jlimit (0, 1, (int) s.getProperty (StateIDs::part, 0));
    soundKnown = false;
    applying = false;
    applyImage();
    if (had && (bool) s.getProperty (StateIDs::known, false) && totalRecall)
    {
        recallPending = true;
        status ("Project sound \"" + getPerformanceName() + "\": total recall sends it to the JP-8000");
    }
    else if (had)
        status ("Project sound \"" + getPerformanceName() + "\" restored: SEND plays it on the JP-8000");
}

juce::AudioProcessorEditor* JpProcessor::createEditor() { return new JpEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new JpProcessor(); }
