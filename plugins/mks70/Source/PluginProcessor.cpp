#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int senderIntervalMs = 2;
constexpr double backupQuietMs = 2500.0;   // the bulk dump is over when nothing has come for this long

juce::String findDevice (const juce::Array<juce::MidiDeviceInfo>& devices, const juce::String& id, const juce::String& name)
{
    for (const auto& d : devices)
        if (id.isNotEmpty() && d.identifier == id)
            return d.identifier;
    for (const auto& d : devices)
        if (name.isNotEmpty() && d.name == name)
            return d.identifier;
    // Nothing chosen yet: a port named after the unit ("MKS-70" in Audio MIDI Setup).
    if (id.isEmpty() && name.isEmpty())
        for (const auto& d : devices)
            if (d.name.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789").contains ("mks70"))
                return d.identifier;
    return {};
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

juce::MidiMessage toMidi (const mks::sysex::Bytes& b) { return juce::MidiMessage (b.data(), (int) b.size()); }

juce::String nameOf (const uint8_t* d, int length)
{
    char buf[32];
    mks::getName (d, length, buf);
    return juce::String (buf).trimEnd();
}

// Every complete SysEx message in a block of data.
template <typename Fn>
void forEachSysex (const juce::MemoryBlock& data, Fn&& fn)
{
    const auto* d = static_cast<const uint8_t*> (data.getData());
    const size_t size = data.getSize();
    for (size_t i = 0; i < size; ++i)
    {
        if (d[i] != 0xf0)
            continue;
        size_t end = i + 1;
        while (end < size && d[end] != 0xf7 && d[end] != 0xf0) ++end;
        if (end >= size)
            break;
        if (d[end] == 0xf7)
            fn (mks::sysex::parse (d + i, end - i + 1));
        i = end - (d[end] == 0xf0 ? 1 : 0);
    }
}

struct ScopedPause
{
    explicit ScopedPause (std::atomic<int>& c) : count (c) { ++count; }
    ~ScopedPause() { --count; }
    std::atomic<int>& count;
};

juce::String patchLabel (int n)
{
    if (n < 0) return "-";
    const bool cart = n >= 64;
    n &= 63;
    return juce::String (cart ? "C-" : "I-") + juce::String::charToString ((juce::juce_wchar) ('A' + n / 8)) + juce::String (n % 8 + 1);
}
} // namespace

Mks70Processor::Mks70Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Mks70State", createLayout())
{
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < mks::numToneFields; ++i)
        {
            toneValues[(size_t) t][(size_t) i] = apvts.getRawParameterValue (toneParamId (t, i));
            toneParams[(size_t) t][(size_t) i] = apvts.getParameter (toneParamId (t, i));
        }
    for (int i = 0; i < mks::numPatchFields; ++i)
    {
        patchValues[(size_t) i] = apvts.getRawParameterValue (patchParamId (i));
        patchParams[(size_t) i] = apvts.getParameter (patchParamId (i));
    }

    juce::PropertiesFile::Options options;
    options.applicationName = "MKS-70 Editor";
    options.folderName = "Slopebox Audio";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);

    auto& s = apvts.state;
    auto* settings = appProperties.getUserSettings();
    for (auto* key : { StateIDs::outPort, StateIDs::outPortName, StateIDs::inPort, StateIDs::inPortName })
        s.setProperty (key, settings->getValue (key), nullptr);
    // Defaults: the channels of Ale's unit (A 1, B 2, control 6).
    s.setProperty (StateIDs::channelA, settings->getIntValue (StateIDs::channelA, 1), nullptr);
    s.setProperty (StateIDs::channelB, settings->getIntValue (StateIDs::channelB, 2), nullptr);
    s.setProperty (StateIDs::controlCh, settings->getIntValue (StateIDs::controlCh, 6), nullptr);
    s.setProperty (StateIDs::patchNumber, 0, nullptr);
    s.setProperty (StateIDs::target, 0, nullptr);
    s.setProperty (StateIDs::recallOnLoad, true, nullptr);
    channelsCached[0] = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::channelA));
    channelsCached[1] = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::channelB));
    channelsCached[2] = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::controlCh));

    setParamsFromImages();
    lastSentTone = { toneFromParams (0), toneFromParams (1) };
    lastSentPatch = patchFromParams();
    storeImages();
    loadToneLibraryFromLatestBackup();
    openPortsFromState();

    juce::Timer::startTimerHz (30);
    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

Mks70Processor::~Mks70Processor()
{
    juce::HighResolutionTimer::stopTimer();
    juce::Timer::stopTimer();
    if (midiIn != nullptr)
        midiIn->stop();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiIn.reset();
    midiOut.reset();
}

juce::String Mks70Processor::toneParamId (int tone, int field) { return (tone == 0 ? "a_" : "b_") + juce::String (mks::toneFields[field].key); }
juce::String Mks70Processor::patchParamId (int field) { return "p_" + juce::String (mks::patchFields[field].key); }

juce::AudioProcessorValueTreeState::ParameterLayout Mks70Processor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto add = [&layout] (const String& id, const String& name, const mks::Field& f)
    {
        if (f.choices != nullptr)
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name,
                                                                StringArray::fromTokens (f.choices, "|", ""), f.defaultValue));
        else
            layout.add (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, mks::minOf (f), mks::maxOf (f), f.defaultValue));
    };
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < mks::numToneFields; ++i)
            add (toneParamId (t, i), String (t == 0 ? "A " : "B ") + mks::toneFields[i].name, mks::toneFields[i]);
    for (int i = 0; i < mks::numPatchFields; ++i)
        add (patchParamId (i), String ("Patch ") + mks::patchFields[i].name, mks::patchFields[i]);
    return layout;
}

bool Mks70Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

//==============================================================================
// MIDI ports and settings

void Mks70Processor::setOutputPort (const juce::String& identifier)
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
    rememberSettings();
}

void Mks70Processor::setInputPort (const juce::String& identifier)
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
    rememberSettings();
}

bool Mks70Processor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }
bool Mks70Processor::isInputOpen() const { return midiIn != nullptr; }

// Plug-in validators (auval, pluginval) load the plug-in and move every parameter. With the hardware
// ports open that would send SysEx to the unit, so under a validator no port is ever opened.
bool Mks70Processor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval");
}

void Mks70Processor::openPortsFromState()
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

void Mks70Processor::rememberSettings()
{
    if (isHostedByValidator())
        return;
    auto* settings = appProperties.getUserSettings();
    for (auto* key : { StateIDs::outPort, StateIDs::outPortName, StateIDs::inPort, StateIDs::inPortName,
                       StateIDs::channelA, StateIDs::channelB, StateIDs::controlCh })
        settings->setValue (key, apvts.state.getProperty (key));
    settings->saveIfNeeded();
}

int Mks70Processor::getChannel (int which) const { return channelsCached[(size_t) juce::jlimit (0, 2, which)].load(); }

void Mks70Processor::setChannel (int which, int ch)
{
    which = juce::jlimit (0, 2, which);
    ch = juce::jlimit (1, 16, ch);
    static const char* keys[3] = { StateIDs::channelA, StateIDs::channelB, StateIDs::controlCh };
    apvts.state.setProperty (keys[which], ch, nullptr);
    channelsCached[(size_t) which] = ch;
    rememberSettings();
}

void Mks70Processor::setTarget (int t)
{
    t = juce::jlimit (0, 2, t);
    apvts.state.setProperty (StateIDs::target, t, nullptr);
    targetCached = t;
}

void Mks70Processor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

void Mks70Processor::send (const juce::MidiMessage& m)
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

bool Mks70Processor::toneAprQueued (int tone) const
{
    const juce::ScopedLock sl (queueLock);
    for (const auto& m : outQueue)
        if (m.size() > 6 && m[0] == 0xf0 && m[2] == 0x35 && m[5] == 0x20 && m[6] == (uint8_t) (tone + 1))
            return true;
    return false;
}

void Mks70Processor::queue (const mks::sysex::Bytes& b)
{
    const juce::ScopedLock sl (queueLock);
    outQueue.push_back (b);
}

//==============================================================================
// Images

mks::Tone Mks70Processor::toneFromParams (int t) const
{
    mks::Tone tone;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        tone = baseTone[(size_t) t];
    }
    for (int i = 0; i < mks::numToneFields; ++i)
        mks::setField (tone, mks::toneFields[i], juce::roundToInt (toneValues[(size_t) t][(size_t) i]->load()));
    return tone;
}

mks::Patch Mks70Processor::patchFromParams() const
{
    mks::Patch p;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        p = basePatch;
    }
    for (int i = 0; i < mks::numPatchFields; ++i)
        mks::setField (p, mks::patchFields[i], juce::roundToInt (patchValues[(size_t) i]->load()));
    return p;
}

mks::Tone Mks70Processor::getTone (int t) const { return toneFromParams (juce::jlimit (0, 1, t)); }
mks::Patch Mks70Processor::getPatch() const { return patchFromParams(); }

juce::String Mks70Processor::getToneName (int t) const
{
    const juce::SpinLock::ScopedLockType lock (imageLock);
    return nameOf (baseTone[(size_t) juce::jlimit (0, 1, t)].data(), mks::toneNameLength);
}

juce::String Mks70Processor::getPatchName() const
{
    const juce::SpinLock::ScopedLockType lock (imageLock);
    return nameOf (basePatch.data(), mks::patchNameLength);
}

void Mks70Processor::setToneName (int t, const juce::String& name)
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        mks::setName (baseTone[(size_t) juce::jlimit (0, 1, t)].data(), mks::toneNameLength, name.toUpperCase().toRawUTF8());
    }
    storeImages();
}

void Mks70Processor::setPatchName (const juce::String& name)
{
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        mks::setName (basePatch.data(), mks::patchNameLength, name.toUpperCase().toRawUTF8());
    }
    storeImages();
}

void Mks70Processor::setParamsFromImages()
{
    mks::Patch p;
    std::array<mks::Tone, 2> tones;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        p = basePatch;
        tones = baseTone;
    }
    auto set = [] (juce::RangedAudioParameter* param, int v)
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) v));
        param->endChangeGesture();
    };
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < mks::numToneFields; ++i)
            set (toneParams[(size_t) t][(size_t) i], mks::getField (tones[(size_t) t], mks::toneFields[i]));
    for (int i = 0; i < mks::numPatchFields; ++i)
        set (patchParams[(size_t) i], mks::getField (p, mks::patchFields[i]));
}

void Mks70Processor::applyTone (int t, const mks::Tone& tone, bool sendToUnit)
{
    t = juce::jlimit (0, 1, t);
    // The sender waits while the parameters are half old and half new, so it sends no stale IPRs.
    const ScopedPause pause (incomingPending);
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        baseTone[(size_t) t] = tone;
        // Either the unit has it already or the APR queued below carries it: no IPRs for it.
        lastSentTone[(size_t) t] = tone;
    }
    for (int i = 0; i < mks::numToneFields; ++i)
    {
        auto* p = toneParams[(size_t) t][(size_t) i];
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) mks::getField (tone, mks::toneFields[i])));
        p->endChangeGesture();
    }
    if (! sendToUnit)
        resyncRequested = true;
    storeImages();
    if (sendToUnit)
        queue (mks::sysex::toneApr (getChannel (2) - 1, t, tone));
}

void Mks70Processor::applyPatch (const mks::Patch& patch, bool sendToUnit)
{
    const ScopedPause pause (incomingPending);
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        basePatch = patch;
        // A patch APR leaves out 33 and 34 (key mode T-Voice/X-Fade, bend 12): those go as IPRs.
        const auto keep33 = lastSentPatch[0x33], keep34 = lastSentPatch[0x34];
        lastSentPatch = patch;
        if (sendToUnit)
        {
            lastSentPatch[0x33] = keep33;
            lastSentPatch[0x34] = keep34;
        }
    }
    for (int i = 0; i < mks::numPatchFields; ++i)
    {
        auto* p = patchParams[(size_t) i];
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) mks::getField (patch, mks::patchFields[i])));
        p->endChangeGesture();
    }
    if (! sendToUnit)
        resyncRequested = true;
    storeImages();
    if (sendToUnit)
        queue (mks::sysex::patchApr (getChannel (2) - 1, patch));
}

void Mks70Processor::storeImages()
{
    const auto a = toneFromParams (0), b = toneFromParams (1);
    const auto p = patchFromParams();
    apvts.state.setProperty (StateIDs::toneAImage, toHex (a), nullptr);
    apvts.state.setProperty (StateIDs::toneBImage, toHex (b), nullptr);
    apvts.state.setProperty (StateIDs::patchImage, toHex (p), nullptr);
}

//==============================================================================
// Requests

void Mks70Processor::selectPatch (int number)
{
    number = juce::jlimit (0, 127, number);
    apvts.state.setProperty (StateIDs::patchNumber, number, nullptr);
    patchNumberCached = number;
    queue ({ (uint8_t) (0xc0 | ((getChannel (2) - 1) & 15)), (uint8_t) number });
    const juce::ScopedLock sl (inLock);
    statusQueue.add ("Patch " + patchLabel (number) + " selected: waiting for the unit to send it...");
}

void Mks70Processor::requestGet() { selectPatch (getPatchNumber()); }
void Mks70Processor::requestSendAll() { sendAllRequested = true; }

void Mks70Processor::startBackup()
{
    backup = {};
    backup.listening = true;
    backup.startMs = juce::Time::getMillisecondCounterHiRes();
    const juce::ScopedLock sl (inLock);
    statusQueue.add ("Listening: on the MKS-70 press WRITE, turn to MIDI BULK DUMP INTERNAL, press ENTER");
}

juce::File Mks70Processor::getDataFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("MKS-70 Editor");
}

void Mks70Processor::parseBulk (const juce::MemoryBlock& data, std::vector<ToneEntry>& tones, int& patches) const
{
    patches = 0;
    forEachSysex (data, [&] (const mks::sysex::Parsed& p)
    {
        if (p.kind == mks::sysex::Kind::toneBld)
        {
            mks::Tone t = mks::initTone();
            if (mks::sysex::toneFromData (p.data, t))
                tones.push_back ({ juce::String (p.value + 1).paddedLeft ('0', 2) + "  " + nameOf (t.data(), mks::toneNameLength), t });
        }
        else if (p.kind == mks::sysex::Kind::patchBld)
            ++patches;
    });
}

void Mks70Processor::loadToneLibraryFromLatestBackup()
{
    auto folders = getDataFolder().findChildFiles (juce::File::findDirectories, false, "Backup *");
    std::sort (folders.begin(), folders.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName() > b.getFileName(); });
    for (const auto& folder : folders)
    {
        juce::MemoryBlock data;
        if (! folder.getChildFile ("MKS-70 bulk internal.syx").loadFileAsData (data))
            continue;
        std::vector<ToneEntry> tones;
        int patches = 0;
        parseBulk (data, tones, patches);
        if (! tones.empty())
        {
            const juce::ScopedLock sl (inLock);
            toneLibrary = std::move (tones);
            toneLibrarySource = folder.getFileName().toLowerCase();
            return;
        }
    }
}

std::vector<Mks70Processor::ToneEntry> Mks70Processor::getToneLibrary() const
{
    const juce::ScopedLock sl (inLock);
    return toneLibrary;
}

juce::String Mks70Processor::getToneLibrarySource() const
{
    const juce::ScopedLock sl (inLock);
    return toneLibrarySource;
}

void Mks70Processor::finishBackup()
{
    auto status = [this] (const juce::String& s) { const juce::ScopedLock sl (inLock); statusQueue.add (s); };
    const auto data = backup.data;
    backup = {};
    if (data.isEmpty())
    {
        status ("Backup: nothing arrived from the unit (check MIDI IN and menu 21 SYSTEM EXCLUSIVE)");
        return;
    }
    const auto folder = getDataFolder().getChildFile ("Backup " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
    folder.createDirectory();
    folder.getChildFile ("MKS-70 bulk internal.syx").replaceWithData (data.getData(), data.getSize());
    std::vector<ToneEntry> tones;
    int patches = 0;
    parseBulk (data, tones, patches);
    {
        const juce::ScopedLock sl (inLock);
        if (! tones.empty())
        {
            toneLibrary = tones;
            toneLibrarySource = folder.getFileName().toLowerCase();
        }
    }
    status ("Backup saved in Documents/MKS-70 Editor/" + folder.getFileName() + ": " + juce::String (patches)
            + " patches, " + juce::String ((int) tones.size()) + " tones");
}

juce::String Mks70Processor::takeStatus()
{
    const juce::ScopedLock sl (inLock);
    if (statusQueue.isEmpty())
        return {};
    const auto s = statusQueue[statusQueue.size() - 1];
    statusQueue.clear();
    return s;
}

juce::String Mks70Processor::getLastChange() const
{
    const juce::ScopedLock sl (inLock);
    return lastChange;
}

void Mks70Processor::noteChange (const juce::String& s)
{
    const juce::ScopedLock sl (inLock);
    lastChange = s;
}

//==============================================================================

void Mks70Processor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    // No audio: the MKS-70 is patched in through the audio interface. Notes on the host track go to the
    // tone A channel; channel 2 of the track goes to the tone B channel.
    audio.clear();
    const int chA = channelsCached[0].load(), chB = channelsCached[1].load();
    for (const auto meta : midi)
    {
        auto m = meta.getMessage();
        if (m.isSysEx())
            continue;
        if (m.getChannel() > 0)
            m.setChannel (m.getChannel() == 2 ? chB : chA);
        send (m);
    }
    midi.clear();
}

void Mks70Processor::senderTick (double nowMs)
{
    if (resyncRequested.exchange (false))
    {
        const auto a = toneFromParams (0), b = toneFromParams (1);
        const auto p = patchFromParams();
        const juce::SpinLock::ScopedLockType lock (imageLock);
        lastSentTone = { a, b };
        lastSentPatch = p;
    }
    if (! isOutputOpen() || nowMs < nextSendMs)
        return;
    if (holdUntilMs > 0.0)
    {
        if (awaitingToneReplies.load() > 0 && nowMs < holdUntilMs)
            return;
        holdUntilMs = 0.0;
        awaitingToneReplies = 0;
        nextSendMs = nowMs + minGapMs;
        return;
    }

    const int ch = channelsCached[2].load() - 1;

    if (sendAllRequested.exchange (false))
    {
        const auto a = toneFromParams (0), b = toneFromParams (1);
        const auto p = patchFromParams();
        {
            const juce::SpinLock::ScopedLockType lock (imageLock);
            lastSentTone = { a, b };
            lastSentPatch = p;
        }
        soundKnown = true;
        // The patch first (it names its tones), then the tones, then the two patch bytes an APR leaves out.
        queue (mks::sysex::patchApr (ch, p));
        queue (mks::sysex::toneApr (ch, 0, a));
        queue (mks::sysex::toneApr (ch, 1, b));
        queue (mks::sysex::patchParameter (ch, 0x33, p[0x33]));
        queue (mks::sysex::patchParameter (ch, 0x34, p[0x34]));
    }

    mks::sysex::Bytes next;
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
        if (next[0] == 0xf0)
            send (toMidi (next));
        else
            send (juce::MidiMessage (next[0], next[1]));
        // 3125 bytes/s on the cable, then a pause for the unit to digest it.
        nextSendMs = nowMs + (double) next.size() * 0.32 + minGapMs;
        if (next.size() > 6 && next[0] == 0xf0 && next[2] == 0x35 && next[5] == 0x30)
        {
            awaitingToneReplies = 2;
            holdUntilMs = nowMs + patchReplyTimeoutMs;
        }
        return;
    }

    if (incomingPending.load() > 0)
        return;   // data from the unit is on its way to the parameters: do not echo it

    // One changed byte per tick, as an IPR: patch first, then tone A, then tone B.
    const auto p = patchFromParams();
    std::array<mks::Tone, 2> tones { toneFromParams (0), toneFromParams (1) };
    mks::Patch sentPatch;
    std::array<mks::Tone, 2> sentTones;
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        sentPatch = lastSentPatch;
        sentTones = lastSentTone;
    }
    for (int a = 0; a < mks::patchBytes; ++a)
        if (p[(size_t) a] != sentPatch[(size_t) a])
        {
            send (toMidi (mks::sysex::patchParameter (ch, a, p[(size_t) a])));
            const juce::SpinLock::ScopedLockType lock (imageLock);
            lastSentPatch[(size_t) a] = p[(size_t) a];
            nextSendMs = nowMs + paramGapMs;
            return;
        }
    for (int t = 0; t < 2; ++t)
        for (int a = 0; a < mks::toneBytes; ++a)
            if (tones[(size_t) t][(size_t) a] != sentTones[(size_t) t][(size_t) a])
            {
                send (toMidi (mks::sysex::toneParameter (ch, t, a, tones[(size_t) t][(size_t) a])));
                const juce::SpinLock::ScopedLockType lock (imageLock);
                lastSentTone[(size_t) t][(size_t) a] = tones[(size_t) t][(size_t) a];
                nextSendMs = nowMs + paramGapMs;
                return;
            }
}

void Mks70Processor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (! m.isSysEx())
        return;
    const auto* raw = m.getRawData();
    const auto size = (size_t) m.getRawDataSize();
    auto parsed = mks::sysex::parse (raw, size);
    if (parsed.kind == mks::sysex::Kind::none || parsed.kind == mks::sysex::Kind::other)
        return;
    midiInActivity = true;
    unitAnswered = true;
    const juce::ScopedLock sl (inLock);
    if (backup.listening && (parsed.kind == mks::sysex::Kind::toneBld || parsed.kind == mks::sysex::Kind::patchBld))
    {
        backup.data.append (raw, size);
        ++backup.messages;
        backup.lastMs = juce::Time::getMillisecondCounterHiRes();
        return;
    }
    incoming.push_back (std::move (parsed));
    incomingRaw.emplace_back (raw, size);
    ++incomingPending;
}

void Mks70Processor::timerCallback()
{
    std::vector<mks::sysex::Parsed> batch;
    std::vector<juce::MemoryBlock> raw;
    {
        const juce::ScopedLock sl (inLock);
        batch.swap (incoming);
        raw.swap (incomingRaw);
    }
    // Everything the unit sends (APR, IPR, PGR) is kept in a log: it is the reference for decoding the
    // packed patch format of the bulk dumps, and a record of the sounds the unit has played.
    if (! raw.empty() && ! isHostedByValidator() && testSink == nullptr)
    {
        const auto folder = getDataFolder();
        folder.createDirectory();
        juce::FileOutputStream log (folder.getChildFile ("Received from the unit.syx"));
        if (log.openedOk())
            for (const auto& m : raw)
                log.write (m.getData(), m.getSize());
    }
    auto status = [this] (const juce::String& s) { const juce::ScopedLock sl (inLock); statusQueue.add (s); };

    using K = mks::sysex::Kind;
    for (const auto& p : batch)
    {
        const int t = p.group == 2 ? 1 : 0;
        switch (p.kind)
        {
            case K::toneApr:
            {
                // The unit reporting the tone it loaded for a patch we sent: when our own tone for that
                // slot is waiting to go out, the report is stale and must not reach the panel.
                if (awaitingToneReplies.load() > 0)
                {
                    --awaitingToneReplies;
                    if (toneAprQueued (t))
                        break;
                }
                mks::Tone tone;
                {
                    const juce::SpinLock::ScopedLockType lock (imageLock);
                    tone = baseTone[(size_t) t];
                }
                if (mks::sysex::toneFromData (p.data, tone))
                {
                    applyTone (t, tone, false);
                    soundKnown = true;
                    ++aprsReceived;
                    status ("Tone " + juce::String (t == 0 ? "A" : "B") + " \"" + getToneName (t) + "\" read from the unit");
                }
                break;
            }
            case K::patchApr:
            {
                // A 51-byte APR leaves 33 and 34 as the editor last knew them.
                mks::Patch patch = getPatch();
                if (mks::sysex::patchFromData (p.data, patch))
                {
                    applyPatch (patch, false);
                    soundKnown = true;
                    ++aprsReceived;
                    status ("Patch \"" + getPatchName() + "\" read from the unit");
                }
                break;
            }
            case K::toneIpr:
            case K::patchIpr:
            {
                ++iprsReceived;
                if (p.kind == K::toneIpr && p.address < mks::toneBytes)
                {
                    auto tone = getTone (t);
                    tone[(size_t) p.address] = (uint8_t) p.value;
                    applyTone (t, tone, false);
                    for (const auto& f : mks::toneFields)
                        if (f.address == p.address)
                            noteChange (juce::String (t == 0 ? "A " : "B ") + juce::String (f.name).toUpperCase());
                }
                else if (p.kind == K::patchIpr && p.address < mks::patchBytes)
                {
                    auto patch = getPatch();
                    patch[(size_t) p.address] = (uint8_t) p.value;
                    applyPatch (patch, false);
                }
                break;
            }
            case K::patchPgr:
                patchNumberCached = p.value;
                apvts.state.setProperty (StateIDs::patchNumber, p.value, nullptr);
                break;
            case K::tonePgr:
            {
                const int field = t == 0 ? 11 : 19;   // aTone / bTone
                auto patch = getPatch();
                mks::setField (patch, mks::patchFields[field], p.value);
                applyPatch (patch, false);
                break;
            }
            case K::toneBld: case K::patchBld:
                status ("Bulk data arrived: press BACKUP first to save it");
                break;
            case K::none: case K::other: break;
        }
        --incomingPending;
    }

    if (backup.listening)
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (backup.messages > 0 && now - backup.lastMs > backupQuietMs)
            finishBackup();
        else if (backup.messages == 0 && now - backup.startMs > 120000.0)
        {
            backup = {};
            status ("Backup cancelled: no bulk dump within two minutes");
        }
    }
}

//==============================================================================
// Files

bool Mks70Processor::importSysex (const juce::MemoryBlock& data, juce::String& message, const juce::String& fileName)
{
    using K = mks::sysex::Kind;
    bool patchFound = false;
    std::array<bool, 2> toneFound { false, false };
    mks::Patch patch = getPatch();
    std::array<mks::Tone, 2> tones { getTone (0), getTone (1) };
    forEachSysex (data, [&] (const mks::sysex::Parsed& p)
    {
        if (p.kind == K::patchApr && ! patchFound)
            patchFound = mks::sysex::patchFromData (p.data, patch);
        else if (p.kind == K::toneApr)
        {
            const int t = p.group == 2 ? 1 : 0;
            if (! toneFound[(size_t) t])
                toneFound[(size_t) t] = mks::sysex::toneFromData (p.data, tones[(size_t) t]);
        }
    });
    const bool send = isOutputOpen();
    if (patchFound || toneFound[0] || toneFound[1])
    {
        if (patchFound) applyPatch (patch, send);
        if (toneFound[0]) applyTone (0, tones[0], send);
        if (toneFound[1]) applyTone (1, tones[1], send);
        message = juce::String ("Loaded ") + (patchFound ? "patch \"" + getPatchName() + "\"" : juce::String ("tones"))
                + (toneFound[0] && toneFound[1] ? " with tones A and B" : toneFound[0] ? " (tone A)" : toneFound[1] ? " (tone B)" : "");
        return true;
    }

    std::vector<ToneEntry> bulkTones;
    int patches = 0;
    parseBulk (data, bulkTones, patches);
    if (! bulkTones.empty())
    {
        const juce::ScopedLock sl (inLock);
        toneLibrary = std::move (bulkTones);
        toneLibrarySource = fileName.isNotEmpty() ? fileName : juce::String ("file");
        message = "Bulk dump loaded: " + juce::String ((int) toneLibrary.size()) + " tones under PRESETS";
        return true;
    }
    message = "No MKS-70 patch or tone found in the file";
    return false;
}

bool Mks70Processor::readBank (const juce::MemoryBlock& data, Bank& bank)
{
    int patches = 0;
    forEachSysex (data, [&] (const mks::sysex::Parsed& p)
    {
        if (p.kind == mks::sysex::Kind::patchBld && p.value < 64)
        {
            mks::Patch patch;
            if (mks::sysex::patchFromBld (p.data, patch))
            {
                bank.patches[(size_t) p.value] = patch;
                bank.patchValid[(size_t) p.value] = true;
                ++patches;
            }
        }
        else if (p.kind == mks::sysex::Kind::toneBld && p.value < 50 && p.data.size() >= (size_t) mks::toneBytes)
        // Longer: a fast dump lost the F7 and the next tone ran into this one; the first 59 bytes are still
        // this tone (seen on Ale's unit with COMPATIBILITY OFF).
        {
            mks::Tone tone = mks::initTone();
            if (mks::sysex::toneFromData (p.data, tone))
            {
                bank.tones[(size_t) p.value] = tone;
                bank.toneValid[(size_t) p.value] = true;
            }
        }
    });
    return patches > 0;
}

std::vector<Mks70Processor::Bank> Mks70Processor::findBanks() const
{
    std::vector<Bank> banks;
    for (const auto& f : getDataFolder().findChildFiles (juce::File::findFiles, true, "*.syx;*.SYX"))
    {
        if (f.getSize() < 2000 || f.getSize() > 200000)
            continue;   // a single patch or tone, or something else
        juce::MemoryBlock data;
        if (! f.loadFileAsData (data))
            continue;
        Bank bank;
        if (! readBank (data, bank))
            continue;
        bank.file = f;
        const auto parent = f.getParentDirectory().getFileName();
        bank.name = parent.startsWith ("Backup ") ? "MKS-70 " + parent : f.getFileNameWithoutExtension();
        banks.push_back (std::move (bank));
    }
    std::sort (banks.begin(), banks.end(), [] (const Bank& a, const Bank& b)
    {
        const bool ba = a.name.startsWith ("MKS-70 Backup"), bb = b.name.startsWith ("MKS-70 Backup");
        if (ba != bb) return ba;
        return ba ? a.name > b.name : a.name.compareIgnoreCase (b.name) < 0;
    });
    return banks;
}

juce::String Mks70Processor::loadBankPatch (const Bank& bank, int index)
{
    if (index < 0 || index >= 64 || ! bank.patchValid[(size_t) index])
        return "That patch did not arrive complete in this bulk dump";
    const auto& patch = bank.patches[(size_t) index];
    const bool send = isOutputOpen();
    const int ch = getChannel (2) - 1;

    // The patch first (it makes the unit load the tone numbers from its own memory), then the bank's
    // tones over them. Tones 51-100 are the unit's ROM tones: the unit plays its own, the panel keeps
    // what it showed.
    applyPatch (patch, false);
    std::array<bool, 2> fromBank { false, false };
    juce::StringArray rom;
    for (int t = 0; t < 2; ++t)
    {
        const int number = mks::getField (patch, mks::patchFields[t == 0 ? 11 : 19]);
        if (number < 50 && bank.toneValid[(size_t) number])
        {
            applyTone (t, bank.tones[(size_t) number], false);
            fromBank[(size_t) t] = true;
        }
        else
            rom.add (juce::String (t == 0 ? "A" : "B") + " = " + juce::String (number + 1)
                     + (number < 50 ? " (missing in the dump)" : " (ROM)"));
    }
    if (send)
    {
        queue (mks::sysex::patchApr (ch, patch));
        for (int t = 0; t < 2; ++t)
            if (fromBank[(size_t) t])   // the bank's bytes as they are, not rebuilt from the panel
                queue (mks::sysex::toneApr (ch, t, bank.tones[(size_t) mks::getField (patch, mks::patchFields[t == 0 ? 11 : 19])]));
        queue (mks::sysex::patchParameter (ch, 0x33, patch[0x33]));
        queue (mks::sysex::patchParameter (ch, 0x34, patch[0x34]));
    }
    soundKnown = fromBank[0] && fromBank[1];
    const char* row = "ABCDEFGH";
    juce::String s = bank.name + " " + juce::String::charToString ((juce::juce_wchar) row[index / 8]) + juce::String (index % 8 + 1)
                   + " \"" + getPatchName() + "\" loaded" + (send ? " and sent" : "");
    if (! rom.isEmpty())
        s << "; tones " << rom.joinIntoString (", ") << " are played from the unit's memory";
    return s;
}

juce::MemoryBlock Mks70Processor::exportSysex() const
{
    const int ch = getChannel (2) - 1;
    juce::MemoryBlock out;
    for (const auto& b : { mks::sysex::patchApr (ch, getPatch()), mks::sysex::toneApr (ch, 0, getTone (0)), mks::sysex::toneApr (ch, 1, getTone (1)) })
        out.append (b.data(), b.size());
    return out;
}

//==============================================================================

void Mks70Processor::getStateInformation (juce::MemoryBlock& destData)
{
    storeImages();
    auto state = apvts.copyState();
    state.setProperty (StateIDs::soundKnown, soundKnown.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void Mks70Processor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    const auto& s = apvts.state;
    channelsCached[0] = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::channelA, 1));
    channelsCached[1] = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::channelB, 2));
    channelsCached[2] = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::controlCh, 6));
    patchNumberCached = juce::jlimit (0, 127, (int) s.getProperty (StateIDs::patchNumber, 0));
    targetCached = juce::jlimit (0, 2, (int) s.getProperty (StateIDs::target, 0));
    {
        const juce::SpinLock::ScopedLockType lock (imageLock);
        fromHex (s.getProperty (StateIDs::toneAImage).toString(), baseTone[0]);
        fromHex (s.getProperty (StateIDs::toneBImage).toString(), baseTone[1]);
        fromHex (s.getProperty (StateIDs::patchImage).toString(), basePatch);
    }
    const bool known = (bool) s.getProperty (StateIDs::soundKnown, false);
    soundKnown = known;

    openPortsFromState();
    // Only a real sound is recalled. A state with the default values (Logic hands one to a new instance)
    // must not change the unit: the editor waits for GET or SEND instead.
    if (known && (bool) s.getProperty (StateIDs::recallOnLoad, true))
        requestSendAll();
    else
        resyncRequested = true;
}

juce::AudioProcessorEditor* Mks70Processor::createEditor()
{
    return new Mks70Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Mks70Processor();
}
