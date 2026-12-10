#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int senderIntervalMs = 2;
constexpr double quietAfterInputMs = 20.0;   // nothing goes out while the unit is still talking
constexpr double getTimeoutMs = 1500.0, globalTimeoutMs = 1500.0, writeTimeoutMs = 3000.0, backupTimeoutMs = 30000.0;
constexpr int timbreSelectCc = 95;
constexpr int keyTimbreSelect = -2;

namespace StateIDs
{
const juce::Identifier image { "image" }, lastRead { "lastRead" }, known { "soundKnown" }, timbre { "editTimbre" };
}

juce::String findDevice (const juce::Array<juce::MidiDeviceInfo>& devices, const juce::String& id, const juce::String& name)
{
    for (const auto& d : devices)
        if (id.isNotEmpty() && d.identifier == id)
            return d.identifier;
    for (const auto& d : devices)
        if (name.isNotEmpty() && d.name == name)
            return d.identifier;
    if (id.isEmpty() && name.isEmpty())
        for (const auto& d : devices)
            if (d.name.toLowerCase().removeCharacters (" -").contains ("microkorg"))
                return d.identifier;
    return {};
}

juce::String toHex (const uint8_t* d, size_t n) { return juce::String::toHexString (d, (int) n, 0); }

bool fromHex (const juce::String& s, mk::Program& p)
{
    juce::MemoryBlock mb;
    mb.loadFromHexString (s);
    if (mb.getSize() != p.size())
        return false;
    std::memcpy (p.data(), mb.getData(), p.size());
    return true;
}

bool isSysexFunc (const mk::Bytes& m) { return ! m.empty() && m[0] == 0xf0; }
} // namespace

//==============================================================================

MkProcessor::MkProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MicroKorgEditor", createLayout())
{
    for (auto& c : ccMap)
        c = -2;
    timbreCc = timbreSelectCc;
    const auto& ps = mk::params();
    dirty.reset (new std::atomic<bool>[ps.size()]);
    for (size_t i = 0; i < ps.size(); ++i)
    {
        dirty[i] = false;
        values.push_back (apvts.getRawParameterValue (ps[i].id));
        apvts.addParameterListener (ps[i].id, this);
        mirror.push_back (mk::read (image, ps[i]));
    }

    juce::PropertiesFile::Options options;
    options.applicationName = "microKORG Editor";
    options.folderName = "Slopebox Audio";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);
    auto* settings = appProperties.getUserSettings();
    channel = juce::jlimit (0, 15, settings->getIntValue ("channel", 0));
    totalRecall = settings->getBoolValue ("totalRecall", false);
    followProgramChange = settings->getBoolValue ("followProgramChange", false);

    applyImage();

    // The library on show: the latest backup.
    juce::Array<juce::File> backups;
    getDataFolder().getChildFile ("Backups").findChildFiles (backups, juce::File::findFiles, false, "Backup *.syx");
    backups.sort();
    if (! backups.isEmpty())
        loadBank (backups.getLast());

    openPortsFromState();
    juce::Timer::startTimerHz (30);
    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

MkProcessor::~MkProcessor()
{
    juce::HighResolutionTimer::stopTimer();
    juce::Timer::stopTimer();
    for (const auto& p : mk::params())
        apvts.removeParameterListener (p.id, this);
    if (midiIn != nullptr)
        midiIn->stop();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiIn.reset();
    midiOut.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout MkProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& p : mk::params())
    {
        const auto* def = p.def;
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { p.id, 1 }, p.label, def->min, def->max, def->def,
            AudioParameterIntAttributes().withStringFromValueFunction ([def] (int v, int) { return String (mk::text (*def, v)); })));
    }
    return layout;
}

bool MkProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void MkProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // No audio and no MIDI from here: the microKORG comes back through the audio interface.
    buffer.clear();
    midi.clear();
}

double MkProcessor::now() const { return testNowMs >= 0.0 ? testNowMs : juce::Time::getMillisecondCounterHiRes(); }

int MkProcessor::paramIndex (const juce::String& id)
{
    const auto& ps = mk::params();
    for (size_t i = 0; i < ps.size(); ++i)
        if (id == juce::String (ps[i].id))
            return (int) i;
    return -1;
}

int MkProcessor::getValue (int idx) const
{
    if (idx < 0 || idx >= (int) values.size())
        return 0;
    return juce::roundToInt (values[(size_t) idx]->load());
}

void MkProcessor::setValue (int idx, int v)
{
    if (idx < 0 || idx >= (int) values.size())
        return;
    const auto& d = *mk::params()[(size_t) idx].def;
    if (auto* p = apvts.getParameter (mk::params()[(size_t) idx].id))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (d.min, d.max, v)));
}

juce::String MkProcessor::valueText (int idx, int v) const
{
    if (idx < 0 || idx >= (int) values.size())
        return {};
    return mk::text (*mk::params()[(size_t) idx].def, v);
}

// Any thread, the audio thread included (automation): only marks the value.
void MkProcessor::parameterChanged (const juce::String& id, float)
{
    const int idx = paramIndex (id);
    if (idx < 0)
        return;
    dirty[(size_t) idx] = true;
    anyDirty = true;
}

// Sender thread: the changed values into the image, and out to the unit.
void MkProcessor::processDirty()
{
    const auto& ps = mk::params();
    for (size_t i = 0; i < ps.size(); ++i)
    {
        if (! dirty[i].exchange (false))
            continue;
        const int v = juce::roundToInt (values[i]->load());
        bool changed = false;
        {
            const juce::SpinLock::ScopedLockType lock (imageLock);
            if (mirror[i] != v)
            {
                mirror[i] = v;
                mk::write (image, ps[i], v);
                changed = true;
            }
        }
        if (changed)
            queueLive ((int) i, v);
    }
}

mk::Program MkProcessor::getProgram() const
{
    const juce::SpinLock::ScopedLockType lock (imageLock);
    return image;
}

juce::String MkProcessor::getProgramName() const { return mk::getName (getProgram()); }

void MkProcessor::setProgramName (const juce::String& s)
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        mk::setName (image, s.toStdString());
    }
    queueDump();
    sendChangeMessage();
}

void MkProcessor::setEditTimbre (int t)
{
    editTimbre = juce::jlimit (0, 1, t);
    sendChangeMessage();
}

// Writes the image into the parameters without sending anything back.
void MkProcessor::applyImage()
{
    const auto& ps = mk::params();
    std::vector<int> v (ps.size());
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        for (size_t i = 0; i < ps.size(); ++i)
            mirror[i] = v[i] = mk::read (image, ps[i]);
    }
    for (size_t i = 0; i < ps.size(); ++i)
        if (auto* p = apvts.getParameter (ps[i].id))
            if (juce::roundToInt (values[i]->load()) != v[i])
                p->setValueNotifyingHost (p->convertTo0to1 ((float) v[i]));
    sendChangeMessage();
}

void MkProcessor::applyFromUnit (int idx, int v)
{
    const auto& p = mk::params()[(size_t) idx];
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        mk::write (image, p, v);
        mirror[(size_t) idx] = mk::read (image, p);
        v = mirror[(size_t) idx];
    }
    if (auto* prm = apvts.getParameter (p.id))
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v));
}

//==============================================================================
// Ports and settings

void MkProcessor::setOutputPort (const juce::String& identifier)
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

void MkProcessor::setInputPort (const juce::String& identifier)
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

bool MkProcessor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }
bool MkProcessor::isInputOpen() const { return midiIn != nullptr || testSink != nullptr; }

// Under a plug-in validator no port is ever opened: it moves every parameter.
bool MkProcessor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval") || host.contains ("_test") || host.contains ("_snapshot");
}

void MkProcessor::openPortsFromState()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    setOutputPort (findDevice (juce::MidiOutput::getAvailableDevices(), s->getValue ("outPort"), s->getValue ("outPortName")));
    setInputPort (findDevice (juce::MidiInput::getAvailableDevices(), s->getValue ("inPort"), s->getValue ("inPortName")));
}

void MkProcessor::rememberSettings()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    s->setValue ("outPort", outPortId);
    s->setValue ("outPortName", outPortName);
    s->setValue ("inPort", inPortId);
    s->setValue ("inPortName", inPortName);
    s->setValue ("channel", channel.load());
    s->setValue ("totalRecall", totalRecall);
    s->setValue ("followProgramChange", followProgramChange);
    s->saveIfNeeded();
}

void MkProcessor::setChannel (int c) { channel = juce::jlimit (0, 15, c); rememberSettings(); sendChangeMessage(); }
void MkProcessor::setTotalRecall (bool b) { totalRecall = b; rememberSettings(); }
void MkProcessor::setFollowProgramChange (bool b) { followProgramChange = b; rememberSettings(); }

void MkProcessor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

//==============================================================================
// Sending

void MkProcessor::sendNow (const mk::Bytes& b)
{
    const juce::MidiMessage m (b.data(), (int) b.size());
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
    monitor (true, b.data(), (int) b.size());
}

void MkProcessor::push (Out o)
{
    const juce::ScopedLock sl (queueLock);
    if (o.kind == Kind::live && o.key >= 0)
        for (auto& q : outQueue)
            if (q.kind == Kind::live && q.key == o.key)
            {
                q.msgs = std::move (o.msgs);   // a newer value of something still waiting
                return;
            }
    if (o.kind == Kind::dump)
    {
        // A full program supersedes the values still waiting, and any other dump.
        outQueue.erase (std::remove_if (outQueue.begin(), outQueue.end(),
                                        [] (const Out& q) { return q.kind != Kind::request; }), outQueue.end());
        dumpAtMs = -1.0;
        queuedTimbre = -1;
    }
    if (o.timbre >= 0 && o.timbre != queuedTimbre)
    {
        Out sel;
        sel.key = keyTimbreSelect;
        const int ch = channel.load();
        sel.msgs.push_back ({ (uint8_t) (0xb0 | ch), (uint8_t) timbreCc.load(), (uint8_t) (o.timbre == 0 ? 0 : 127) });
        outQueue.push_back (std::move (sel));
        queuedTimbre = o.timbre;
    }
    outQueue.push_back (std::move (o));
}

void MkProcessor::queueLive (int idx, int v)
{
    if (! isOutputOpen())
        return;
    const auto& p = mk::params()[(size_t) idx];
    const auto& d = *p.def;
    mk::Voice voice;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        voice = mk::voiceMode (image);
    }
    const int cc = d.live == mk::Live::cc ? liveCc (d) : 0;
    const bool live = d.live != mk::Live::none && ccEnabled.load() && voice != mk::Voice::vocoder && cc >= 0
                      && ! (p.timbre == 1 && voice == mk::Voice::single) && std::strcmp (d.id, "voice") != 0
                      && ! (p.timbre >= 0 && voice == mk::Voice::layer && timbreCc.load() < 0);
    if (! live)
    {
        queueDump();
        return;
    }
    Out o;
    o.key = idx;
    o.timbre = p.timbre >= 0 && voice == mk::Voice::layer ? p.timbre : (p.timbre >= 0 ? 0 : -2);
    const uint8_t st = (uint8_t) (0xb0 | channel.load());
    const uint8_t val = (uint8_t) mk::liveValue (d, v);
    if (d.live == mk::Live::cc)
        o.msgs.push_back ({ st, (uint8_t) cc, val });
    else
    {
        // The three messages of an NRPN leave together, in one tick: never split by anything else.
        o.msgs.push_back ({ st, 99, (uint8_t) (d.number >> 7) });
        o.msgs.push_back ({ st, 98, (uint8_t) (d.number & 0x7f) });
        o.msgs.push_back ({ st, 6, val });
    }
    push (std::move (o));
}

void MkProcessor::queueDump()
{
    if (! isOutputOpen())
        return;
    const juce::ScopedLock sl (queueLock);
    if (dumpAtMs < 0.0)
        dumpAtMs = juce::jmax (now() + dumpDebounceMs, lastDumpMs + dumpMinIntervalMs);
}

void MkProcessor::queueRequest (const mk::Bytes& m, int expect, double timeoutMs)
{
    Out o;
    o.kind = Kind::request;
    o.msgs.push_back (m);
    o.expect = expect;
    o.timeoutMs = timeoutMs;
    push (std::move (o));
}

void MkProcessor::senderTick (double t)
{
    if (anyDirty.exchange (false))
        processDirty();

    const juce::ScopedLock sl (queueLock);
    if (awaiting)
    {
        if (t < awaitUntilMs)
            return;
        answered (false);
    }
    if (t < nextSendMs || t - lastInMs.load() < quietAfterInputMs)
        return;
    if (dumpAtMs >= 0.0 && t >= dumpAtMs)
    {
        const bool dumpQueued = std::any_of (outQueue.begin(), outQueue.end(), [] (const Out& q) { return q.kind == Kind::dump; });
        dumpAtMs = -1.0;
        if (! dumpQueued)
        {
            Out o;
            o.kind = Kind::dump;
            outQueue.push_back (std::move (o));
            queuedTimbre = -1;
        }
    }
    if (outQueue.empty())
        return;

    Out o = std::move (outQueue.front());
    outQueue.pop_front();
    if (o.kind == Kind::dump)
    {
        mk::Program p;
        {
            const juce::SpinLock::ScopedLockType lock (imageLock);
            p = image;
        }
        o.msgs = { mk::currentProgramDump (channel.load(), p) };
        lastDumpMs = t;
        unitTimbre = -1;
    }
    size_t bytes = 0;
    bool sysex = false;
    for (const auto& m : o.msgs)
    {
        sendNow (m);
        bytes += m.size();
        sysex = sysex || isSysexFunc (m);
        if (m.size() == 3 && (m[0] & 0xf0) == 0xb0)
        {
            recentCc.push_back ({ m[1], m[2], t });
            if (m[1] == timbreCc.load())
                unitTimbre = m[2] == 0 ? 0 : 1;
        }
    }
    if (recentCc.size() > 64)
        recentCc.erase (recentCc.begin(), recentCc.begin() + (long) (recentCc.size() - 64));
    nextSendMs = t + (double) bytes * msPerByte + (sysex ? gapAfterSysexMs : gapAfterShortMs);
    if (o.expect >= 0)
    {
        awaiting = true;
        awaitFunc = o.expect;
        awaitUntilMs = nextSendMs + o.timeoutMs;
    }
}

// queueLock held.
void MkProcessor::answered (bool ok)
{
    if (! awaiting)
        return;
    awaiting = false;
    const int f = awaitFunc;
    awaitFunc = -1;
    nextSendMs = juce::jmax (nextSendMs, now() + gapAfterSysexMs);
    if (! ok)
    {
        if (f == mk::currentDump)
            status ("GET: no answer from the microKORG (MIDI FILTER > SysEx enabled? channel " + juce::String (channel.load() + 1) + "?)");
        else if (f == mk::globalDump)
            status ("Global settings: no answer");
        else if (f == mk::writeCompleted)
            status ("WRITE: no confirmation from the microKORG");
        else if (f == mk::allDump)
            status ("BACKUP: no answer (or incomplete) from the microKORG");
        else if (f == mk::loadCompleted)
            status ("GLOBAL: no confirmation from the microKORG (memory protect? read it again to check)");
        pendingWrite = -1;
        globalSendPending = false;
    }
    busy = std::any_of (outQueue.begin(), outQueue.end(), [] (const Out& q) { return q.kind == Kind::request; });
}

//==============================================================================
// Actions

void MkProcessor::requestGet()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the microKORG port in MENU");
        return;
    }
    busy = true;
    queueRequest (mk::request (channel.load(), mk::currentRequest), mk::currentDump, getTimeoutMs);
    if (global.empty())
        queueRequest (mk::request (channel.load(), mk::globalRequest), mk::globalDump, globalTimeoutMs);
    status ("GET: reading the program in the edit buffer...");
}

void MkProcessor::sendToUnit()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the microKORG port in MENU");
        return;
    }
    Out o;
    o.kind = Kind::dump;
    push (std::move (o));
    status ("SEND: \"" + getProgramName() + "\" into the edit buffer (memory unchanged)");
}

void MkProcessor::undoEdits()
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        image = lastRead;
    }
    applyImage();
    sendToUnit();
    status ("UNDO: back to \"" + getProgramName() + "\" as last read");
}

void MkProcessor::requestBackup()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the microKORG port in MENU");
        return;
    }
    busy = true;
    queueRequest (mk::request (channel.load(), mk::allRequest), mk::allDump, backupTimeoutMs);
    status ("BACKUP: reading all programs and global (about 12 s)...");
}

void MkProcessor::writeProgram (int slot)
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the microKORG port in MENU");
        return;
    }
    slot = juce::jlimit (0, 127, slot);
    // A copy of what the slot held, from the last backup.
    if (library.valid)
    {
        const auto folder = getDataFolder().getChildFile ("Before write");
        folder.createDirectory();
        const auto& old = library.programs[(size_t) slot];
        const auto msg = mk::currentProgramDump (channel.load(), old);
        folder.getChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S ")
                             + juce::String (mk::slotLabel (slot)).replace (".", "") + " " + juce::File::createLegalFileName (mk::getName (old)) + ".syx")
            .replaceWithData (msg.data(), msg.size());
    }
    pendingWrite = slot;
    busy = true;
    Out o;
    o.kind = Kind::dump;
    push (std::move (o));
    queueRequest (mk::writeProgram (channel.load(), slot), mk::writeCompleted, writeTimeoutMs);
    status ("WRITE: \"" + getProgramName() + "\" into " + juce::String (mk::slotLabel (slot)) + "...");
}

juce::String MkProcessor::busyText() const
{
    return busy.load() ? "MIDI busy" : juce::String();
}

void MkProcessor::randomize (RandomScope scope, juce::Random& r)
{
    const auto& ps = mk::params();
    const int t = editTimbre.load();
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        for (const auto& p : ps)
        {
            const auto& d = *p.def;
            const std::string id = d.id;
            const bool inScope = scope == RandomScope::effects ? (p.timbre < 0 && (id.rfind ("mod_", 0) == 0 || id.rfind ("delay_", 0) == 0 || id.rfind ("eq_", 0) == 0))
                               : scope == RandomScope::timbre ? p.timbre == t
                                                              : p.timbre >= 0;
            if (! inScope || id == "assign")
                continue;
            int lo = d.min, hi = d.max;
            // Keep the result playable.
            if (id == "amp_level") lo = 90;
            else if (id == "osc1_level") lo = 70;
            else if (id == "eg2_s") lo = 40;
            else if (id == "eg2_a") hi = 60;
            else if (id == "cutoff") lo = 25;
            else if (id == "pan") { lo = 44; hi = 84; }
            else if (id == "osc1_wave") hi = 5;   // no noise / audio in
            else if (id == "transpose" || id == "tune" || id == "bend") continue;
            else if (id == "delay_depth" || id == "mod_depth") hi = 90;
            mk::write (image, p, lo + r.nextInt (hi - lo + 1));
        }
    }
    applyImage();
    queueDump();
    status ("RANDOMIZE: new sound in the edit buffer (UNDO goes back)");
}

//==============================================================================
// Global

int MkProcessor::liveCc (const mk::ParamDef& d) const
{
    const int slot = mk::ccMapSlot (d.id);
    if (slot < 0)
        return d.number;
    const int m = ccMap[(size_t) slot].load();
    return m == -2 ? d.number : m;
}

void MkProcessor::applyGlobalMap()
{
    if (global.size() < (size_t) mk::globalBytes)
        return;
    for (int i = 0; i < mk::ccMapSize; ++i)
    {
        const int v = mk::global::sbyte (global[(size_t) (mk::global::ccMap + i)]);
        ccMap[(size_t) i] = v >= 0 && v <= 95 ? v : -1;
    }
    const int t = mk::global::sbyte (global[(size_t) mk::global::timbreCc]);
    timbreCc = t >= 0 && t <= 95 ? t : -1;
    ++globalRevision;
    sendChangeMessage();
}

void MkProcessor::readGlobal()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the microKORG port in MENU");
        return;
    }
    queueRequest (mk::request (channel.load(), mk::globalRequest), mk::globalDump, globalTimeoutMs);
    status ("GLOBAL: reading...");
}

bool MkProcessor::sendGlobal (const mk::Bytes& g)
{
    if (! isOutputOpen() || g.size() < (size_t) mk::globalBytes)
        return false;
    auto data = g;
    data[(size_t) mk::global::sysexFilter] |= 0x80;   // never lock the editor out
    // The unit answers on its MIDI channel: the old one for this message, the new one after.
    const int oldCh = channel.load();
    const int newCh = data[(size_t) mk::global::midiCh] & 0x0f;
    globalSendPending = true;
    queueRequest (mk::dump (oldCh, mk::globalDump, data.data(), data.size()), mk::loadCompleted, globalTimeoutMs * 2);
    if (newCh != oldCh)
        setChannel (newCh);
    {
        global = data;
    }
    applyGlobalMap();
    status ("GLOBAL: sending to the microKORG...");
    return true;
}

//==============================================================================
// Library and files

static juce::File& dataFolderOverride()
{
    static juce::File f;
    return f;
}

void MkProcessor::setDataFolderForTest (const juce::File& folder) { dataFolderOverride() = folder; }

juce::File MkProcessor::getDataFolder() const
{
    if (dataFolderOverride() != juce::File())
        return dataFolderOverride();
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("microKORG Editor");
}

std::vector<mk::Bytes> MkProcessor::readSysexFile (const juce::File& f)
{
    std::vector<mk::Bytes> out;
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb))
        return out;
    const auto* d = static_cast<const uint8_t*> (mb.getData());
    const size_t n = mb.getSize();
    for (size_t i = 0; i < n; ++i)
        if (d[i] == 0xf0)
        {
            size_t j = i + 1;
            while (j < n && d[j] != 0xf7 && d[j] != 0xf0)
                ++j;
            if (j < n && d[j] == 0xf7)
                out.emplace_back (d + i, d + j + 1);
            i = j - (j < n && d[j] == 0xf0 ? 1 : 0);
        }
    return out;
}

static std::vector<juce::File>& extraNameFolders()
{
    static std::vector<juce::File> v;
    return v;
}

void MkProcessor::addNameSearchFolderForTest (const juce::File& f) { extraNameFolders().push_back (f); }

int MkProcessor::fillMissingNames (mk::Program* programs, int count)
{
    const juce::ScopedLock sl (nameLock);
    if (! nameIndexBuilt)
    {
        nameIndexBuilt = true;
        std::vector<juce::File> folders { getDataFolder() };
        if (dataFolderOverride() == juce::File())
        {
            const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
            folders.push_back (juce::File ("/Library/Audio/Presets/Mystery Islands Music"));
            folders.push_back (home.getChildFile ("Library/Audio/Presets/Mystery Islands Music"));
            folders.push_back (home.getChildFile ("Library/Audio/Presets/AURA Plugins"));
            folders.push_back (home.getChildFile ("Music/AURA Plugins"));
        }
        for (const auto& x : extraNameFolders())
            folders.push_back (x);
        for (const auto& folder : folders)
        {
            if (! folder.isDirectory())
                continue;
            juce::Array<juce::File> files;
            folder.findChildFiles (files, juce::File::findFiles, true, "*.syx;*.SYX;*.mid");
            files.sort();
            for (const auto& f : files)
            {
                if (f.getSize() > 2 * 1024 * 1024)
                    continue;
                for (const auto& m : readSysexFile (f))
                    if (auto p = mk::parse (m.data(), m.size()))
                    {
                        int n = p->func == mk::currentDump ? 1 : (p->func == mk::programsDump || p->func == mk::allDump) ? mk::numPrograms : 0;
                        for (int i = 0; i < n; ++i)
                        {
                            mk::Program prog;
                            std::memcpy (prog.data(), p->data.data() + i * mk::programBytes, mk::programBytes);
                            const auto name = mk::getName (prog);
                            if (! name.empty())
                                nameIndex.emplace (mk::soundKey (prog), name);
                        }
                    }
            }
        }
    }
    int filled = 0;
    for (int i = 0; i < count; ++i)
        if (mk::getName (programs[i]).empty())
        {
            const auto it = nameIndex.find (mk::soundKey (programs[i]));
            if (it != nameIndex.end())
            {
                mk::setName (programs[i], it->second);
                ++filled;
            }
        }
    return filled;
}

void MkProcessor::setLibraryFromPrograms (const uint8_t* data, const juce::String& source, int side, const juce::File& file)
{
    auto& lib = libs[(size_t) (side & 1)];
    for (int i = 0; i < mk::numPrograms; ++i)
        std::memcpy (lib.programs[(size_t) i].data(), data + i * mk::programBytes, mk::programBytes);
    fillMissingNames (lib.programs.data(), mk::numPrograms);
    lib.valid = true;
    lib.modified = false;
    lib.source = source;
    lib.file = file;
    ++libraryRevision;
    sendChangeMessage();
}

std::optional<std::array<mk::Program, mk::numPrograms>> MkProcessor::readBank (const juce::File& f)
{
    if (f.getSize() > 4 * 1024 * 1024)
        return std::nullopt;
    for (const auto& m : readSysexFile (f))
        if (auto p = mk::parse (m.data(), m.size()))
            if (p->func == mk::programsDump || p->func == mk::allDump)
            {
                std::array<mk::Program, mk::numPrograms> out;
                for (int i = 0; i < mk::numPrograms; ++i)
                    std::memcpy (out[(size_t) i].data(), p->data.data() + i * mk::programBytes, mk::programBytes);
                fillMissingNames (out.data(), mk::numPrograms);
                return out;
            }
    return std::nullopt;
}

bool MkProcessor::loadBank (const juce::File& f, int side)
{
    for (const auto& m : readSysexFile (f))
        if (auto p = mk::parse (m.data(), m.size()))
            if (p->func == mk::programsDump || p->func == mk::allDump)
            {
                setLibraryFromPrograms (p->data.data(), f.getFileNameWithoutExtension(), side, f);
                return true;
            }
    return false;
}

bool MkProcessor::saveBank (const juce::File& f, int side)
{
    auto& lib = libs[(size_t) (side & 1)];
    if (! lib.valid)
        return false;
    mk::Bytes data ((size_t) (mk::programBytes * mk::numPrograms));
    for (int i = 0; i < mk::numPrograms; ++i)
        std::memcpy (data.data() + i * mk::programBytes, lib.programs[(size_t) i].data(), mk::programBytes);
    const auto m = mk::dump (channel.load(), mk::programsDump, data.data(), data.size());
    f.getParentDirectory().createDirectory();
    if (! f.replaceWithData (m.data(), m.size()))
        return false;
    lib.modified = false;
    lib.source = f.getFileNameWithoutExtension();
    lib.file = f;
    ++libraryRevision;
    sendChangeMessage();
    return true;
}

void MkProcessor::copyProgram (const mk::Program& p, int toSide, int toSlot)
{
    auto& lib = libs[(size_t) (toSide & 1)];
    if (! lib.valid)
    {
        // An empty bank: start from init programs.
        for (auto& q : lib.programs)
            q = mk::initProgram();
        lib.valid = true;
        lib.source = "New bank";
        lib.file = juce::File();
    }
    lib.programs[(size_t) (toSlot & 0x7f)] = p;
    lib.modified = true;
    ++libraryRevision;
    sendChangeMessage();
}

juce::Array<juce::File> MkProcessor::auraBankFolders()
{
    juce::Array<juce::File> out;
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    for (const auto& root : { juce::File ("/Library/Audio/Presets/Mystery Islands Music"),
                              home.getChildFile ("Library/Audio/Presets/Mystery Islands Music"),
                              home.getChildFile ("Library/Audio/Presets/AURA Plugins"),
                              home.getChildFile ("Music/AURA Plugins") })
    {
        juce::Array<juce::File> dirs;
        if (root.isDirectory())
            root.findChildFiles (dirs, juce::File::findDirectories, false);
        for (const auto& d : dirs)
            if (d.getFileName().containsIgnoreCase ("microK"))
            {
                juce::Array<juce::File> files;
                d.findChildFiles (files, juce::File::findFiles, true, "*.syx;*.SYX;*.mid");
                if (! files.isEmpty())
                    out.add (d);
            }
    }
    return out;
}

juce::StringArray MkProcessor::getExtraBankFolders()
{
    juce::StringArray a;
    a.addLines (appProperties.getUserSettings()->getValue ("bankFolders"));
    a.removeEmptyStrings();
    return a;
}

void MkProcessor::setExtraBankFolders (const juce::StringArray& a)
{
    appProperties.getUserSettings()->setValue ("bankFolders", a.joinIntoString ("\n"));
    appProperties.saveIfNeeded();
}

void MkProcessor::auditionLibraryProgram (int slot, int side)
{
    const auto& lib = libs[(size_t) (side & 1)];
    if (! lib.valid)
        return;
    auditionProgram (lib.programs[(size_t) (slot & 0x7f)], lib.source + " " + mk::slotLabel (slot));
}

void MkProcessor::auditionProgram (const mk::Program& p, const juce::String& where)
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        image = p;
    }
    applyImage();
    sendToUnit();
    status (where + " \"" + getProgramName() + "\" in the edit buffer (not written)");
}

bool MkProcessor::saveProgramFile (const juce::File& f) const
{
    const auto m = mk::currentProgramDump (channel.load(), getProgram());
    return f.replaceWithData (m.data(), m.size());
}

bool MkProcessor::loadProgramFile (const juce::File& f)
{
    for (const auto& m : readSysexFile (f))
        if (auto p = mk::parse (m.data(), m.size()))
            if (p->func == mk::currentDump)
            {
                {
                    const juce::SpinLock::ScopedLockType lock (imageLock);
                    std::memcpy (image.data(), p->data.data(), mk::programBytes);
                }
                applyImage();
                queueDump();
                status ("Loaded \"" + getProgramName() + "\" from " + f.getFileName());
                return true;
            }
    if (loadBank (f))
    {
        status ("Bank " + f.getFileName() + " in the library");
        return true;
    }
    return false;
}

//==============================================================================
// Incoming

void MkProcessor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (m.isActiveSense() || m.isMidiClock())
        return;
    lastInMs = now();
    midiInActivity = true;
    const juce::ScopedLock sl (inLock);
    if (m.isSysEx())
        incomingRaw.emplace_back (m.getRawData(), (size_t) m.getRawDataSize());
    else if (m.isController())
        incomingCc.push_back ({ m.getChannel() - 1, m.getControllerNumber(), m.getControllerValue() });
    else if (m.isProgramChange())
        incomingCc.push_back ({ m.getChannel() - 1, -1, m.getProgramChangeNumber() });
}

void MkProcessor::timerCallback()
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
        if (auto p = mk::parse (d, raw.getSize()))
            handle (*p, raw);
    }
    for (const auto& c : ccs)
    {
        monitor (false, nullptr, 0);
        handleCc (c[0], c[1], c[2]);
    }
    if (getAtMs >= 0.0 && now() >= getAtMs)
    {
        getAtMs = -1.0;
        requestGet();
    }
    if (recallPending && isOutputOpen())
    {
        recallPending = false;
        sendToUnit();
    }
}

void MkProcessor::handle (const mk::Parsed& p, const juce::MemoryBlock& raw)
{
    auto settle = [this] (int expected)
    {
        const juce::ScopedLock sl (queueLock);
        if (awaiting && awaitFunc == expected)
            answered (true);
    };
    switch (p.func)
    {
        case mk::currentDump:
        {
            mk::Program got;
            std::memcpy (got.data(), p.data.data(), mk::programBytes);
            fillMissingNames (&got, 1);
            {
                const juce::SpinLock::ScopedLockType lock (imageLock);
                image = got;
                lastRead = image;
            }
            soundKnown = true;
            applyImage();
            settle (mk::currentDump);
            status ("GET: \"" + getProgramName() + "\"" + (mk::voiceMode (getProgram()) == mk::Voice::vocoder ? " (vocoder: edit in v0.2)" : ""));
            break;
        }
        case mk::globalDump:
        case mk::allDump:
        case mk::programsDump:
        {
            const uint8_t* g = nullptr;
            if (p.func == mk::globalDump)
                g = p.data.data();
            else
            {
                setLibraryFromPrograms (p.data.data(), "microKORG");
                if (p.func == mk::allDump && p.data.size() >= (size_t) (mk::programBytes * mk::numPrograms + 18))
                    g = p.data.data() + mk::programBytes * mk::numPrograms;
            }
            if (g != nullptr)
            {
                const size_t n = p.data.size() - (size_t) (g - p.data.data());
                global.assign (g, g + n);
                applyGlobalMap();
                memoryProtect = (g[5] & 1) != 0;
                ccEnabled = ((g[17] >> 2) & 1) != 0;
                const int unitCh = g[9] & 0x0f;
                if (unitCh != channel.load())
                    status ("Note: the microKORG global MIDI CH is " + juce::String (unitCh + 1) + ", the editor uses " + juce::String (channel.load() + 1));
                if (! ccEnabled.load())
                    status ("Note: MIDI FILTER > CONTROL CHANGE is off on the microKORG: every edit goes as a full program");
            }
            if (p.func == mk::allDump)
            {
                const auto folder = getDataFolder().getChildFile ("Backups");
                folder.createDirectory();
                const auto file = folder.getChildFile ("Backup " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".syx");
                file.replaceWithData (raw.getData(), raw.getSize());
                library.source = file.getFileNameWithoutExtension();
                library.file = file;
                settle (mk::allDump);
                status ("BACKUP: 128 programs + global saved in " + file.getFileName());
            }
            else
                settle (p.func);
            break;
        }
        case mk::writeCompleted:
        {
            const int slot = pendingWrite;
            pendingWrite = -1;
            if (slot >= 0)
            {
                library.programs[(size_t) slot] = getProgram();
                ++libraryRevision;
                sendChangeMessage();
            }
            settle (mk::writeCompleted);
            status ("WRITE: done" + (slot >= 0 ? " (" + juce::String (mk::slotLabel (slot)) + ")" : juce::String()));
            break;
        }
        case mk::writeError:
            pendingWrite = -1;
            settle (mk::writeCompleted);
            status ("WRITE refused: memory protect is on (SHIFT + 8, WRITE PROTECT OFF)");
            break;
        case mk::loadCompleted:
            settle (mk::loadCompleted);
            if (globalSendPending)
            {
                globalSendPending = false;
                status ("GLOBAL: sent and accepted by the microKORG");
                queueRequest (mk::request (channel.load(), mk::globalRequest), mk::globalDump, globalTimeoutMs);
            }
            break;
        case mk::loadError:
            settle (mk::loadCompleted);
            globalSendPending = false;
            status ("The microKORG refused the data (DATA LOAD ERROR: memory protect on?)");
            break;
        case mk::formatError: status ("The microKORG reports a DATA FORMAT ERROR"); break;
        default: break;
    }
}

bool MkProcessor::isEcho (int cc, int value, double t)
{
    const juce::ScopedLock sl (queueLock);
    for (auto it = recentCc.begin(); it != recentCc.end(); ++it)
        if (it->cc == cc && it->value == value && t - it->t < echoWindowMs)
        {
            recentCc.erase (it);
            return true;
        }
    return false;
}

void MkProcessor::handleCc (int ch, int cc, int value)
{
    if (ch != channel.load())
        return;
    if (cc < 0)
    {
        unitProgram = value;
        status ("The microKORG is on " + juce::String (mk::slotLabel (value)));
        if (followProgramChange)
            getAtMs = now() + 300.0;
        sendChangeMessage();
        return;
    }
    if (isEcho (cc, value, now()))
        return;
    if (cc == timbreCc.load())
    {
        {
            const juce::ScopedLock sl (queueLock);
            unitTimbre = queuedTimbre = value == 0 ? 0 : value == 1 ? -1 : 1;
        }
        if (value != 1)
            setEditTimbre (value == 0 ? 0 : 1);
        return;
    }
    if (cc == 99) { nrpnMsb = value; return; }
    if (cc == 98) { nrpnLsb = value; return; }
    int number = cc, live = 1;
    if (cc == 6)
    {
        if (nrpnMsb < 0 || nrpnLsb < 0)
            return;
        number = mk::nrpn (nrpnMsb, nrpnLsb);
        live = 2;
    }
    const auto voice = mk::voiceMode (getProgram());
    if (voice == mk::Voice::vocoder)
        return;
    int t;
    {
        const juce::ScopedLock sl (queueLock);
        t = unitTimbre;
    }
    const auto& ps = mk::params();
    for (size_t i = 0; i < ps.size(); ++i)
    {
        const auto& d = *ps[i].def;
        if ((live == 1 && (d.live != mk::Live::cc || liveCc (d) != number)) || (live == 2 && (d.live != mk::Live::nrpn || d.number != number)))
            continue;
        if (ps[i].timbre >= 0 && t >= 0 && ps[i].timbre != t)
            continue;   // t < 0: both timbres (edit sync) or unknown
        if (ps[i].timbre == 1 && voice == mk::Voice::single)
            continue;
        applyFromUnit ((int) i, mk::fromLive (d, value));
    }
}

//==============================================================================
// Status, monitor, state

void MkProcessor::status (const juce::String& s)
{
    const juce::ScopedLock sl (inLock);
    statusQueue.add (s);
}

juce::String MkProcessor::takeStatus()
{
    const juce::ScopedLock sl (inLock);
    if (statusQueue.isEmpty())
        return {};
    const auto s = statusQueue[0];
    statusQueue.remove (0);
    return s;
}

void MkProcessor::monitor (bool out, const uint8_t* p, int n)
{
    if (p == nullptr || n <= 0)
        return;
    juce::String line = juce::Time::getCurrentTime().formatted ("%H:%M:%S ") + (out ? "OUT " : "IN  ")
                        + toHex (p, (size_t) juce::jmin (n, 20)) + (n > 20 ? " ... (" + juce::String (n) + " bytes)" : juce::String());
    const juce::ScopedLock sl (monitorLock);
    monitorLines.add (line);
    if (monitorLines.size() > 300)
        monitorLines.removeRange (0, monitorLines.size() - 300);
}

juce::StringArray MkProcessor::getMonitor() const
{
    const juce::ScopedLock sl (monitorLock);
    return monitorLines;
}

void MkProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto& s = apvts.state;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        s.setProperty (StateIDs::image, toHex (image.data(), image.size()), nullptr);
        s.setProperty (StateIDs::lastRead, toHex (lastRead.data(), lastRead.size()), nullptr);
    }
    s.setProperty (StateIDs::known, soundKnown.load(), nullptr);
    s.setProperty (StateIDs::timbre, editTimbre.load(), nullptr);
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void MkProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    const auto& s = apvts.state;
    bool had;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        had = fromHex (s.getProperty (StateIDs::image).toString(), image);
        if (! fromHex (s.getProperty (StateIDs::lastRead).toString(), lastRead))
            lastRead = image;
    }
    editTimbre = juce::jlimit (0, 1, (int) s.getProperty (StateIDs::timbre, 0));
    applyImage();
    // Restoring the parameters must not send anything.
    for (size_t i = 0; i < mk::params().size(); ++i)
        dirty[i] = false;
    if (had && (bool) s.getProperty (StateIDs::known, false) && totalRecall)
    {
        recallPending = true;
        status ("Project sound \"" + getProgramName() + "\": total recall sends it to the microKORG");
    }
    else if (had)
        status ("Project sound \"" + getProgramName() + "\" restored: SEND plays it on the microKORG");
}

juce::AudioProcessorEditor* MkProcessor::createEditor() { return new MkEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MkProcessor(); }
