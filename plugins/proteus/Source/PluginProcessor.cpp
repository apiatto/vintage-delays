#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int senderIntervalMs = 2;
constexpr double paramTimeoutMs = 800.0, presetTimeoutMs = 1500.0, bulkGapTimeoutMs = 4000.0, versionTimeoutMs = 800.0;

namespace StateIDs
{
const juce::Identifier image { "image" }, lastRead { "lastRead" }, known { "soundKnown" }, number { "presetNumber" };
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
            if (d.name.toLowerCase().contains ("proteus"))
                return d.identifier;
    return {};
}

juce::String toHex (const uint8_t* d, size_t n) { return juce::String::toHexString (d, (int) n, 0); }

juce::String presetToString (const pr::Preset& p)
{
    juce::StringArray a;
    for (int v : p)
        a.add (juce::String (v));
    return a.joinIntoString (",");
}

bool presetFromString (const juce::String& s, pr::Preset& p)
{
    juce::StringArray a;
    a.addTokens (s, ",", "");
    if (a.size() != pr::numParams)
        return false;
    for (int i = 0; i < pr::numParams; ++i)
        p[(size_t) i] = a[i].getIntValue();
    return true;
}

juce::File& dataFolderOverride()
{
    static juce::File f;
    return f;
}
} // namespace

//==============================================================================

PrProcessor::PrProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ProteusEditor", createLayout())
{
    const auto& ps = pr::params();
    dirty.reset (new std::atomic<bool>[ps.size()]);
    for (size_t i = 0; i < ps.size(); ++i)
    {
        dirty[i] = false;
        values.push_back (apvts.getRawParameterValue (ps[i].id));
        apvts.addParameterListener (ps[i].id, this);
        mirror.push_back (image[(size_t) ps[i].num]);
    }

    juce::PropertiesFile::Options options;
    options.applicationName = "Proteus Editor";
    options.folderName = "Slopebox Audio";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);
    auto* settings = appProperties.getUserSettings();
    deviceId = juce::jlimit (0, 15, settings->getIntValue ("deviceId", 0));
    totalRecall = settings->getBoolValue ("totalRecall", false);

    applyImage();
    if (! isHostedByValidator())
        loadLatestBackup();
    openPortsFromState();
    juce::Timer::startTimerHz (30);
    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

PrProcessor::~PrProcessor()
{
    juce::HighResolutionTimer::stopTimer();
    juce::Timer::stopTimer();
    for (const auto& p : pr::params())
        apvts.removeParameterListener (p.id, this);
    if (midiIn != nullptr)
        midiIn->stop();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiIn.reset();
    midiOut.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout PrProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& p : pr::params())
    {
        const auto* def = &p;
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { p.id, 1 }, p.label, p.min, p.max, p.def,
            AudioParameterIntAttributes().withStringFromValueFunction ([def] (int v, int) { return String (pr::text (*def, v)); })));
    }
    return layout;
}

bool PrProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void PrProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // No audio and no MIDI from here: the Proteus comes back through the audio interface.
    buffer.clear();
    midi.clear();
}

double PrProcessor::now() const { return testNowMs >= 0.0 ? testNowMs : juce::Time::getMillisecondCounterHiRes(); }

int PrProcessor::paramIndex (const juce::String& id)
{
    const auto& ps = pr::params();
    for (size_t i = 0; i < ps.size(); ++i)
        if (id == juce::String (ps[i].id))
            return (int) i;
    return -1;
}

int PrProcessor::indexOfNumber (int num)
{
    const auto& ps = pr::params();
    for (size_t i = 0; i < ps.size(); ++i)
        if (ps[i].num == num)
            return (int) i;
    return -1;
}

int PrProcessor::getValue (int idx) const
{
    if (idx < 0 || idx >= (int) values.size())
        return 0;
    return juce::roundToInt (values[(size_t) idx]->load());
}

void PrProcessor::setValue (int idx, int v)
{
    if (idx < 0 || idx >= (int) values.size())
        return;
    const auto& d = pr::params()[(size_t) idx];
    lastTouchedIdx = idx;
    if (auto* p = apvts.getParameter (d.id))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (d.min, d.max, v)));
}

juce::String PrProcessor::valueText (int idx, int v) const
{
    if (idx < 0 || idx >= (int) values.size())
        return {};
    return pr::text (pr::params()[(size_t) idx], v);
}

// Any thread, the audio thread included (automation): only marks the value.
void PrProcessor::parameterChanged (const juce::String& id, float)
{
    const int idx = paramIndex (id);
    if (idx < 0)
        return;
    dirty[(size_t) idx] = true;
    anyDirty = true;
}

// Sender thread: the changed values into the image, and out to the unit.
void PrProcessor::processDirty()
{
    const auto& ps = pr::params();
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
                image[(size_t) ps[i].num] = v;
                changed = true;
            }
        }
        if (changed)
            queueLive (ps[i].num, v);
    }
}

pr::Preset PrProcessor::getPreset() const
{
    const juce::SpinLock::ScopedLockType lock (imageLock);
    return image;
}

juce::String PrProcessor::getPresetName() const { return pr::trimmed (pr::presetName (getPreset())); }

void PrProcessor::setPresetName (const juce::String& s)
{
    pr::Preset p;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        pr::setPresetName (image, s.toStdString());
        p = image;
    }
    for (int i = 0; i < 12; ++i)
        queueLive (i, p[(size_t) i]);
    sendChangeMessage();
}

// Writes the image into the parameters without sending anything back.
void PrProcessor::applyImage()
{
    const auto& ps = pr::params();
    std::vector<int> v (ps.size());
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        for (size_t i = 0; i < ps.size(); ++i)
            mirror[i] = v[i] = juce::jlimit (ps[i].min, ps[i].max, image[(size_t) ps[i].num]);
    }
    for (size_t i = 0; i < ps.size(); ++i)
        if (auto* p = apvts.getParameter (ps[i].id))
            if (juce::roundToInt (values[i]->load()) != v[i])
                p->setValueNotifyingHost (p->convertTo0to1 ((float) v[i]));
    // What the host sent back as "changed" is the image itself: nothing to send.
    for (size_t i = 0; i < ps.size(); ++i)
        dirty[i] = false;
    sendChangeMessage();
}

void PrProcessor::applyFromUnit (int idx, int v)
{
    const auto& p = pr::params()[(size_t) idx];
    v = juce::jlimit (p.min, p.max, v);
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        image[(size_t) p.num] = v;
        mirror[(size_t) idx] = v;
    }
    if (auto* prm = apvts.getParameter (p.id))
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v));
    dirty[(size_t) idx] = false;
}

//==============================================================================
// Ports and settings

void PrProcessor::setOutputPort (const juce::String& identifier)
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

void PrProcessor::setInputPort (const juce::String& identifier)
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

bool PrProcessor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }
bool PrProcessor::isInputOpen() const { return midiIn != nullptr || testSink != nullptr; }

// Under a plug-in validator no port is ever opened: it moves every parameter.
bool PrProcessor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval") || host.contains ("_test") || host.contains ("_snapshot");
}

void PrProcessor::openPortsFromState()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    setOutputPort (findDevice (juce::MidiOutput::getAvailableDevices(), s->getValue ("outPort"), s->getValue ("outPortName")));
    setInputPort (findDevice (juce::MidiInput::getAvailableDevices(), s->getValue ("inPort"), s->getValue ("inPortName")));
}

void PrProcessor::rememberSettings()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    s->setValue ("outPort", outPortId);
    s->setValue ("outPortName", outPortName);
    s->setValue ("inPort", inPortId);
    s->setValue ("inPortName", inPortName);
    s->setValue ("deviceId", deviceId.load());
    s->setValue ("totalRecall", totalRecall);
    s->saveIfNeeded();
}

void PrProcessor::setDeviceId (int d) { deviceId = juce::jlimit (0, 15, d); rememberSettings(); sendChangeMessage(); }
void PrProcessor::setTotalRecall (bool b) { totalRecall = b; rememberSettings(); }

void PrProcessor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

//==============================================================================
// Sending

void PrProcessor::sendNow (const pr::Bytes& b)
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

void PrProcessor::push (Out o)
{
    const juce::ScopedLock sl (queueLock);
    if (o.kind == Kind::live && o.key >= 0)
        for (auto& q : outQueue)
            if (q.kind == Kind::live && q.key == o.key)
            {
                q.msg = std::move (o.msg);   // a newer value of something still waiting
                return;
            }
    outQueue.push_back (std::move (o));
}

void PrProcessor::queueLive (int num, int value)
{
    if (! isOutputOpen())
        return;
    Out o;
    o.key = num;
    o.msg = pr::paramMessage (deviceId.load(), num, value);
    push (std::move (o));
}

void PrProcessor::queueRequest (const pr::Bytes& m, Purpose purpose, uint8_t cmd, int number, int count, double timeoutMs)
{
    Out o;
    o.kind = Kind::request;
    o.msg = m;
    o.purpose = purpose;
    o.expectCmd = cmd;
    o.expectNumber = number;
    o.expectCount = count;
    o.timeoutMs = timeoutMs;
    busy = true;
    push (std::move (o));
}

void PrProcessor::senderTick (double t)
{
    if (anyDirty.exchange (false))
        processDirty();

    const juce::ScopedLock sl (queueLock);
    if (awaiting)
    {
        if (t < awaitUntilMs)
            return;
        finish (false);
    }
    if (t < nextSendMs || t - lastInMs.load() < quietAfterInputMs || outQueue.empty())
        return;

    Out o = std::move (outQueue.front());
    outQueue.pop_front();
    sendNow (o.msg);
    nextSendMs = t + (double) o.msg.size() * msPerByte + (o.kind == Kind::block ? gapAfterPresetMs : gapAfterParamMs);
    if (o.kind == Kind::request)
    {
        awaiting = true;
        awaitLeft = o.expectCount;
        awaitUntilMs = nextSendMs + o.timeoutMs;
        awaitingFor = std::move (o);
    }
}

// queueLock held.
void PrProcessor::finish (bool ok)
{
    if (! awaiting)
        return;
    awaiting = false;
    finishedList.emplace_back (awaitingFor.purpose, ok);
    awaitingFor = {};
    nextSendMs = juce::jmax (nextSendMs, now() + gapAfterParamMs);
    busy = std::any_of (outQueue.begin(), outQueue.end(), [] (const Out& q) { return q.kind == Kind::request; });
}

//==============================================================================
// Actions

void PrProcessor::requestGet()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the Proteus port in SETUP");
        return;
    }
    const int dev = deviceId.load();
    if (unitVersion.isEmpty())
        queueRequest (pr::simpleRequest (dev, pr::versionRequest), pVersion, pr::versionData, -1, 1, versionTimeoutMs);
    queueRequest (pr::requestParam (dev, pr::gCurrentPreset), pCurrent, pr::paramValue, pr::gCurrentPreset, 1, paramTimeoutMs);
    getRetries = 0;
    status ("GET: reading the current preset...");
}

void PrProcessor::selectPreset (int number)
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the Proteus port in SETUP");
        return;
    }
    number = juce::jlimit (0, pr::numPresets - 1, number);
    const int dev = deviceId.load();
    Out o;
    o.key = pr::gCurrentPreset;
    o.msg = pr::paramMessage (dev, pr::gCurrentPreset, number);
    push (std::move (o));
    readingPreset = number;
    queueRequest (pr::requestPreset (dev, number), pPreset, pr::presetData, number, 1, presetTimeoutMs);
    status ("Preset " + juce::String (pr::presetLabel (number)) + ": selecting and reading...");
}

void PrProcessor::sendToUnit()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the Proteus port in SETUP");
        return;
    }
    const auto p = getPreset();
    for (int i = 0; i < pr::numParams; ++i)
        queueLive (i, p[(size_t) i]);
    status ("SEND: \"" + getPresetName() + "\" into the current preset (memory unchanged until STORE)");
}

void PrProcessor::undoEdits()
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        image = lastRead;
    }
    applyImage();
    sendToUnit();
    status ("UNDO: back to \"" + getPresetName() + "\" as last read");
}

void PrProcessor::initPreset()
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        image = pr::initPreset();
    }
    applyImage();
    sendToUnit();
    status ("INIT: a plain preset in the editor (UNDO goes back)");
}

void PrProcessor::requestBackup()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the Proteus port in SETUP");
        return;
    }
    collected.clear();
    queueRequest (pr::requestPreset (deviceId.load(), pr::xrRam), pBackup, pr::presetData, -1, pr::numRam, bulkGapTimeoutMs);
    status ("BACKUP: reading RAM presets 000-255 (about 35 s)...");
}

void PrProcessor::requestRomNames()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the Proteus port in SETUP");
        return;
    }
    collected.clear();
    queueRequest (pr::requestPreset (deviceId.load(), pr::xrRom), pRom, pr::presetData, -1, pr::numPresets - pr::numRam, bulkGapTimeoutMs);
    status ("ROM: reading factory presets 256-383 (about 18 s)...");
}

// Step 1: read what the slot holds, for the copy. The preset itself goes out only once that copy
// is saved (see finished()).
void PrProcessor::storePreset (int slot)
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the Proteus port in SETUP");
        return;
    }
    if (slot < 0 || slot >= pr::numRam)
    {
        status ("STORE: only RAM presets 000-255 can be written");
        return;
    }
    storeSlot = slot;
    storedImage = getPreset();
    collected.clear();
    queueRequest (pr::requestPreset (deviceId.load(), slot), pStoreBefore, pr::presetData, slot, 1, presetTimeoutMs);
    status ("STORE: reading " + juce::String (pr::presetLabel (slot)) + " before writing...");
}

//==============================================================================
// Library and files

void PrProcessor::setDataFolderForTest (const juce::File& folder) { dataFolderOverride() = folder; }

juce::File PrProcessor::getDataFolder() const
{
    if (dataFolderOverride() != juce::File())
        return dataFolderOverride();
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Proteus Editor");
}

static std::vector<pr::Parsed> readPresets (const juce::File& f)
{
    std::vector<pr::Parsed> out;
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb))
        return out;
    for (const auto& m : pr::splitSysex (static_cast<const uint8_t*> (mb.getData()), mb.getSize()))
        if (auto p = pr::parse (m.data(), m.size()))
            if (p->cmd == pr::presetData && p->checksumOk)
                out.push_back (*p);
    return out;
}

bool PrProcessor::loadBackupFile (const juce::File& f)
{
    const auto presets = readPresets (f);
    int n = 0;
    for (const auto& p : presets)
        if (p.number >= 0 && p.number < pr::numPresets)
        {
            unitLib[(size_t) p.number] = { true, p.preset };
            ++n;
        }
    if (n == 0)
        return false;
    unitLibSource = f.getFileNameWithoutExtension();
    ++libraryRevision;
    sendChangeMessage();
    return true;
}

void PrProcessor::loadLatestBackup()
{
    const auto folder = getDataFolder().getChildFile ("Backups");
    juce::Array<juce::File> files;
    folder.findChildFiles (files, juce::File::findFiles, false, "Backup *.syx");
    files.sort();
    if (! files.isEmpty())
        loadBackupFile (files.getLast());
    const auto rom = folder.getChildFile ("ROM 256-383.syx");
    if (rom.existsAsFile())
        for (const auto& p : readPresets (rom))
            if (p.number >= pr::numRam && p.number < pr::numPresets)
                unitLib[(size_t) p.number] = { true, p.preset };
}

bool PrProcessor::loadFile (const juce::File& f)
{
    const auto presets = readPresets (f);
    if (presets.empty())
    {
        status ("LOAD: no Proteus preset in " + f.getFileName());
        return false;
    }
    if (presets.size() == 1)
    {
        {
            const juce::SpinLock::ScopedLockType lock (imageLock);
            image = presets[0].preset;
        }
        applyImage();
        sendToUnit();
        status ("LOAD: \"" + getPresetName() + "\" from " + f.getFileName() + " (STORE to keep it in the Proteus)");
        return true;
    }
    fileLib.clear();
    for (const auto& p : presets)
        fileLib.push_back (p.preset);
    fileLibSource = f.getFileName();
    ++libraryRevision;
    sendChangeMessage();
    status ("LOAD: " + juce::String ((int) presets.size()) + " presets from " + f.getFileName() + " in the library (FILE)");
    return true;
}

void PrProcessor::auditionFilePreset (int index)
{
    if (index < 0 || index >= (int) fileLib.size())
        return;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        image = fileLib[(size_t) index];
    }
    applyImage();
    sendToUnit();
}

bool PrProcessor::savePresetFile (const juce::File& f) const
{
    const auto msg = pr::presetMessage (deviceId.load(), juce::jmax (0, presetNumber.load()), getPreset());
    return f.replaceWithData (msg.data(), msg.size());
}

//==============================================================================
// Incoming

void PrProcessor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (m.isActiveSense() || m.isMidiClock())
        return;
    lastInMs = now();
    midiInActivity = true;
    if (m.isSysEx())
    {
        const juce::ScopedLock sl (inLock);
        incomingRaw.emplace_back (m.getRawData(), (size_t) m.getRawDataSize());
    }
}

void PrProcessor::timerCallback()
{
    std::vector<juce::MemoryBlock> raws;
    {
        const juce::ScopedLock sl (inLock);
        std::swap (raws, incomingRaw);
    }
    for (const auto& raw : raws)
    {
        const auto* d = static_cast<const uint8_t*> (raw.getData());
        monitor (false, d, (int) raw.getSize());
        if (auto p = pr::parse (d, raw.getSize()))
            handle (*p, raw);
    }
    std::vector<std::pair<Purpose, bool>> done;
    {
        const juce::ScopedLock sl (queueLock);
        std::swap (done, finishedList);
    }
    for (const auto& f : done)
        finished (f.first, f.second);
    if (recallPending && isOutputOpen())
    {
        recallPending = false;
        sendToUnit();
    }
}

void PrProcessor::handle (const pr::Parsed& p, const juce::MemoryBlock& raw)
{
    if (p.dev != deviceId.load())
        return;
    Purpose purpose = pNone;
    {
        const juce::ScopedLock sl (queueLock);
        if (awaiting && p.cmd == awaitingFor.expectCmd && (awaitingFor.expectNumber < 0 || awaitingFor.expectNumber == p.number))
        {
            purpose = awaitingFor.purpose;
            awaitUntilMs = now() + (awaitingFor.expectCount > 1 ? bulkGapTimeoutMs : awaitingFor.timeoutMs);
            if (--awaitLeft <= 0)
                finish (true);
        }
    }

    if (p.cmd == pr::versionData)
    {
        unitVersion = (p.xr ? "XR " : "") + juce::String (p.version);
        sendChangeMessage();
        return;
    }
    if (p.cmd == pr::paramValue)
    {
        if (purpose == pCurrent)
        {
            presetNumber = p.value;
            readingPreset = p.value;
            queueRequest (pr::requestPreset (deviceId.load(), p.value), pPreset, pr::presetData, p.value, 1, presetTimeoutMs);
        }
        else if (p.number < pr::numParams)
        {
            // A value the unit sends on its own (an edit on its panel): follow it.
            if (const int idx = indexOfNumber (p.number); idx >= 0)
                applyFromUnit (idx, p.value);
            else
            {
                const juce::SpinLock::ScopedLockType lock (imageLock);
                image[(size_t) p.number] = p.value;
            }
            sendChangeMessage();
        }
        return;
    }
    if (p.cmd != pr::presetData)
        return;
    if (! p.checksumOk)
        status ("Preset " + juce::String (pr::presetLabel (p.number)) + ": checksum error, ignored");

    switch (purpose)
    {
        case pPreset:
            if (! p.checksumOk)
                break;
            {
                const juce::SpinLock::ScopedLockType lock (imageLock);
                image = lastRead = p.preset;
            }
            presetNumber = p.number;
            soundKnown = true;
            unitLib[(size_t) juce::jlimit (0, pr::numPresets - 1, p.number)] = { true, p.preset };
            applyImage();
            status ("GET: " + juce::String (pr::presetLabel (p.number)) + " \"" + getPresetName() + "\"");
            break;
        case pBackup:
        case pRom:
            collected.push_back (raw);
            if (p.checksumOk && p.number >= 0 && p.number < pr::numPresets)
                unitLib[(size_t) p.number] = { true, p.preset };
            if (collected.size() % 32 == 0)
            {
                status ((purpose == pBackup ? "BACKUP: " : "ROM: ") + juce::String ((int) collected.size()) + " presets...");
                ++libraryRevision;
                sendChangeMessage();
            }
            break;
        case pStoreBefore:
            collected.push_back (raw);
            break;
        case pStoreVerify:
        {
            const bool same = p.checksumOk && p.preset == storedImage;
            if (same)
            {
                unitLib[(size_t) p.number] = { true, p.preset };
                ++libraryRevision;
                {
                    const juce::SpinLock::ScopedLockType lock (imageLock);
                    lastRead = p.preset;
                }
                presetNumber = p.number;
            }
            status (same ? "STORE: \"" + juce::String (pr::trimmed (pr::presetName (p.preset))) + "\" written in " + juce::String (pr::presetLabel (p.number)) + " and checked"
                         : "STORE: " + juce::String (pr::presetLabel (p.number)) + " read back DIFFERENT from what was sent (the copy is in Before store)");
            storeSlot = -1;
            sendChangeMessage();
            break;
        }
        case pNone: case pCurrent: case pVersion:
        default:
            break;
    }
}

void PrProcessor::finished (Purpose purpose, bool ok)
{
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S");
    auto writeCollected = [this] (const juce::File& f)
    {
        f.getParentDirectory().createDirectory();
        juce::MemoryBlock all;
        for (const auto& m : collected)
            all.append (m.getData(), m.getSize());
        return f.replaceWithData (all.getData(), all.getSize());
    };

    switch (purpose)
    {
        case pVersion:
            if (! ok)
                status ("No answer from the Proteus (port? device ID " + juce::String (deviceId.load()) + "?)");
            break;
        case pCurrent:
        case pPreset:
            if (ok)
                getRetries = 0;
            else if (getRetries < 1 && isOutputOpen())
            {
                // One more try: a request can be lost while the ports are just opening.
                ++getRetries;
                const int dev = deviceId.load();
                if (purpose == pCurrent || readingPreset < 0)
                    queueRequest (pr::requestParam (dev, pr::gCurrentPreset), pCurrent, pr::paramValue, pr::gCurrentPreset, 1, paramTimeoutMs);
                else
                    queueRequest (pr::requestPreset (dev, readingPreset), pPreset, pr::presetData, readingPreset, 1, presetTimeoutMs);
                status ("GET: no answer, trying again...");
            }
            else
            {
                getRetries = 0;
                status ("GET: no answer from the Proteus (port? device ID " + juce::String (deviceId.load()) + "?)");
            }
            break;
        case pBackup:
        {
            const int n = (int) collected.size();
            if (n > 0)
            {
                const auto f = getDataFolder().getChildFile ("Backups").getChildFile ("Backup " + stamp + (n < pr::numRam ? " INCOMPLETE" : "") + ".syx");
                writeCollected (f);
                unitLibSource = f.getFileNameWithoutExtension();
            }
            status (n == pr::numRam ? "BACKUP: 256 presets saved in Documents/Proteus Editor/Backups"
                                    : "BACKUP: only " + juce::String (n) + " of 256 presets arrived");
            collected.clear();
            ++libraryRevision;
            sendChangeMessage();
            break;
        }
        case pRom:
        {
            const int n = (int) collected.size();
            if (n > 0)
                writeCollected (getDataFolder().getChildFile ("Backups").getChildFile ("ROM 256-383.syx"));
            status ("ROM: " + juce::String (n) + " factory presets read");
            collected.clear();
            ++libraryRevision;
            sendChangeMessage();
            break;
        }
        case pStoreBefore:
        {
            if (! ok || collected.empty() || storeSlot < 0)
            {
                status ("STORE cancelled: could not read " + juce::String (pr::presetLabel (juce::jmax (0, storeSlot))) + " first, nothing written");
                storeSlot = -1;
                collected.clear();
                break;
            }
            pr::Preset before {};
            if (auto prs = pr::parse (static_cast<const uint8_t*> (collected[0].getData()), collected[0].getSize()))
                before = prs->preset;
            const auto f = getDataFolder().getChildFile ("Before store").getChildFile (stamp + " " + juce::String (pr::presetLabel (storeSlot)) + " "
                                                                                       + juce::File::createLegalFileName (pr::trimmed (pr::presetName (before))) + ".syx");
            if (! writeCollected (f))
            {
                status ("STORE cancelled: could not save the copy of " + juce::String (pr::presetLabel (storeSlot)) + ", nothing written");
                storeSlot = -1;
                collected.clear();
                break;
            }
            collected.clear();
            Out o;
            o.kind = Kind::block;
            o.msg = pr::presetMessage (deviceId.load(), storeSlot, storedImage);
            push (std::move (o));
            queueRequest (pr::requestPreset (deviceId.load(), storeSlot), pStoreVerify, pr::presetData, storeSlot, 1, presetTimeoutMs);
            status ("STORE: writing \"" + juce::String (pr::trimmed (pr::presetName (storedImage))) + "\" in " + juce::String (pr::presetLabel (storeSlot)) + "...");
            break;
        }
        case pStoreVerify:
            if (! ok)
            {
                status ("STORE: no answer when reading " + juce::String (pr::presetLabel (juce::jmax (0, storeSlot))) + " back: check it on the unit");
                storeSlot = -1;
            }
            break;
        case pNone:
        default:
            break;
    }
}

//==============================================================================
// Status, monitor, state

void PrProcessor::status (const juce::String& s)
{
    const juce::ScopedLock sl (inLock);
    statusQueue.add (s);
}

juce::String PrProcessor::takeStatus()
{
    const juce::ScopedLock sl (inLock);
    if (statusQueue.isEmpty())
        return {};
    const auto s = statusQueue[0];
    statusQueue.remove (0);
    return s;
}

void PrProcessor::monitor (bool out, const uint8_t* p, int n)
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

juce::StringArray PrProcessor::getMonitor() const
{
    const juce::ScopedLock sl (monitorLock);
    return monitorLines;
}

void PrProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto& s = apvts.state;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        s.setProperty (StateIDs::image, presetToString (image), nullptr);
        s.setProperty (StateIDs::lastRead, presetToString (lastRead), nullptr);
    }
    s.setProperty (StateIDs::known, soundKnown.load(), nullptr);
    s.setProperty (StateIDs::number, presetNumber.load(), nullptr);
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void PrProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    const auto& s = apvts.state;
    bool had;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        had = presetFromString (s.getProperty (StateIDs::image).toString(), image);
        if (! presetFromString (s.getProperty (StateIDs::lastRead).toString(), lastRead))
            lastRead = image;
    }
    presetNumber = (int) s.getProperty (StateIDs::number, -1);
    applyImage();   // restoring the parameters must not send anything
    if (had && (bool) s.getProperty (StateIDs::known, false) && totalRecall)
    {
        recallPending = true;
        status ("Project sound \"" + getPresetName() + "\": total recall sends it to the Proteus");
    }
    else if (had)
        status ("Project sound \"" + getPresetName() + "\" restored: SEND plays it on the Proteus");
}

juce::AudioProcessorEditor* PrProcessor::createEditor() { return new PrEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PrProcessor(); }
