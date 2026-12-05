#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace sx = d10::sysex;

namespace
{
constexpr int senderIntervalMs = 2;
constexpr double replyTimeoutMs = 2500.0;
constexpr double writeTimeoutMs = 5000.0;
constexpr double backupQuietMs = 400.0, backupRequestTimeoutMs = 3000.0;

namespace StateIDs
{
const juce::Identifier outPort { "outPort" }, outPortName { "outPortName" }, inPort { "inPort" }, inPortName { "inPortName" },
                       unit { "unit" }, mode { "mode" }, part { "part" }, name { "toneName" }, patch { "patch" },
                       patchKnown { "patchKnown" }, lastRead { "lastRead" };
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
            if (d.name.toLowerCase().removeCharacters (" -").contains ("d10"))
                return d.identifier;
    return {};
}

juce::MidiMessage toMidi (const sx::Bytes& b) { return juce::MidiMessage (b.data(), (int) b.size()); }

template <size_t N>
juce::String toHex (const std::array<uint8_t, N>& a) { return juce::String::toHexString (a.data(), (int) N, 0); }

template <size_t N>
bool fromHex (const juce::String& s, std::array<uint8_t, N>& a)
{
    juce::MemoryBlock mb;
    mb.loadFromHexString (s);
    if (mb.getSize() != N)
        return false;
    std::memcpy (a.data(), mb.getData(), N);
    return true;
}

// Copies the bytes of a DT1 that fall in [base, base + size) into out; returns how many.
int overlap (const sx::Parsed& p, int base, int size, uint8_t* out, std::vector<bool>* have)
{
    int n = 0;
    for (size_t i = 0; i < p.data.size(); ++i)
    {
        const int a = p.address + (int) i - base;
        if (a >= 0 && a < size)
        {
            out[a] = p.data[i];
            if (have != nullptr)
                (*have)[(size_t) a] = true;
            ++n;
        }
    }
    return n;
}

juce::String slotLabel (int slot) { return juce::String (d10::toneRef (2, slot)); }
} // namespace

//==============================================================================

D10Processor::D10Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "D10State", createLayout())
{
    for (int i = 0; i < (int) d10::commonFields().size(); ++i)
        commonValues.push_back (apvts.getRawParameterValue (commonId (i)));
    for (int p = 0; p < d10::numPartials; ++p)
    {
        muteValues.push_back (apvts.getRawParameterValue (muteId (p)));
        std::vector<std::atomic<float>*> v;
        for (int i = 0; i < (int) d10::partialFields().size(); ++i)
            v.push_back (apvts.getRawParameterValue (partialId (p, i)));
        partialValues.push_back (std::move (v));
    }
    toneHave.assign ((size_t) d10::toneBytes, false);

    juce::PropertiesFile::Options options;
    options.applicationName = "D-10 Editor";
    options.folderName = "Slopebox Audio";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);
    auto* settings = appProperties.getUserSettings();
    unitCached = juce::jlimit (17, 32, settings->getIntValue ("unit", 17));
    modeCached = juce::jlimit (0, 1, settings->getIntValue ("mode", 0));

    applyTone (d10::initTone());
    lastRead = d10::initTone();

    // User tones from the latest backup, for the library.
    juce::Array<juce::File> backups;
    getDataFolder().findChildFiles (backups, juce::File::findDirectories, false, "Backup *");
    backups.sort();
    if (! backups.isEmpty())
    {
        juce::MemoryBlock mb;
        if (backups.getLast().getChildFile ("D-10 backup.syx").loadFileAsData (mb))
        {
            const auto messages = sx::split (static_cast<const uint8_t*> (mb.getData()), mb.getSize());
            readUserBanks (messages);
        }
    }

    openPortsFromState();
    juce::Timer::startTimerHz (30);
    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

D10Processor::~D10Processor()
{
    juce::HighResolutionTimer::stopTimer();
    juce::Timer::stopTimer();
    if (midiIn != nullptr)
        midiIn->stop();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiIn.reset();
    midiOut.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout D10Processor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto add = [&layout] (const String& id, const String& name, const d10::Field& f)
    {
        if (f.show == d10::Show::choices)
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name,
                                                                StringArray::fromTokens (f.choices, "|", ""), f.defaultValue));
        else
        {
            const auto* field = &f;
            layout.add (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, f.minValue, f.maxValue, f.defaultValue,
                AudioParameterIntAttributes().withStringFromValueFunction ([field] (int v, int) { return String (d10::display (*field, v)); })));
        }
    };
    for (int i = 0; i < (int) d10::commonFields().size(); ++i)
        add (commonId (i), d10::commonFields()[(size_t) i].name, d10::commonFields()[(size_t) i]);
    for (int p = 0; p < d10::numPartials; ++p)
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { muteId (p), 1 }, "Partial " + String (p + 1) + " On", p == 0));
    for (int p = 0; p < d10::numPartials; ++p)
        for (int i = 0; i < (int) d10::partialFields().size(); ++i)
            add (partialId (p, i), "P" + String (p + 1) + " " + d10::partialFields()[(size_t) i].name, d10::partialFields()[(size_t) i]);
    return layout;
}

bool D10Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void D10Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // No audio: the D-10 comes back through the audio interface.
    buffer.clear();
    midi.clear();
}

double D10Processor::now() const { return testNowMs >= 0.0 ? testNowMs : juce::Time::getMillisecondCounterHiRes(); }

//==============================================================================
// Tone image <-> parameters

d10::Tone D10Processor::toneFromParams() const
{
    d10::Tone t {};
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        t = toneBase;   // keeps the bytes no parameter covers (the "dummy (for MT-32)" bytes)
        for (int i = 0; i < d10::toneNameLength; ++i)
            t[(size_t) (d10::common::name + i)] = (uint8_t) nameChars[(size_t) i];
    }
    const auto& cf = d10::commonFields();
    for (size_t i = 0; i < cf.size(); ++i)
        t[(size_t) cf[i].offset] = (uint8_t) juce::roundToInt (commonValues[i]->load());
    uint8_t mute = 0;
    for (int p = 0; p < d10::numPartials; ++p)
        if (muteValues[(size_t) p]->load() > 0.5f)
            mute |= (uint8_t) (1 << p);
    t[d10::common::mute] = mute;
    const auto& pf = d10::partialFields();
    for (int p = 0; p < d10::numPartials; ++p)
        for (size_t i = 0; i < pf.size(); ++i)
            t[(size_t) (d10::partialBase (p) + pf[i].offset)] = (uint8_t) juce::roundToInt (partialValues[(size_t) p][i]->load());
    return t;
}

d10::Tone D10Processor::getTone() const { return toneFromParams(); }

juce::String D10Processor::getToneName() const { return juce::String (d10::toneName (toneFromParams())).trimEnd(); }

void D10Processor::setToneName (const juce::String& s)
{
    const juce::SpinLock::ScopedLockType lock (imageLock);
    for (int i = 0; i < d10::toneNameLength; ++i)
    {
        const auto c = i < s.length() ? s[i] : ' ';
        nameChars[(size_t) i] = (c >= 32 && c < 127) ? (char) c : ' ';
    }
}

void D10Processor::applyTone (const d10::Tone& t)
{
    applying = true;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        lastSent = t;
        toneBase = t;
        for (int i = 0; i < d10::toneNameLength; ++i)
        {
            const auto c = t[(size_t) (d10::common::name + i)];
            nameChars[(size_t) i] = (c >= 32 && c < 127) ? (char) c : ' ';
        }
    }
    auto set = [this] (const juce::String& id, int v)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) v));
    };
    const auto& cf = d10::commonFields();
    for (int i = 0; i < (int) cf.size(); ++i)
        set (commonId (i), juce::jlimit (cf[(size_t) i].minValue, cf[(size_t) i].maxValue, (int) t[(size_t) cf[(size_t) i].offset]));
    for (int p = 0; p < d10::numPartials; ++p)
        set (muteId (p), (t[d10::common::mute] >> p) & 1);
    const auto& pf = d10::partialFields();
    for (int p = 0; p < d10::numPartials; ++p)
        for (int i = 0; i < (int) pf.size(); ++i)
            set (partialId (p, i), juce::jlimit (pf[(size_t) i].minValue, pf[(size_t) i].maxValue,
                                                 (int) t[(size_t) (d10::partialBase (p) + pf[(size_t) i].offset)]));
    // Out-of-range bytes were clamped: what the unit holds is what the parameters say now.
    {
        const auto held = toneFromParams();
        const juce::SpinLock::ScopedLockType lock (imageLock);
        lastSent = held;
    }
    applying = false;
    sendChangeMessage();
}

//==============================================================================
// MIDI ports

void D10Processor::setOutputPort (const juce::String& identifier)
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
}

void D10Processor::setInputPort (const juce::String& identifier)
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
}

bool D10Processor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }
bool D10Processor::isInputOpen() const { return midiIn != nullptr || testSink != nullptr; }
juce::String D10Processor::getOutputPortName() const { return outPortName; }
juce::String D10Processor::getInputPortName() const { return inPortName; }

// Plug-in validators load the plug-in and move every parameter: with the hardware ports open that
// could send SysEx to the unit, so under a validator no port is ever opened.
bool D10Processor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval") || host.contains ("_test");
}

void D10Processor::openPortsFromState()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    setOutputPort (findDevice (juce::MidiOutput::getAvailableDevices(), s->getValue ("outPort"), s->getValue ("outPortName")));
    setInputPort (findDevice (juce::MidiInput::getAvailableDevices(), s->getValue ("inPort"), s->getValue ("inPortName")));
}

void D10Processor::rememberSettings()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    s->setValue ("outPort", outPortId);
    s->setValue ("outPortName", outPortName);
    s->setValue ("inPort", inPortId);
    s->setValue ("inPortName", inPortName);
    s->setValue ("unit", unitCached.load());
    s->setValue ("mode", modeCached.load());
    s->saveIfNeeded();
}

void D10Processor::setUnitNumber (int u)
{
    unitCached = juce::jlimit (17, 32, u);
    rememberSettings();
}

void D10Processor::setMode (int m)
{
    m = juce::jlimit (0, 1, m);
    if (m == modeCached.load())
        return;
    modeCached = m;
    partHasUndo.fill (false);
    if (m == performance && partCached.load() > 1)
        partCached = 0;
    soundKnown = false;   // another tone area: nothing goes out until it is read or sent
    patchKnown = false;
    rememberSettings();
    sendChangeMessage();
}

void D10Processor::setPart (int p)
{
    p = juce::jlimit (0, modeCached.load() == performance ? 1 : 7, p);
    if (p == partCached.load())
        return;
    if (soundKnown.load())
    {
        // Remember this part's UNDO reference and its edited state, so that coming back to it
        // (with the unit still holding those edits) UNDO still reaches the tone read before them.
        const auto old = (size_t) partCached.load();
        partLeft[old] = toneFromParams();
        partUndo[old] = lastRead;
        partHasUndo[old] = true;
    }
    partCached = p;
    soundKnown = false;
    if (isOutputOpen() && isInputOpen())
        requestGet();
    sendChangeMessage();
}

void D10Processor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

void D10Processor::send (const juce::MidiMessage& m)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    if (testSink != nullptr)
        testSink (m);
    else if (midiOut != nullptr)
        midiOut->sendMessageNow (m);
    else
        return;
    midiOutActivity = true;
}

void D10Processor::queue (const sx::Bytes& b)
{
    const juce::ScopedLock sl (queueLock);
    outQueue.push_back (b);
}

void D10Processor::queueTone (const d10::Tone& t)
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        lastSent = t;
    }
    for (auto& m : sx::dataSetChunks (device(), sx::toneTemp (partCached.load()), t.data(), t.size()))
        queue (m);
    soundKnown = true;
}

void D10Processor::senderTick (double nowMs)
{
    if (! isOutputOpen() || nowMs < nextSendMs)
        return;
    sx::Bytes next;
    {
        const juce::ScopedLock sl (queueLock);
        if (! outQueue.empty())
        {
            next = std::move (outQueue.front());
            outQueue.pop_front();
        }
    }
    if (! next.empty())
    {
        send (toMidi (next));
        // 3125 bytes/s on the cable, then a pause for the unit.
        nextSendMs = nowMs + (double) next.size() * 0.32 + gapMs;
        return;
    }
    if (! soundKnown.load() || applying.load())
        return;

    // One changed byte of the tone per tick, as a DT1 of one byte.
    const auto t = toneFromParams();
    d10::Tone sent;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        sent = lastSent;
    }
    for (int b = 0; b < d10::toneBytes; ++b)
        if (t[(size_t) b] != sent[(size_t) b])
        {
            if (applying.load())
                return;
            send (toMidi (sx::dataSet (device(), sx::toneTemp (partCached.load()) + b, { t[(size_t) b] })));
            {
                const juce::SpinLock::ScopedLockType lock (imageLock);
                lastSent[(size_t) b] = t[(size_t) b];
            }
            nextSendMs = nowMs + gapMs;
            return;
        }
}

//==============================================================================
// Requests (message thread)

void D10Processor::requestGet()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the port to the D-10");
        return;
    }
    std::fill (toneHave.begin(), toneHave.end(), false);
    waitingTone = true;
    waitingPatch = modeCached.load() == performance;
    getStartedMs = now();
    queue (sx::request (device(), sx::toneTemp (partCached.load()), d10::toneBytes));
    if (waitingPatch)
        queue (sx::request (device(), sx::patchTemp, d10::patchBytes));
}

void D10Processor::requestSystem()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the port to the D-10");
        return;
    }
    std::fill (systemHave.begin(), systemHave.end(), false);
    queue (sx::request (device(), sx::systemArea, systemBytes));
}

void D10Processor::setSystem (int offset, int value)
{
    if (offset < 0 || offset >= systemBytes || ! systemKnown)
        return;
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the port to the D-10");
        return;
    }
    int lo = 0, hi = 127;
    if (offset == sysReverbMode) hi = 8;
    else if (offset == sysReverbTime || offset == sysReverbLevel) hi = 7;
    else if (offset >= sysReserve && offset < sysReserve + 9)
    {
        // Partial reserve: 32 partials in all, and the D-10 wants the 9 bytes (parts 1-8, rhythm) together.
        int others = 0;
        for (int i = 0; i < 9; ++i)
            if (sysReserve + i != offset)
                others += systemData[(size_t) (sysReserve + i)];
        hi = juce::jmax (0, 32 - others);
    }
    else if (offset >= sysLevel && offset < sysLevel + 9) hi = 100;
    else if (offset >= sysPan && offset < sysPan + 8) hi = 14;
    const auto v = (uint8_t) juce::jlimit (lo, hi, value);
    if (systemData[(size_t) offset] == v)
        return;
    systemData[(size_t) offset] = v;
    if (offset >= sysReserve && offset < sysReserve + 9)
        queue (sx::dataSet (device(), sx::systemArea + sysReserve, systemData.data() + sysReserve, 9));
    else
        queue (sx::dataSet (device(), sx::systemArea + offset, systemData.data() + offset, 1));
    sendChangeMessage();
}

void D10Processor::sendToUnit()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the port to the D-10");
        return;
    }
    queueTone (toneFromParams());
    if (patchKnown && modeCached.load() == performance)
        for (auto& m : sx::dataSetChunks (device(), sx::patchTemp, patch.data(), patch.size()))
            queue (m);
    status ("Tone sent to the " + juce::String (modeCached.load() == performance ? (partCached.load() == 0 ? "Upper" : "Lower")
                                                                                 : "part " + juce::String (partCached.load() + 1)));
}

void D10Processor::undoEdits()
{
    applyTone (lastRead);
    if (isOutputOpen() && soundKnown.load())
        queueTone (lastRead);
    status ("Edits undone: tone \"" + juce::String (d10::toneName (lastRead)).trim() + "\" as read before the edits");
}

void D10Processor::setPatchValue (int offset, int value)
{
    if (offset < 0 || offset >= d10::patchBytes)
        return;
    patch[(size_t) offset] = (uint8_t) juce::jlimit (0, 127, value);
    storeImages();
    sendChangeMessage();
    if (! isOutputOpen() || ! patchKnown || modeCached.load() != performance)
        return;
    queue (sx::dataSet (device(), sx::patchTemp + offset, { patch[(size_t) offset] }));
    // A new tone in the patch: the unit loads it into the tone area, so read it back.
    namespace po = d10::patchOff;
    if ((partCached.load() == 0 && (offset == po::upperGroup || offset == po::upperNumber))
        || (partCached.load() == 1 && (offset == po::lowerGroup || offset == po::lowerNumber)))
        regetAtMs = now() + 400.0;
}

static juce::File& dataFolderOverride()
{
    static juce::File f;
    return f;
}

void D10Processor::setDataFolderForTest (const juce::File& folder) { dataFolderOverride() = folder; }

juce::File D10Processor::getDataFolder() const
{
    if (dataFolderOverride() != juce::File())
        return dataFolderOverride();
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("D-10 Editor");
}

void D10Processor::writeTone (int slot)
{
    if (! isOutputOpen() || ! isInputOpen())
    {
        status ("WRITE needs both MIDI ports: the slot is read first and kept as a copy");
        return;
    }
    write = {};
    write.stage = Write::reading;
    write.target = juce::jlimit (0, 63, slot);
    write.startedMs = now();
    queue (sx::request (device(), sx::toneMemorySlot (write.target), d10::toneBytes));
    status ("Write: reading " + slotLabel (write.target) + " first");
}

void D10Processor::writePatch (int number)
{
    if (modeCached.load() != performance || ! patchKnown)
    {
        status ("A patch can be written only in Performance mode, after GET");
        return;
    }
    if (! isOutputOpen() || ! isInputOpen())
    {
        status ("WRITE needs both MIDI ports: the patch is read first and kept as a copy");
        return;
    }
    write = {};
    write.stage = Write::reading;
    write.isPatch = true;
    write.target = juce::jlimit (0, 127, number);
    write.startedMs = now();
    queue (sx::request (device(), sx::patchMemory + write.target * d10::patchBytes, d10::patchBytes));
    status ("Write: reading patch " + juce::String (d10::memoryRef (write.target)) + " first");
}

void D10Processor::continueWrite()
{
    // The old contents are in: keep them, then send what the editor holds and ask the unit to write it.
    const auto folder = getDataFolder().getChildFile ("Before write");
    folder.createDirectory();
    juce::MemoryBlock all;
    for (const auto& m : write.before)
        all.append (m.data(), m.size());
    const auto label = write.isPatch ? juce::String (d10::memoryRef (write.target)) : slotLabel (write.target);
    folder.getChildFile (label + " " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".syx")
        .replaceWithData (all.getData(), all.getSize());

    if (write.isPatch)
    {
        for (auto& m : sx::dataSetChunks (device(), sx::patchTemp, patch.data(), patch.size()))
            queue (m);
        queue (sx::writePatch (device(), write.target));
    }
    else
    {
        queueTone (toneFromParams());
        queue (sx::writeTone (device(), partCached.load(), write.target));
    }
    write.stage = Write::writing;
    write.startedMs = now();
}

void D10Processor::requestBackup()
{
    if (! isOutputOpen() || ! isInputOpen())
    {
        status ("BACKUP needs both MIDI ports");
        return;
    }
    backup = {};
    backup.active = true;
    backup.startedMs = backup.lastMs = now();
    const int dev = device();
    backup.requests.push_back (sx::request (dev, sx::systemArea, 0x32));
    for (int i = 0; i < 4; ++i)   // patches, 32 at a time
        backup.requests.push_back (sx::request (dev, sx::patchMemory + i * 32 * d10::patchBytes, 32 * d10::patchBytes));
    for (int i = 0; i < 2; ++i)   // timbres, 64 at a time
        backup.requests.push_back (sx::request (dev, sx::timbreMemory + i * 64 * 8, 64 * 8));
    for (int s = 0; s < 64; ++s)  // tones, one at a time
        backup.requests.push_back (sx::request (dev, sx::toneMemorySlot (s), d10::toneBytes));
    backup.requests.push_back (sx::request (dev, sx::rhythmSetup, 85 * 4));
    nextBackupRequest (backup.startedMs);
    status ("Backup: reading system, patches, timbres, tones and rhythm setup (about 30 s, do not play)");
}

void D10Processor::nextBackupRequest (double t)
{
    if (backup.next >= backup.requests.size())
    {
        finishBackup();
        return;
    }
    queue (backup.requests[backup.next++]);
    backup.requestMs = t;
    backup.answered = false;
}

void D10Processor::finishBackup()
{
    backup.active = false;
    if (backup.messages.empty())
    {
        status ("Backup: no answer from the unit (check MIDI IN and Unit #)");
        return;
    }
    const auto folder = getDataFolder().getChildFile ("Backup " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
    folder.createDirectory();
    juce::MemoryBlock all;
    for (const auto& m : backup.messages)
        all.append (m.data(), m.size());
    folder.getChildFile ("D-10 backup.syx").replaceWithData (all.getData(), all.getSize());
    readUserBanks (backup.messages);
    int tones = 0;
    for (const auto& u : userTones)
        tones += u.known ? 1 : 0;
    status ("Backup saved: " + folder.getFileName() + " (" + juce::String ((int) all.getSize()) + " bytes, "
            + juce::String (tones) + " of 64 tones)");
}

void D10Processor::readUserBanks (const std::vector<sx::Bytes>& messages)
{
    for (int s = 0; s < 64; ++s)
        userTones[(size_t) s].known = sx::collectBlock (messages, sx::toneMemorySlot (s), userTones[(size_t) s].tone.data(), d10::toneBytes);
    for (int n = 0; n < 128; ++n)
        userPatches[(size_t) n].known = sx::collectBlock (messages, sx::patchMemory + n * d10::patchBytes,
                                                          userPatches[(size_t) n].patch.data(), d10::patchBytes);
    for (int n = 0; n < 128; ++n)
        userTimbres[(size_t) n].known = sx::collectBlock (messages, sx::timbreMemory + n * 8, userTimbres[(size_t) n].data.data(), 8);
}

void D10Processor::selectTimbre (int number)
{
    if (number < 0 || number > 127)
        return;
    if (! userTimbres[(size_t) number].known)
    {
        status ("Timbre " + juce::String (d10::memoryRef (number)) + ": press BACKUP once, so the editor knows the timbres");
        return;
    }
    if (modeCached.load() != multi)
    {
        status ("Timbres play in Multi Timbral mode: switch the editor (and the D-10) to MULTI TIMBRAL");
        return;
    }
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the port to the D-10");
        return;
    }
    // Bytes 00-06 of the timbre temporary area of the part in edit; level and pan stay as they are.
    const auto& d = userTimbres[(size_t) number].data;
    queue (sx::dataSet (device(), sx::timbreTempBase + 0x10 * partCached.load(), d.data(), 7));
    soundKnown = false;
    regetAtMs = now() + 500.0;
    status ("Timbre " + juce::String (d10::memoryRef (number)) + " sent to part " + juce::String (partCached.load() + 1)
            + " (not written)");
    sendChangeMessage();
}

void D10Processor::selectPatch (int number)
{
    if (number < 0 || number > 127)
        return;
    if (! userPatches[(size_t) number].known)
    {
        status ("Patch " + juce::String (d10::memoryRef (number)) + ": press BACKUP once, so the editor knows the patches");
        return;
    }
    if (modeCached.load() != performance)
    {
        status ("Patches play in Performance mode: switch the editor (and the D-10) to PERFORMANCE");
        return;
    }
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the port to the D-10");
        return;
    }
    patch = userPatches[(size_t) number].patch;
    patchKnown = true;
    storeImages();
    for (auto& m : sx::dataSetChunks (device(), sx::patchTemp, patch.data(), patch.size()))
        queue (m);
    soundKnown = false;          // the unit loads the patch's tones: read the part in edit again
    regetAtMs = now() + 500.0;
    status ("Patch " + juce::String (d10::memoryRef (number)) + " " + juce::String (d10::patchName (patch)).trim()
            + " sent to the patch temporary area (not written)");
    sendChangeMessage();
}

void D10Processor::loadUserTone (int slot)
{
    if (slot < 0 || slot > 63 || ! userTones[(size_t) slot].known)
        return;
    loadTone (userTones[(size_t) slot].tone, slotLabel (slot));
}

void D10Processor::loadTone (const d10::Tone& tone, const juce::String& label)
{
    applyTone (tone);
    if (isOutputOpen() && soundKnown.load())
        queueTone (tone);
    status ("Loaded " + label + " " + juce::String (d10::toneName (tone)).trim()
            + (soundKnown.load() ? " and sent (not written)" : ": SEND TO UNIT to hear it"));
}

std::vector<D10Processor::BankTone> D10Processor::readBank (const juce::File& f)
{
    std::vector<BankTone> out;
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb))
        return out;
    std::vector<sx::Bytes> messages;
    if (mb.getSize() > 4 && std::memcmp (mb.getData(), "MThd", 4) == 0)
    {
        // Standard MIDI file (many banks on the net are .mid): its SysEx events.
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
        messages = sx::split (static_cast<const uint8_t*> (mb.getData()), mb.getSize());
    for (int s = 0; s < 64; ++s)
    {
        BankTone b;
        if (sx::collectBlock (messages, sx::toneMemorySlot (s), b.tone.data(), d10::toneBytes))
        {
            b.ref = d10::toneRef (2, s);
            out.push_back (b);
        }
    }
    for (int part = 0; part < 8; ++part)
    {
        BankTone b;
        if (sx::collectBlock (messages, sx::toneTemp (part), b.tone.data(), d10::toneBytes))
        {
            b.ref = "T" + juce::String (part + 1);
            out.push_back (b);
        }
    }
    return out;
}

bool D10Processor::loadSyx (const juce::File& f)
{
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb))
        return false;
    const auto messages = sx::split (static_cast<const uint8_t*> (mb.getData()), mb.getSize());
    // The first DT1 that falls in a tone area gives the tone's base address.
    for (const auto& m : messages)
    {
        const auto p = sx::parse (m);
        if (! p.valid || p.command != sx::dt1)
            continue;
        int base = -1;
        if (p.address >= sx::toneTempBase && p.address < sx::toneTempBase + 8 * d10::toneBytes)
            base = sx::toneTempBase + ((p.address - sx::toneTempBase) / d10::toneBytes) * d10::toneBytes;
        else if (p.address >= sx::toneMemory && p.address < sx::toneMemory + 64 * 0x100)
            base = sx::toneMemory + ((p.address - sx::toneMemory) / 0x100) * 0x100;
        else if (p.address == sx::addr (0x02, 0, 0))
            base = p.address;
        if (base < 0)
            continue;
        d10::Tone t {};
        if (! sx::collectBlock (messages, base, t.data(), d10::toneBytes))
            continue;
        applyTone (t);
        if (isOutputOpen() && soundKnown.load())
            queueTone (t);
        status ("Loaded " + f.getFileName() + (soundKnown.load() ? " and sent" : ": SEND TO UNIT to hear it"));
        return true;
    }
    status (f.getFileName() + ": no complete D-10 tone in the file");
    return false;
}

bool D10Processor::saveSyx (const juce::File& f) const
{
    const auto t = toneFromParams();
    juce::MemoryBlock all;
    for (auto& m : sx::dataSetChunks (unitCached.load() - 1, sx::toneTemp (partCached.load()), t.data(), t.size()))
        all.append (m.data(), m.size());
    return f.replaceWithData (all.getData(), all.getSize());
}

//==============================================================================
// Incoming

void D10Processor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (! m.isSysEx())
        return;
    midiInActivity = true;
    const juce::ScopedLock sl (inLock);
    incoming.emplace_back (m.getRawData(), (size_t) m.getRawDataSize());
}

void D10Processor::timerCallback()
{
    std::vector<juce::MemoryBlock> batch;
    {
        const juce::ScopedLock sl (inLock);
        std::swap (batch, incoming);
    }
    for (const auto& raw : batch)
        handle (sx::parse (static_cast<const uint8_t*> (raw.getData()), raw.getSize()), raw);

    const auto t = now();
    if (regetAtMs > 0.0 && t >= regetAtMs)
    {
        regetAtMs = 0.0;
        requestGet();
    }
    if ((waitingTone || waitingPatch) && t - getStartedMs > replyTimeoutMs)
    {
        status (waitingTone ? "No answer to GET: check MIDI IN, the Unit # on the D-10 (MIDI, Exclu Unit#) and the mode"
                            : "Tone read, but no patch: is the D-10 in Multi Timbral mode?");
        waitingTone = waitingPatch = false;
    }
    if (write.stage != Write::idle && t - write.startedMs > writeTimeoutMs)
    {
        status (write.stage == Write::reading ? "Write cancelled: the slot did not arrive (check MIDI IN). Nothing was written."
                                              : "Write sent, but the unit did not report the result");
        write.stage = Write::idle;
    }
    if (backup.active && ((backup.answered && t - backup.lastMs > backupQuietMs) || t - backup.requestMs > backupRequestTimeoutMs))
        nextBackupRequest (t);
}

void D10Processor::handle (const sx::Parsed& p, const juce::MemoryBlock& raw)
{
    if (! p.valid || p.command != sx::dt1)
        return;
    if (! p.checksumOk)
    {
        status ("Checksum error in a message from the unit: ignored");
        return;
    }
    if (p.device != device())
        status ("The unit answers as Unit # " + juce::String (p.device + 1) + ", the editor uses " + juce::String (unitCached.load()));

    sx::Bytes bytes (static_cast<const uint8_t*> (raw.getData()), static_cast<const uint8_t*> (raw.getData()) + raw.getSize());
    if (backup.active)
    {
        backup.messages.push_back (bytes);
        backup.lastMs = now();
        backup.answered = true;
    }

    // Write: the old contents of the target, then the result.
    if (write.stage == Write::reading)
    {
        const int base = write.isPatch ? sx::patchMemory + write.target * d10::patchBytes : sx::toneMemorySlot (write.target);
        const int size = write.isPatch ? d10::patchBytes : d10::toneBytes;
        if (p.address < base + size && p.address + (int) p.data.size() > base)
        {
            write.before.push_back (bytes);
            std::vector<uint8_t> tmp ((size_t) size);
            if (sx::collectBlock (write.before, base, tmp.data(), size))
                continueWrite();
        }
    }
    if (p.address == sx::writeResult && ! p.data.empty())
    {
        static const char* results[] = { "done", "card not ready", "memory protected", "wrong mode" };
        const int r = juce::jlimit (0, 3, (int) p.data[0]);
        const auto label = write.isPatch ? "patch " + juce::String (d10::memoryRef (write.target)) : "tone " + slotLabel (write.target);
        status ("Write " + label + ": " + results[r]
                + (r == 2 ? " (turn Memory Protect off on the D-10)" : r == 3 ? " (Performance mode for patches, any mode for tones)" : ""));
        if (r == 0 && ! write.isPatch)
        {
            userTones[(size_t) write.target].known = true;
            userTones[(size_t) write.target].tone = toneFromParams();
        }
        write.stage = Write::idle;
        sendChangeMessage();
        return;
    }

    // The tone of the part in edit (an answer to GET, or a patch/timbre dump on a program change).
    const int toneArea = sx::toneTemp (partCached.load());
    if (overlap (p, toneArea, d10::toneBytes, incomingTone.data(), &toneHave) > 0
        && std::all_of (toneHave.begin(), toneHave.end(), [] (bool b) { return b; }))
    {
        std::fill (toneHave.begin(), toneHave.end(), false);
        // UNDO goes back to the tone as the unit had it before the editor changed it: a GET that only
        // reads back the editor's own edits keeps that reference; any other tone becomes the new one.
        const bool ownEdits = soundKnown.load() && incomingTone == toneFromParams();
        const auto part = (size_t) partCached.load();
        if (! soundKnown.load() && partHasUndo[part] && incomingTone == partLeft[part])
            lastRead = partUndo[part];   // back on a part edited earlier: same UNDO reference
        else if (! ownEdits)
            lastRead = incomingTone;
        partHasUndo[part] = false;
        applyTone (incomingTone);
        soundKnown = true;
        waitingTone = false;
        storeImages();
        status ("Tone \"" + juce::String (d10::toneName (incomingTone)).trim() + "\" read");
    }
    if (overlap (p, sx::systemArea, systemBytes, systemData.data(), &systemHave) > 0
        && std::all_of (systemHave.begin(), systemHave.end(), [] (bool b) { return b; }))
    {
        std::fill (systemHave.begin(), systemHave.end(), false);
        systemKnown = true;
        if (! backup.active)
            status ("System settings read (TUNE/FUNC)");
        sendChangeMessage();
    }
    if (overlap (p, sx::patchTemp, d10::patchBytes, patch.data(), nullptr) > 0)
    {
        patchKnown = true;
        waitingPatch = false;
        storeImages();
        sendChangeMessage();
    }
}

//==============================================================================
// Status

void D10Processor::status (const juce::String& s)
{
    statusQueue.add (s);
    sendChangeMessage();
}

juce::String D10Processor::takeStatus()
{
    if (statusQueue.isEmpty())
        return {};
    const auto s = statusQueue[statusQueue.size() - 1];
    statusQueue.clear();
    return s;
}

//==============================================================================
// State: parameters, name, patch, part. Nothing is sent on load: SEND TO UNIT recalls the tone.

void D10Processor::storeImages()
{
    auto& s = apvts.state;
    s.setProperty (StateIDs::patch, toHex (patch), nullptr);
    s.setProperty (StateIDs::patchKnown, patchKnown, nullptr);
    s.setProperty (StateIDs::lastRead, toHex (lastRead), nullptr);
}

void D10Processor::getStateInformation (juce::MemoryBlock& dest)
{
    auto& s = apvts.state;
    s.setProperty (StateIDs::name, getToneName(), nullptr);
    s.setProperty (StateIDs::unit, unitCached.load(), nullptr);
    s.setProperty (StateIDs::mode, modeCached.load(), nullptr);
    s.setProperty (StateIDs::part, partCached.load(), nullptr);
    storeImages();
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void D10Processor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    applying = true;
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    const auto& s = apvts.state;
    setToneName (s.getProperty (StateIDs::name).toString());
    unitCached = juce::jlimit (17, 32, (int) s.getProperty (StateIDs::unit, 17));
    modeCached = juce::jlimit (0, 1, (int) s.getProperty (StateIDs::mode, 0));
    partCached = juce::jlimit (0, 7, (int) s.getProperty (StateIDs::part, 0));
    patchKnown = (bool) s.getProperty (StateIDs::patchKnown, false) && fromHex (s.getProperty (StateIDs::patch).toString(), patch);
    fromHex (s.getProperty (StateIDs::lastRead).toString(), lastRead);
    soundKnown = false;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        toneBase = lastRead;   // the bytes without a parameter, as last read from the unit
    }
    {
        const auto t = toneFromParams();
        const juce::SpinLock::ScopedLockType lock (imageLock);
        lastSent = t;
    }
    applying = false;
    status ("Project tone \"" + getToneName() + "\" restored: SEND TO UNIT plays it on the D-10");
}

juce::AudioProcessorEditor* D10Processor::createEditor() { return new D10Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new D10Processor(); }
