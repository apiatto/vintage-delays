#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int senderIntervalMs = 2;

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
            if (d.name.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789").contains ("fb01"))
                return d.identifier;
    return {};
}

juce::String paramId (int index)
{
    const auto ref = fb::paramRef (index);
    if (ref.op < 0)
        return ref.field->key;
    return "op" + juce::String (ref.op + 1) + "_" + ref.field->key;
}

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

juce::MidiMessage toMidi (const fb::sysex::Bytes& b) { return juce::MidiMessage (b.data(), (int) b.size()); }

// Every FB-01 voice in a .syx file: single voices (instrument voice dumps) and whole banks.
void extractVoices (const juce::MemoryBlock& data, std::vector<fb::Voice>& singles, std::vector<std::vector<fb::Voice>>& banks)
{
    const auto* d = static_cast<const uint8_t*> (data.getData());
    const size_t size = data.getSize();
    for (size_t i = 0; i < size; ++i)
    {
        if (d[i] != 0xf0)
            continue;
        size_t end = i + 1;
        while (end < size && d[end] != 0xf7) ++end;
        if (end >= size)
            break;
        const auto p = fb::sysex::parse (d + i, end - i + 1);
        if (p.checksumOk && p.kind == fb::sysex::Kind::instrumentVoice && ! p.packets.empty())
        {
            fb::Voice v {};
            if (fb::sysex::voiceFromPacket (p.packets[0], v))
                singles.push_back (v);
        }
        else if (p.checksumOk && p.kind == fb::sysex::Kind::voiceBank)
        {
            auto voices = fb::sysex::voicesFromBank (p);
            if (! voices.empty())
                banks.push_back (std::move (voices));
        }
        i = end;
    }
}

juce::String voiceName (const fb::Voice& v)
{
    char name[fb::nameLength + 1];
    fb::getName (v, name);
    return juce::String (name).trim();
}

juce::String bankLabel (int bank, int slot) { return "bank " + juce::String (bank + 1) + ", voice " + juce::String (slot + 1); }
} // namespace

Fb01Processor::Fb01Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Fb01State", createLayout())
{
    for (int i = 0; i < fb::numParams; ++i)
    {
        values[(size_t) i] = apvts.getRawParameterValue (paramId (i));
        params[(size_t) i] = apvts.getParameter (paramId (i));
    }

    juce::PropertiesFile::Options options;
    options.applicationName = "FB-01 Editor";
    options.folderName = "Slopebox Audio";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);

    auto& s = apvts.state;
    auto* settings = appProperties.getUserSettings();
    for (auto* key : { StateIDs::outPort, StateIDs::outPortName, StateIDs::inPort, StateIDs::inPortName })
        s.setProperty (key, settings->getValue (key), nullptr);
    s.setProperty (StateIDs::sysChannel, settings->getIntValue (StateIDs::sysChannel, 1), nullptr);
    s.setProperty (StateIDs::instrument, 0, nullptr);
    s.setProperty (StateIDs::recallOnLoad, true, nullptr);
    sysChannelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::sysChannel));

    // Start from a plain sine on OP1 rather than four operators at full level.
    const auto init = fb::initVoice();
    for (int i = 0; i < fb::numParams; ++i)
    {
        const auto ref = fb::paramRef (i);
        params[(size_t) i]->setValueNotifyingHost (params[(size_t) i]->convertTo0to1 ((float) fb::getField (init, *ref.field, ref.op)));
    }
    lastSent = voiceFromParams();
    storeImages();
    loadBanksFromLatestBackup();
    openPortsFromState();

    juce::Timer::startTimerHz (30);
    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

Fb01Processor::~Fb01Processor()
{
    juce::HighResolutionTimer::stopTimer();
    juce::Timer::stopTimer();
    if (midiIn != nullptr)
        midiIn->stop();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiIn.reset();
    midiOut.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout Fb01Processor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < fb::numParams; ++i)
    {
        const auto ref = fb::paramRef (i);
        const auto& f = *ref.field;
        const String name = (ref.op < 0 ? String() : "OP" + String (ref.op + 1) + " ") + f.name;
        if (f.choices != nullptr)
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { paramId (i), 1 }, name,
                                                                StringArray::fromTokens (f.choices, "|", ""), f.defaultValue));
        else
            layout.add (std::make_unique<AudioParameterInt> (ParameterID { paramId (i), 1 }, name, f.minValue, f.maxValue, f.defaultValue));
    }
    return layout;
}

bool Fb01Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

//==============================================================================
// MIDI ports

void Fb01Processor::setOutputPort (const juce::String& identifier)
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
    apvts.state.setProperty (StateIDs::outPort, identifier, nullptr);
    apvts.state.setProperty (StateIDs::outPortName, name, nullptr);
    rememberPortsAsDefault();
}

void Fb01Processor::setInputPort (const juce::String& identifier)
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
    apvts.state.setProperty (StateIDs::inPort, identifier, nullptr);
    apvts.state.setProperty (StateIDs::inPortName, name, nullptr);
    rememberPortsAsDefault();
}

bool Fb01Processor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }
bool Fb01Processor::isInputOpen() const { return midiIn != nullptr; }

// Plug-in validators (auval, pluginval) load the plug-in and move every parameter. With the hardware
// ports open that would send SysEx to the unit, so under a validator no port is ever opened.
bool Fb01Processor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval");
}

void Fb01Processor::openPortsFromState()
{
    if (isHostedByValidator())
        return;
    const auto& s = apvts.state;
    const auto out = findDevice (juce::MidiOutput::getAvailableDevices(),
                                 s.getProperty (StateIDs::outPort).toString(), s.getProperty (StateIDs::outPortName).toString());
    const auto in = findDevice (juce::MidiInput::getAvailableDevices(),
                                s.getProperty (StateIDs::inPort).toString(), s.getProperty (StateIDs::inPortName).toString());
    const auto outName = s.getProperty (StateIDs::outPortName);
    const auto inName = s.getProperty (StateIDs::inPortName);
    setOutputPort (out);
    setInputPort (in);
    if (out.isEmpty()) apvts.state.setProperty (StateIDs::outPortName, outName, nullptr);
    if (in.isEmpty())  apvts.state.setProperty (StateIDs::inPortName, inName, nullptr);
}

void Fb01Processor::rememberPortsAsDefault()
{
    if (isHostedByValidator())
        return;
    auto* settings = appProperties.getUserSettings();
    for (auto* key : { StateIDs::outPort, StateIDs::outPortName, StateIDs::inPort, StateIDs::inPortName, StateIDs::sysChannel })
        settings->setValue (key, apvts.state.getProperty (key));
    settings->saveIfNeeded();
}

void Fb01Processor::setSysChannel (int ch)
{
    ch = juce::jlimit (1, 16, ch);
    apvts.state.setProperty (StateIDs::sysChannel, ch, nullptr);
    sysChannelCached = ch;
    rememberPortsAsDefault();
}

void Fb01Processor::setInstrument (int i)
{
    i = juce::jlimit (0, 7, i);
    apvts.state.setProperty (StateIDs::instrument, i, nullptr);
    instrumentCached = i;
}

void Fb01Processor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

void Fb01Processor::send (const juce::MidiMessage& m)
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

void Fb01Processor::queue (const fb::sysex::Bytes& b, bool coalesce)
{
    const juce::ScopedLock sl (queueLock);
    if (! coalesce)
    {
        outQueue.push_back (b);
        return;
    }
    // A newer value of the same instrument or system parameter, or the same request, replaces a queued one:
    // dragging a value must not pile up messages.
    const bool parameter = b.size() == 8 && (b[4] == 0x10 || (b[4] & 0xf8) == 0x18);   // F0 43 75 0s 10|18+i pp dd F7
    for (auto& q : outQueue)
        if (q.size() == b.size() && std::equal (b.begin(), b.begin() + (parameter ? 6 : (long) b.size()), q.begin()))
        {
            q = b;
            return;
        }
    outQueue.push_back (b);
}

//==============================================================================
// Voice image

fb::Voice Fb01Processor::voiceFromParams() const
{
    fb::Voice v;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        v = baseVoice;
    }
    for (int i = 0; i < fb::numParams; ++i)
    {
        const auto ref = fb::paramRef (i);
        fb::setField (v, *ref.field, ref.op, juce::roundToInt (values[(size_t) i]->load()));
    }
    return v;
}

fb::Voice Fb01Processor::currentVoice() const { return voiceFromParams(); }

juce::String Fb01Processor::getVoiceName() const
{
    char name[fb::nameLength + 1];
    const juce::SpinLock::ScopedLockType lock (imageLock);
    fb::getName (baseVoice, name);
    return juce::String (name);
}

void Fb01Processor::setVoiceName (const juce::String& name)
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        fb::setName (baseVoice, name.paddedRight (' ', fb::nameLength).substring (0, fb::nameLength).toRawUTF8());
    }
    storeImages();
}

void Fb01Processor::applyVoice (const fb::Voice& v, bool sendToUnit)
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        baseVoice = v;
        if (! sendToUnit)
            lastSent = v;   // the unit has it already: setting the parameters must not echo it back
    }
    if (! sendToUnit)
        resyncRequested = true;
    for (int i = 0; i < fb::numParams; ++i)
        if (auto* p = params[(size_t) i])
        {
            const auto ref = fb::paramRef (i);
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) fb::getField (v, *ref.field, ref.op)));
            p->endChangeGesture();
        }
    storeImages();
    if (sendToUnit)
        requestSendAll();
}

void Fb01Processor::storeImages()
{
    fb::Voice v;
    fb::Config c;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        v = baseVoice;
        c = config;
    }
    apvts.state.setProperty (StateIDs::voiceImage, toHex (v), nullptr);
    apvts.state.setProperty (StateIDs::configImage, toHex (c), nullptr);
    apvts.state.setProperty (StateIDs::configKnown, configKnown.load(), nullptr);
}

//==============================================================================
// Configuration

fb::Config Fb01Processor::getConfig() const
{
    const juce::SpinLock::ScopedLockType lock (imageLock);
    return config;
}

void Fb01Processor::setInstrumentParameter (int instrument, int parameter, int value)
{
    if (! juce::isPositiveAndBelow (instrument, fb::numInstruments) || ! juce::isPositiveAndBelow (parameter, fb::instrumentBytes))
        return;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        config[(size_t) (fb::inst::blockBase (instrument) + parameter)] = (uint8_t) (value & 0x7f);
    }
    storeImages();
    queue (fb::sysex::instrumentParameter (getSysChannel() - 1, instrument, parameter, value));
}

void Fb01Processor::selectVoice (int instrument, int bank, int voice)
{
    setInstrumentParameter (instrument, fb::inst::bank, juce::jlimit (0, 6, bank));
    setInstrumentParameter (instrument, fb::inst::voice, juce::jlimit (0, 47, voice));
    queue (fb::sysex::requestInstrumentVoice (getSysChannel() - 1, instrument));
}

void Fb01Processor::selectConfiguration (int number)
{
    queue (fb::sysex::systemParameter (getSysChannel() - 1, fb::sysex::sysConfigNumber, juce::jlimit (0, 19, number)));
    requestGet();
}

void Fb01Processor::setMemoryProtect (bool on)
{
    queue (fb::sysex::systemParameter (getSysChannel() - 1, fb::sysex::sysMemoryProtect, on ? 1 : 0));
}

void Fb01Processor::requestGet()
{
    const int s = getSysChannel() - 1;
    queue (fb::sysex::requestCurrentConfig (s));
    queue (fb::sysex::requestInstrumentVoice (s, getInstrument()));
}

void Fb01Processor::requestSendAll() { sendAllRequested = true; }
void Fb01Processor::requestIdentify() { queue (fb::sysex::requestIdentification (getSysChannel() - 1)); }

void Fb01Processor::requestBackup()
{
    const int s = getSysChannel() - 1;
    backup = {};
    backup.active = true;
    queue (fb::sysex::requestVoiceBank (s, 0));
    queue (fb::sysex::requestVoiceBank (s, 1));
    queue (fb::sysex::requestAllConfigs (s));
}

juce::File Fb01Processor::getBackupFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("FB-01 Editor");
}

std::vector<fb::Voice> Fb01Processor::getBank (int bank) const
{
    const juce::ScopedLock sl (inLock);
    return juce::isPositiveAndBelow (bank, 2) ? ramBanks[(size_t) bank] : std::vector<fb::Voice>();
}

juce::String Fb01Processor::getBankSource (int bank) const
{
    const juce::ScopedLock sl (inLock);
    return juce::isPositiveAndBelow (bank, 2) ? ramBankSource[(size_t) bank] : juce::String();
}

void Fb01Processor::loadBanksFromLatestBackup()
{
    auto folders = getBackupFolder().findChildFiles (juce::File::findDirectories, false, "Backup *");
    std::sort (folders.begin(), folders.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName() > b.getFileName(); });
    for (const auto& folder : folders)
    {
        std::array<std::vector<fb::Voice>, 2> banks;
        for (int b = 0; b < 2; ++b)
        {
            juce::MemoryBlock data;
            std::vector<fb::Voice> singles;
            std::vector<std::vector<fb::Voice>> found;
            if (folder.getChildFile ("FB-01 bank " + juce::String (b + 1) + ".syx").loadFileAsData (data))
                extractVoices (data, singles, found);
            if (! found.empty())
                banks[(size_t) b] = found.front();
        }
        if (banks[0].size() == 48 && banks[1].size() == 48)
        {
            const juce::ScopedLock sl (inLock);
            for (size_t b = 0; b < 2; ++b)
                if (ramBanks[b].empty())
                {
                    ramBanks[b] = banks[b];
                    ramBankSource[b] = folder.getFileName().toLowerCase();
                }
            return;
        }
    }
}

bool Fb01Processor::requestStore (int bank, int slot, juce::String& message)
{
    if (! juce::isPositiveAndBelow (bank, 2) || ! juce::isPositiveAndBelow (slot, 48))
        return false;
    if (store.stage != Store::idle)
    {
        message = "A store is already running";
        return false;
    }
    if (! isOutputOpen() || (midiIn == nullptr && testSink == nullptr))
    {
        message = "STORE needs both MIDI ports: the bank is read from the unit before it is written";
        return false;
    }
    store.stage = Store::reading;
    store.bank = bank;
    store.slot = slot;
    store.voice = voiceFromParams();
    store.startedMs = juce::Time::getMillisecondCounterHiRes();
    queue (fb::sysex::requestVoiceBank (getSysChannel() - 1, bank));
    message = "Store: reading bank " + juce::String (bank + 1) + " from the unit...";
    return true;
}

// The bank has arrived: keep a copy, replace the one slot, write it back between protect OFF and ON,
// then read it again to check that the unit took it.
void Fb01Processor::continueStore (const fb::sysex::Parsed& p, const juce::MemoryBlock& raw)
{
    auto status = [this] (const juce::String& s) { const juce::ScopedLock sl (inLock); statusQueue.add (s); };
    auto voices = fb::sysex::voicesFromBank (p);
    if (p.packets.size() != 49 || p.packets[0].size() != 64 || voices.size() != 48)
    {
        status ("Store cancelled: bank " + juce::String (store.bank + 1) + " did not arrive complete. Nothing was written.");
        store.stage = Store::idle;
        return;
    }

    const auto folder = getBackupFolder().getChildFile ("Before store");
    folder.createDirectory();
    const auto copy = folder.getChildFile ("FB-01 bank " + juce::String (store.bank + 1) + " "
                                           + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".syx");
    if (! copy.replaceWithData (raw.getData(), raw.getSize()))
    {
        status ("Store cancelled: could not save a copy of the bank in Documents/FB-01 Editor. Nothing was written.");
        store.stage = Store::idle;
        return;
    }

    voices[(size_t) store.slot] = store.voice;
    const int s = getSysChannel() - 1;
    queue (fb::sysex::systemParameter (s, fb::sysex::sysMemoryProtect, 0), false);
    queue (fb::sysex::voiceBankDump (s, store.bank, p.packets[0], voices), false);
    queue (fb::sysex::systemParameter (s, fb::sysex::sysMemoryProtect, 1), false);
    queue (fb::sysex::requestVoiceBank (s, store.bank), false);
    store.stage = Store::writing;
    store.startedMs = juce::Time::getMillisecondCounterHiRes();
    status ("Store: writing \"" + voiceName (store.voice) + "\" to " + bankLabel (store.bank, store.slot) + "...");
}

juce::File Fb01Processor::getLibraryFolder() const { return getBackupFolder().getChildFile ("Voices"); }

std::vector<Fb01Processor::LibraryGroup> Fb01Processor::scanLibrary() const
{
    std::vector<LibraryGroup> groups;
    {
        const juce::ScopedLock sl (inLock);
        for (size_t b = 0; b < 2; ++b)
            if (! ramBanks[b].empty())
                groups.push_back ({ "RAM bank " + juce::String ((int) b + 1) + "  (" + ramBankSource[b] + ")", ramBanks[b] });
        if (! fileBank.empty())
            groups.push_back ({ "File: " + fileBankName, fileBank });
    }

    LibraryGroup mine { "My voices", {} };
    std::vector<LibraryGroup> bankFiles;
    auto files = getLibraryFolder().findChildFiles (juce::File::findFiles, true, "*.syx");
    files.sort();
    for (const auto& f : files)
    {
        juce::MemoryBlock data;
        if (f.getSize() > 1000000 || ! f.loadFileAsData (data))
            continue;
        std::vector<std::vector<fb::Voice>> banks;
        extractVoices (data, mine.voices, banks);
        for (size_t k = 0; k < banks.size(); ++k)
            bankFiles.push_back ({ f.getFileNameWithoutExtension() + (banks.size() > 1 ? " " + juce::String ((int) k + 1) : juce::String()),
                                   std::move (banks[k]) });
    }
    std::stable_sort (mine.voices.begin(), mine.voices.end(),
                      [] (const fb::Voice& a, const fb::Voice& b) { return voiceName (a).compareIgnoreCase (voiceName (b)) < 0; });
    if (! mine.voices.empty())
        groups.push_back (std::move (mine));
    for (auto& g : bankFiles)
        groups.push_back (std::move (g));
    return groups;
}

void Fb01Processor::loadPreset (const fb::Voice& v)
{
    applyVoice (v, isOutputOpen());
}

bool Fb01Processor::saveToLibrary (const juce::String& name, juce::File& written)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty())
        return false;
    setVoiceName (clean);   // the voice keeps the first 7 characters, the file the whole name
    const auto folder = getLibraryFolder();
    folder.createDirectory();
    written = folder.getNonexistentChildFile (clean, ".syx", false);
    const auto data = exportVoiceSysex();
    return written.replaceWithData (data.getData(), data.getSize());
}

juce::String Fb01Processor::takeStatus()
{
    const juce::ScopedLock sl (inLock);
    if (statusQueue.isEmpty())
        return {};
    const auto s = statusQueue[statusQueue.size() - 1];
    statusQueue.clear();
    return s;
}

//==============================================================================

void Fb01Processor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    // No audio: the FB-01 is patched in through the audio interface. Notes on the host track play the
    // edited instrument, on its MIDI channel.
    audio.clear();
    const int instrument = instrumentCached.load();
    int ch;
    {
        const juce::SpinLock::ScopedTryLockType lock (imageLock);
        ch = lock.isLocked() ? config[(size_t) (fb::inst::blockBase (instrument) + fb::inst::channel)] + 1 : 1;
    }
    for (const auto meta : midi)
    {
        auto m = meta.getMessage();
        if (m.isSysEx())
            continue;
        if (m.getChannel() > 0)
            m.setChannel (ch);
        send (m);
    }
    midi.clear();
}

void Fb01Processor::senderTick (double nowMs)
{
    if (resyncRequested.exchange (false))
    {
        const auto v = voiceFromParams();
        const juce::SpinLock::ScopedLockType lock (imageLock);
        lastSent = v;
    }
    if (! isOutputOpen() || nowMs < nextSendMs)
        return;

    const int s = sysChannelCached.load() - 1;
    const int instrument = instrumentCached.load();

    if (sendAllRequested.exchange (false))
    {
        const auto v = voiceFromParams();
        {
            const juce::SpinLock::ScopedLockType lock (imageLock);
            lastSent = v;
        }
        soundKnown = true;
        queue (fb::sysex::instrumentVoiceDump (s, instrument, v));
    }

    fb::sysex::Bytes next;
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
        // 3125 bytes/s on the cable, then a pause for the unit to digest it.
        nextSendMs = nowMs + (double) next.size() * 0.32 + minGapMs + (next.size() > 1000 ? minGapMs * 10.0 : 0.0);
        return;
    }

    if (incomingPending.load() > 0)
        return;   // a dump from the unit is on its way to the parameters: do not echo it

    // One changed byte of the voice per tick, as a single-parameter message.
    const auto v = voiceFromParams();
    fb::Voice sent;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        sent = lastSent;
    }
    for (int b = 0; b < fb::voiceBytes; ++b)
        if (v[(size_t) b] != sent[(size_t) b])
        {
            send (toMidi (fb::sysex::voiceParameter (s, instrument, b, v[(size_t) b])));
            {
                const juce::SpinLock::ScopedLockType lock (imageLock);
                lastSent[(size_t) b] = v[(size_t) b];
            }
            nextSendMs = nowMs + paramGapMs;
            return;
        }
}

void Fb01Processor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (! m.isSysEx())
        return;
    const auto* raw = m.getRawData();
    auto parsed = fb::sysex::parse (raw, (size_t) m.getRawDataSize());
    if (parsed.kind == fb::sysex::Kind::none || parsed.kind == fb::sysex::Kind::other)
        return;
    if (parsed.sysCh != sysChannelCached.load() - 1)
        return;
    midiInActivity = true;
    unitAnswered = true;
    const juce::ScopedLock sl (inLock);
    incoming.push_back (std::move (parsed));
    incomingRaw.emplace_back (raw, (size_t) m.getRawDataSize());
    ++incomingPending;
}

void Fb01Processor::timerCallback()
{
    std::vector<fb::sysex::Parsed> batch;
    std::vector<juce::MemoryBlock> rawBatch;
    {
        const juce::ScopedLock sl (inLock);
        batch.swap (incoming);
        rawBatch.swap (incomingRaw);
    }

    auto status = [this] (const juce::String& s)
    {
        const juce::ScopedLock sl (inLock);
        statusQueue.add (s);
    };

    if (store.stage != Store::idle && juce::Time::getMillisecondCounterHiRes() - store.startedMs > 15000.0)
    {
        status (store.stage == Store::reading
                    ? "Store cancelled: bank " + juce::String (store.bank + 1) + " did not arrive (check MIDI IN). Nothing was written."
                    : "Store sent, but the bank did not come back for the check: press BACKUP RAM to verify");
        store.stage = Store::idle;
    }

    using K = fb::sysex::Kind;
    for (size_t n = 0; n < batch.size(); ++n)
    {
        const auto& p = batch[n];
        if (! p.checksumOk)
            status ("Checksum error in a dump from the unit: ignored");
        else switch (p.kind)
        {
            case K::instrumentVoice:
            {
                fb::Voice v {};
                if (p.instrument == getInstrument() && ! p.packets.empty() && fb::sysex::voiceFromPacket (p.packets[0], v))
                {
                    applyVoice (v, false);
                    soundKnown = true;
                    ++voicesReceived;
                    status ("Voice \"" + getVoiceName().trim() + "\" read from instrument #" + juce::String (p.instrument + 1));
                }
                break;
            }
            case K::currentConfig:
            {
                fb::Config c {};
                if (! p.packets.empty() && fb::sysex::configFromPacket (p.packets[0], c))
                {
                    {
                        const juce::SpinLock::ScopedLockType lock (imageLock);
                        config = c;
                    }
                    configKnown = true;
                    storeImages();
                }
                break;
            }
            case K::voiceBank:
                if (p.number < 2)
                {
                    auto voices = fb::sysex::voicesFromBank (p);
                    status ("Bank " + juce::String (p.number + 1) + " read: " + juce::String ((int) voices.size()) + " voices");
                    {
                        const juce::ScopedLock sl (inLock);
                        ramBanks[(size_t) p.number] = voices;
                        ramBankSource[(size_t) p.number] = "read from the unit";
                    }
                    if (store.stage == Store::reading && p.number == store.bank)
                        continueStore (p, rawBatch[n]);
                    else if (store.stage == Store::writing && p.number == store.bank)
                    {
                        const bool ok = voices.size() == 48 && voices[(size_t) store.slot] == store.voice;
                        status (ok ? "Stored \"" + voiceName (store.voice) + "\" in " + bankLabel (store.bank, store.slot) + " (checked)"
                                   : "The store did not take: " + bankLabel (store.bank, store.slot) + " still holds \""
                                         + (voices.size() == 48 ? voiceName (voices[(size_t) store.slot]) : juce::String()) + "\"");
                        store.stage = Store::idle;
                    }
                }
                if (backup.active)
                    (p.number == 0 ? backup.bank1 : backup.bank2) = rawBatch[n];
                break;
            case K::allConfigs:
                if (backup.active)
                    backup.configs = rawBatch[n];
                status ("Configurations read");
                break;
            case K::identification: status ("FB-01 answered on system channel " + juce::String (p.sysCh + 1)); break;
            case K::ack:    ++acks;    if (store.stage != Store::writing) status ("Unit: ACK (received)"); break;
            case K::nak:
                ++naks;
                status (store.stage == Store::writing ? "The unit rejected the bank (NAK: transmission error). Its memory is unchanged."
                                                      : "Unit: NAK (checksum or transmission error)");
                break;
            case K::cancel:
                ++cancels;
                status (store.stage == Store::writing ? "The unit refused the store (CANCEL). Its memory is unchanged."
                                                      : "Unit: CANCEL (memory protect on, or out of range)");
                break;
            case K::configMemory: case K::none: case K::other:
            default: break;
        }
        --incomingPending;
    }
    writeBackupIfComplete();
}

void Fb01Processor::writeBackupIfComplete()
{
    if (! backup.active || backup.bank1.isEmpty() || backup.bank2.isEmpty() || backup.configs.isEmpty())
        return;
    const auto folder = getBackupFolder().getChildFile ("Backup " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
    folder.createDirectory();
    folder.getChildFile ("FB-01 bank 1.syx").replaceWithData (backup.bank1.getData(), backup.bank1.getSize());
    folder.getChildFile ("FB-01 bank 2.syx").replaceWithData (backup.bank2.getData(), backup.bank2.getSize());
    folder.getChildFile ("FB-01 configurations.syx").replaceWithData (backup.configs.getData(), backup.configs.getSize());
    backup = {};
    const juce::ScopedLock sl (inLock);
    statusQueue.add ("Backup saved in Documents/FB-01 Editor/" + folder.getFileName());
}

//==============================================================================
// Files

bool Fb01Processor::importSysex (const juce::MemoryBlock& data, juce::String& message, const juce::String& fileName)
{
    std::vector<fb::Voice> singles;
    std::vector<std::vector<fb::Voice>> banks;
    extractVoices (data, singles, banks);
    if (! singles.empty())
    {
        applyVoice (singles.front(), isOutputOpen());
        message = "Voice \"" + getVoiceName().trim() + "\" loaded";
        return true;
    }
    if (! banks.empty())
    {
        const juce::ScopedLock sl (inLock);
        fileBank = banks.front();
        fileBankName = fileName;
        message = "Bank file loaded: " + juce::String ((int) fileBank.size()) + " voices under PRESETS";
        return true;
    }
    message = "No FB-01 voice or bank found in the file";
    return false;
}

juce::MemoryBlock Fb01Processor::exportVoiceSysex() const
{
    const auto m = fb::sysex::instrumentVoiceDump (getSysChannel() - 1, getInstrument(), voiceFromParams());
    return juce::MemoryBlock (m.data(), m.size());
}

//==============================================================================

void Fb01Processor::getStateInformation (juce::MemoryBlock& destData)
{
    storeImages();
    auto state = apvts.copyState();
    state.setProperty (StateIDs::soundKnown, soundKnown.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void Fb01Processor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    const auto& s = apvts.state;
    sysChannelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::sysChannel, 1));
    instrumentCached = juce::jlimit (0, 7, (int) s.getProperty (StateIDs::instrument, 0));
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        fromHex (s.getProperty (StateIDs::voiceImage).toString(), baseVoice);
        fromHex (s.getProperty (StateIDs::configImage).toString(), config);
    }
    configKnown = (bool) s.getProperty (StateIDs::configKnown, false);
    const bool known = (bool) s.getProperty (StateIDs::soundKnown, false);
    soundKnown = known;

    openPortsFromState();
    // Only a real voice is recalled. A state with the default values (Logic hands one to a new instance)
    // must not change the unit: the editor waits for GET FROM UNIT or SEND TO UNIT instead.
    if (known && (bool) s.getProperty (StateIDs::recallOnLoad, true))
        requestSendAll();
    else
        resyncRequested = true;
}

juce::AudioProcessorEditor* Fb01Processor::createEditor()
{
    return new Fb01Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Fb01Processor();
}
