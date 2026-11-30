#include <algorithm>
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int senderIntervalMs = 4;
constexpr int maxMessagesPerTick = 3;           // ~750 messages/s, below the 1000/s a DIN cable carries
constexpr double programHoldOffMs = 150.0;      // let the DrumStation load the program first
constexpr double auditionMs = 200.0;
constexpr int auditionVelocity = 100;
constexpr double dumpIntervalMs = 120.0;        // a 288-byte dump takes about 92 ms on a DIN cable

juce::String twoDigits (int v) { return juce::String (v).paddedLeft ('0', 2); }

// Panel scales: tune knobs read -5..+5, the others 0..10, pan L/C/R.
juce::String formatUnipolar (int v) { return juce::String (v / 12.7f, 1); }
juce::String formatBipolar (int v)
{
    const float x = (v - 64) / 12.7f;
    return (x > 0.04f ? "+" : "") + juce::String (x, 1);
}
juce::String formatPan (int v)
{
    if (v == 64) return "C";
    return v < 64 ? "L" + juce::String (64 - v) : "R" + juce::String (v - 64);
}

juce::String findDevice (const juce::Array<juce::MidiDeviceInfo>& devices, const juce::String& id, const juce::String& name)
{
    for (const auto& d : devices)
        if (id.isNotEmpty() && d.identifier == id)
            return d.identifier;
    for (const auto& d : devices)
        if (name.isNotEmpty() && d.name == name)
            return d.identifier;
    // Nothing chosen yet: a port named after the unit in Audio MIDI Setup (e.g. "DrumStation").
    if (id.isEmpty() && name.isEmpty())
        for (const auto& d : devices)
            if (d.name.containsIgnoreCase ("drumstation") || d.name.containsIgnoreCase ("drum station"))
                return d.identifier;
    return {};
}
} // namespace

DrumstationProcessor::DrumstationProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "DrumstationState", createLayout())
{
    for (auto& p : pendingIncoming)
        p.store (-1);
    for (auto& p : pendingIncomingLevel)
        p.store (-1);

    for (int v = 0; v < ds::numVoices; ++v)
        for (int c = 0; c < ds::numControls; ++c)
        {
            const int cc = ds::controllerFor (ds::voices[v], (ds::Control) c);
            if (cc < 0)
                continue;
            jassert (byController[(size_t) cc].param == nullptr); // every controller belongs to one sound
            const auto id = paramId (v, (ds::Control) c);
            byController[(size_t) cc] = { apvts.getRawParameterValue (id), apvts.getParameter (id) };
        }
    byController[ds::ccVolume] = { apvts.getRawParameterValue (ParamIDs::volume), apvts.getParameter (ParamIDs::volume) };
    for (int v = 0; v < ds::numVoices; ++v)
    {
        const auto id = paramId (v, ds::ctlLevel);
        levels[(size_t) v] = { apvts.getRawParameterValue (id), apvts.getParameter (id) };
    }

    juce::PropertiesFile::Options options;
    options.applicationName = "Drumstation Editor";
    options.folderName = "Slopebox Audio";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);

    // Defaults; a new instance starts on the ports used last time.
    auto& s = apvts.state;
    auto* settings = appProperties.getUserSettings();
    s.setProperty (StateIDs::outPort, settings->getValue (StateIDs::outPort), nullptr);
    s.setProperty (StateIDs::outPortName, settings->getValue (StateIDs::outPortName), nullptr);
    s.setProperty (StateIDs::inPort, settings->getValue (StateIDs::inPort), nullptr);
    s.setProperty (StateIDs::inPortName, settings->getValue (StateIDs::inPortName), nullptr);
    s.setProperty (StateIDs::rxChannel, settings->getIntValue (StateIDs::rxChannel, 10), nullptr);
    s.setProperty (StateIDs::txChannel, settings->getIntValue (StateIDs::txChannel, 10), nullptr);
    s.setProperty (StateIDs::recallOnLoad, true, nullptr);
    s.setProperty (StateIDs::gmSet, 0, nullptr);
    s.setProperty (StateIDs::kit, 1, nullptr);
    s.setProperty (StateIDs::editVoice, ds::findVoice (ds::kit909, ds::secBass, 0), nullptr);
    for (int i = 0; i < ds::numSections; ++i)
        s.setProperty (StateIDs::selectPrefix + juce::String (i), 0, nullptr);
    s.setProperty (StateIDs::congaSelect, 0, nullptr);
    rxChannelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::rxChannel));
    txChannelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::txChannel));

    loadLibrary();
    shownProgram = juce::roundToInt (apvts.getRawParameterValue (ParamIDs::program)->load());
    markAllSent();
    openPortsFromState();

    juce::Timer::startTimerHz (30);
    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

DrumstationProcessor::~DrumstationProcessor()
{
    juce::HighResolutionTimer::stopTimer();
    juce::Timer::stopTimer();
    if (midiIn != nullptr)
        midiIn->stop();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiIn.reset();
    midiOut.reset();
}

juce::String DrumstationProcessor::paramId (int voice, ds::Control c)
{
    return juce::String (ds::voices[voice].id) + "_" + ds::controlSuffix (c);
}

juce::AudioProcessorValueTreeState::ParameterLayout DrumstationProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto attrs = [] (String (*fmt) (int))
    {
        return AudioParameterIntAttributes().withStringFromValueFunction ([fmt] (int v, int) { return fmt (v); });
    };

    layout.add (std::make_unique<AudioParameterInt> (ParameterID { ParamIDs::volume, 1 }, "Volume", 0, 127, 127,
                                                     attrs (formatUnipolar)));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { ParamIDs::program, 1 }, "Program", 0, ds::numPrograms - 1, 0,
                                                     attrs (twoDigits)));

    for (int v = 0; v < ds::numVoices; ++v)
    {
        const auto& voice = ds::voices[v];
        auto group = std::make_unique<AudioProcessorParameterGroup> (voice.id, voice.name, " ");

        for (int c = 0; c < ds::numControls; ++c)
        {
            const auto ctl = (ds::Control) c;
            if (! ds::hasControl (voice, ctl))
                continue;

            const bool isTune = ctl == ds::ctlTune && String (voice.tuneName) == "Tune";
            const int def = (ctl == ds::ctlFrontCut || ctl == ds::ctlDistortion) ? 0 : (ctl == ds::ctlLevel ? 127 : 64);
            auto fmt = ctl == ds::ctlPan ? formatPan : (isTune ? formatBipolar : formatUnipolar);

            group->addChild (std::make_unique<AudioParameterInt> (
                ParameterID { paramId (v, ctl), 1 },
                String (voice.name) + " " + ds::controlName (voice, ctl),
                0, 127, def, attrs (fmt)));
        }
        layout.add (std::move (group));
    }
    return layout;
}

bool DrumstationProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void DrumstationProcessor::prepareToPlay (double, int) {}

//==============================================================================
// MIDI ports

void DrumstationProcessor::setOutputPort (const juce::String& identifier)
{
    std::unique_ptr<juce::MidiOutput> port;
    juce::String name;
    if (identifier.isNotEmpty())
    {
        port = juce::MidiOutput::openDevice (identifier);
        if (port != nullptr)
            name = port->getName();
    }
    {
        const juce::SpinLock::ScopedLockType lock (portLock);
        std::swap (midiOut, port);
    }
    apvts.state.setProperty (StateIDs::outPort, identifier, nullptr);
    apvts.state.setProperty (StateIDs::outPortName, name, nullptr);
    rememberPortsAsDefault();
}

void DrumstationProcessor::setInputPort (const juce::String& identifier)
{
    if (midiIn != nullptr)
        midiIn->stop();
    {
        const juce::SpinLock::ScopedLockType lock (portLock);
        midiIn.reset();
    }

    juce::String name;
    if (identifier.isNotEmpty())
    {
        auto port = juce::MidiInput::openDevice (identifier, this);
        if (port != nullptr)
        {
            name = port->getName();
            port->start();
            const juce::SpinLock::ScopedLockType lock (portLock);
            midiIn = std::move (port);
        }
    }
    apvts.state.setProperty (StateIDs::inPort, identifier, nullptr);
    apvts.state.setProperty (StateIDs::inPortName, name, nullptr);
    rememberPortsAsDefault();
}

bool DrumstationProcessor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }
bool DrumstationProcessor::isInputOpen() const { return midiIn != nullptr; }

// Plug-in validators (auval, pluginval) load the plug-in and move every parameter.
// With the hardware ports open, that would send controllers, program changes and dumps
// to the unit, so under a validator the plug-in never opens a port.
bool DrumstationProcessor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval");
}

void DrumstationProcessor::openPortsFromState()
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

    // Keep the saved names when the interface is not connected, so it is found again next time.
    if (out.isEmpty()) apvts.state.setProperty (StateIDs::outPortName, outName, nullptr);
    if (in.isEmpty())  apvts.state.setProperty (StateIDs::inPortName, inName, nullptr);
}

void DrumstationProcessor::rememberPortsAsDefault()
{
    if (isHostedByValidator())
        return;
    auto* settings = appProperties.getUserSettings();
    for (auto* key : { StateIDs::outPort, StateIDs::outPortName, StateIDs::inPort, StateIDs::inPortName,
                       StateIDs::rxChannel, StateIDs::txChannel })
        settings->setValue (key, apvts.state.getProperty (key));
    settings->saveIfNeeded();
}

void DrumstationProcessor::setRxChannel (int ch)
{
    ch = juce::jlimit (1, 16, ch);
    apvts.state.setProperty (StateIDs::rxChannel, ch, nullptr);
    rxChannelCached = ch;
    rememberPortsAsDefault();
}

void DrumstationProcessor::setTxChannel (int ch)
{
    ch = juce::jlimit (1, 16, ch);
    apvts.state.setProperty (StateIDs::txChannel, ch, nullptr);
    txChannelCached = ch;
    rememberPortsAsDefault();
}

void DrumstationProcessor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

void DrumstationProcessor::send (const juce::MidiMessage& m)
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

//==============================================================================

void DrumstationProcessor::requestSendAll() { sendAllRequested = true; }
void DrumstationProcessor::requestAudition (int voice) { auditionRequested = voice; }

void DrumstationProcessor::markAllSent()
{
    for (size_t cc = 0; cc < 128; ++cc)
        lastSent[cc] = byController[cc].value != nullptr ? juce::roundToInt (byController[cc].value->load()) : -1;
    for (size_t v = 0; v < levels.size(); ++v)
        lastLevelSent[v] = juce::roundToInt (levels[v].value->load());
    lastProgramSent = juce::roundToInt (apvts.getRawParameterValue (ParamIDs::program)->load());
}

//==============================================================================
// Program dumps

ds::sysex::Body DrumstationProcessor::currentBody()
{
    ds::sysex::Body b;
    {
        const juce::SpinLock::ScopedLockType lock (bodyLock);
        b = body;
    }
    for (int v = 0; v < ds::numVoices; ++v)
        for (int c = 0; c < ds::numControls; ++c)
        {
            const auto ctl = (ds::Control) c;
            std::atomic<float>* value = nullptr;
            if (ctl == ds::ctlLevel)
                value = levels[(size_t) v].value;
            else if (const int cc = ds::controllerFor (ds::voices[v], ctl); cc >= 0)
                value = byController[(size_t) cc].value;
            if (value != nullptr)
                ds::sysex::setValue (b, v, ctl, juce::roundToInt (value->load()));
        }
    return b;
}

void DrumstationProcessor::applyDump (const ds::sysex::Body& b)
{
    {
        const juce::SpinLock::ScopedLockType lock (bodyLock);
        body = b;
    }
    // The parameters take the dump's values on the message thread; until then the sender holds
    // these controllers and levels back, so nothing goes back to the unit.
    for (int v = 0; v < ds::numVoices; ++v)
        for (int c = 0; c < ds::numControls; ++c)
        {
            const auto ctl = (ds::Control) c;
            const int value = ds::sysex::getValue (b, v, ctl);
            if (value < 0)
                continue;
            if (ctl == ds::ctlLevel)
            {
                lastLevelSent[(size_t) v] = value;
                pendingIncomingLevel[(size_t) v] = value;
            }
            else if (const int cc = ds::controllerFor (ds::voices[v], ctl); cc >= 0)
            {
                lastSent[(size_t) cc] = value;
                pendingIncoming[(size_t) cc] = value;
            }
        }
    bodyChanged = true;
    soundKnown = true;
    ++dumpsApplied;
}

bool DrumstationProcessor::loadDumpFile (const juce::MemoryBlock& data)
{
    const auto* bytes = static_cast<const uint8_t*> (data.getData());
    const size_t size = data.getSize();
    for (size_t i = 0; i + ds::sysex::singleMessageSize <= size; ++i)
    {
        ds::sysex::Body b;
        if (bytes[i] == 0xf0 && ds::sysex::decodeSingle (bytes + i, ds::sysex::singleMessageSize, b))
        {
            applyDump (b);
            dumpRequested = true;
            return true;
        }
    }
    return false;
}

juce::MemoryBlock DrumstationProcessor::currentDumpMessage()
{
    const auto m = ds::sysex::encodeSingle (currentBody());
    return juce::MemoryBlock (m.data(), m.size());
}

void DrumstationProcessor::storeInLibrary (int program, const ds::sysex::Body& b)
{
    if (! juce::isPositiveAndBelow (program, ds::numPrograms))
        return;
    {
        const juce::SpinLock::ScopedLockType lock (libraryLock);
        library[(size_t) program] = b;
        inLibrary[(size_t) program] = true;
    }
    libraryChanged = true;
}

void DrumstationProcessor::loadFromLibrary (int program)
{
    ds::sysex::Body b;
    {
        const juce::SpinLock::ScopedLockType lock (libraryLock);
        if (! juce::isPositiveAndBelow (program, ds::numPrograms) || ! inLibrary[(size_t) program])
        {
            lastProgramMissing = program;
            soundKnown = false;   // the unit plays a program the editor does not know
            return;
        }
        b = library[(size_t) program];
    }
    lastProgramMissing = -1;
    applyDump (b);
    --dumpsApplied;   // not a dump from the unit
}

bool DrumstationProcessor::hasProgramInLibrary (int program) const
{
    const juce::SpinLock::ScopedLockType lock (libraryLock);
    return juce::isPositiveAndBelow (program, ds::numPrograms) && inLibrary[(size_t) program];
}

int DrumstationProcessor::programsInLibrary() const
{
    const juce::SpinLock::ScopedLockType lock (libraryLock);
    return (int) std::count (inLibrary.begin(), inLibrary.end(), true);
}

void DrumstationProcessor::loadLibrary()
{
    auto* settings = appProperties.getUserSettings();
    const juce::SpinLock::ScopedLockType lock (libraryLock);
    for (int p = 0; p < ds::numPrograms; ++p)
    {
        juce::MemoryBlock hex;
        hex.loadFromHexString (settings->getValue ("program" + juce::String (p).paddedLeft ('0', 2)));
        inLibrary[(size_t) p] = hex.getSize() == ds::sysex::singleBodyBytes;
        if (inLibrary[(size_t) p])
            std::memcpy (library[(size_t) p].data(), hex.getData(), ds::sysex::singleBodyBytes);
    }
}

void DrumstationProcessor::saveLibrary()
{
    if (isHostedByValidator())
        return;
    auto* settings = appProperties.getUserSettings();
    settings->reload();   // another instance may have added programs
    for (int p = 0; p < ds::numPrograms; ++p)
    {
        ds::sysex::Body b;
        bool known;
        {
            const juce::SpinLock::ScopedLockType lock (libraryLock);
            known = inLibrary[(size_t) p];
            b = library[(size_t) p];
        }
        if (known)
            settings->setValue ("program" + juce::String (p).paddedLeft ('0', 2),
                                juce::String::toHexString (b.data(), (int) b.size(), 0));
    }
    settings->saveIfNeeded();
}

void DrumstationProcessor::storeBodyInState()
{
    ds::sysex::Body b;
    {
        const juce::SpinLock::ScopedLockType lock (bodyLock);
        b = body;
    }
    apvts.state.setProperty (StateIDs::dumpBody, juce::String::toHexString (b.data(), (int) b.size(), 0), nullptr);
}

void DrumstationProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    // No audio: the DrumStation's outputs go to the audio interface.
    audio.clear();

    // Notes and other channel messages from the track go to the DrumStation on its receive channel.
    const int rx = rxChannelCached.load();
    for (const auto meta : midi)
    {
        auto m = meta.getMessage();
        if (m.getChannel() > 0)
            m.setChannel (rx);
        send (m);
    }
    midi.clear();
}

void DrumstationProcessor::hiResTimerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const int rx = rxChannelCached.load();

    if (resyncRequested.exchange (false))
        markAllSent();

    if (! isOutputOpen())
        return;

    if (sendAllRequested.exchange (false))
    {
        soundKnown = true;   // the editor imposes its whole sound
        lastProgramSent = -1;
        for (auto& v : lastSent)
            v = -1;
        dumpRequested = true;
    }

    // Audition: one note, released after a short time.
    const int audition = auditionRequested.exchange (-1);
    if (audition >= 0 && audition < ds::numVoices)
    {
        if (auditionNoteOn >= 0)
            send (juce::MidiMessage::noteOff (rx, auditionNoteOn));
        const auto& v = ds::voices[audition];
        const int note = (int) apvts.state.getProperty (StateIDs::gmSet, 0) == 0 ? v.noteGm808 : v.noteGm909;
        auditionNoteOn = -1;
        if (note >= 0)
        {
            send (juce::MidiMessage::noteOn (rx, note, (juce::uint8) auditionVelocity));
            auditionNoteOn = note;
            auditionOffAtMs = now + auditionMs;
        }
    }
    else if (auditionNoteOn >= 0 && now >= auditionOffAtMs)
    {
        send (juce::MidiMessage::noteOff (rx, auditionNoteOn));
        auditionNoteOn = -1;
    }

    // A plain program change does not resend the controllers: the DrumStation loads its stored kit.
    // "Send" and total recall resend everything after it, so the editor's sound is restored.
    const int program = juce::roundToInt (apvts.getRawParameterValue (ParamIDs::program)->load());
    if (program != lastProgramSent.load() && pendingIncomingProgram.load() < 0)
    {
        send (juce::MidiMessage::programChange (rx, program));
        lastProgramSent = program;
        holdOffUntilMs = now + programHoldOffMs;
        // A new program (not a resend): show its sound if the library knows it.
        if (program != shownProgram.exchange (program))
            loadFromLibrary (program);
    }

    if (now < holdOffUntilMs)
        return;

    // Levels: the whole sound goes to the edit buffer as one dump, at most every dumpIntervalMs.
    bool levelChanged = false;
    for (size_t v = 0; v < levels.size() && ! levelChanged; ++v)
        levelChanged = pendingIncomingLevel[v].load() < 0
                    && juce::roundToInt (levels[v].value->load()) != lastLevelSent[v].load();
    // A dump carries the whole sound: while the editor does not know the unit's sound (new instance,
    // or a program the library has not learned) it would overwrite the edit buffer with stale values.
    if ((levelChanged || dumpRequested.load()) && soundKnown.load() && now >= nextDumpAtMs)
    {
        dumpRequested = false;
        const auto b = currentBody();
        const auto m = ds::sysex::encodeSingle (b);
        send (juce::MidiMessage (m.data(), (int) m.size()));
        ++dumpsSent;
        // The dump carries every controller value too.
        for (int v = 0; v < ds::numVoices; ++v)
        {
            lastLevelSent[(size_t) v] = ds::sysex::getValue (b, v, ds::ctlLevel);
        }
        nextDumpAtMs = now + dumpIntervalMs;
        return;
    }

    int budget = maxMessagesPerTick;
    for (size_t cc = 0; cc < 128 && budget > 0; ++cc)
    {
        const auto& slot = byController[cc];
        if (slot.value == nullptr || pendingIncoming[cc].load() >= 0)
            continue;
        const int v = juce::roundToInt (slot.value->load());
        if (v == lastSent[cc].load())
            continue;
        send (juce::MidiMessage::controllerEvent (rx, (int) cc, v));
        lastSent[cc] = v;
        --budget;
    }
}

void DrumstationProcessor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (m.isSysEx())
    {
        // Universal SysEx (7E non-real-time, 7F real-time) is never a DrumStation dump: hosts send
        // tuning and similar messages, and a MIDI THRU loop would bring them back here.
        const auto* sysexBody = m.getSysExData();
        if (m.getSysExDataSize() > 0 && (sysexBody[0] == 0x7e || sysexBody[0] == 0x7f))
            return;

        {
            const juce::ScopedLock sl (sysexLock);
            sysexLog.append (m.getRawData(), (size_t) m.getRawDataSize());
            ++sysexReceived;
        }
        midiInActivity = true;

        ds::sysex::Body b;
        std::array<ds::sysex::Body, ds::sysex::numUserPrograms> all;
        if (ds::sysex::decodeSingle (m.getRawData(), (size_t) m.getRawDataSize(), b))
        {
            applyDump (b);
            storeInLibrary (shownProgram.load(), b);
        }
        else if (ds::sysex::decodeAll (m.getRawData(), (size_t) m.getRawDataSize(), all))
        {
            for (int p = 0; p < ds::sysex::numUserPrograms; ++p)
                storeInLibrary (ds::sysex::firstUserProgram + p, all[(size_t) p]);
        }
        return;
    }
    if (m.getChannel() != txChannelCached.load())
        return;

    if (m.isController())
    {
        const int cc = m.getControllerNumber();
        if (byController[(size_t) cc].param != nullptr)
        {
            lastSent[(size_t) cc] = m.getControllerValue();
            pendingIncoming[(size_t) cc] = m.getControllerValue();
            midiInActivity = true;
        }
    }
    else if (m.isProgramChange() && m.getProgramChangeNumber() < ds::numPrograms)
    {
        const int program = m.getProgramChangeNumber();
        lastProgramSent = program;
        pendingIncomingProgram = program;
        midiInActivity = true;
        if (program != shownProgram.exchange (program))
            loadFromLibrary (program);
    }
}

juce::MemoryBlock DrumstationProcessor::takeReceivedSysex()
{
    const juce::ScopedLock sl (sysexLock);
    juce::MemoryBlock out;
    out.swapWith (sysexLog);
    sysexReceived = 0;
    return out;
}

void DrumstationProcessor::timerCallback()
{
    // Apply values that came from the DrumStation. The sender holds these controllers back
    // until the parameter has the new value, so nothing is echoed.
    for (size_t cc = 0; cc < 128; ++cc)
    {
        const int v = pendingIncoming[cc].load();
        if (v < 0)
            continue;
        if (auto* p = byController[cc].param)
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) v));
            p->endChangeGesture();
        }
        pendingIncoming[cc] = -1;
    }

    for (size_t v = 0; v < levels.size(); ++v)
    {
        const int value = pendingIncomingLevel[v].load();
        if (value < 0)
            continue;
        if (auto* p = levels[v].param)
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
            p->endChangeGesture();
        }
        pendingIncomingLevel[v] = -1;
    }

    if (bodyChanged.exchange (false))
        storeBodyInState();
    if (libraryChanged.exchange (false))
        saveLibrary();

    const int prog = pendingIncomingProgram.load();
    if (prog >= 0)
    {
        if (auto* p = apvts.getParameter (ParamIDs::program))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) prog));
            p->endChangeGesture();
        }
        pendingIncomingProgram = -1;
    }
}

void DrumstationProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty (StateIDs::soundKnown, soundKnown.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void DrumstationProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    const auto& s = apvts.state;
    rxChannelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::rxChannel, 10));
    txChannelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::txChannel, 10));

    bool known = (bool) s.getProperty (StateIDs::soundKnown, false);
    {
        juce::MemoryBlock hex;
        hex.loadFromHexString (s.getProperty (StateIDs::dumpBody).toString());
        if (hex.getSize() == ds::sysex::singleBodyBytes)
        {
            const juce::SpinLock::ScopedLockType lock (bodyLock);
            std::memcpy (body.data(), hex.getData(), body.size());
            known = true;   // projects saved before soundKnown: a stored dump came from the unit
        }
    }
    soundKnown = known;

    shownProgram = juce::roundToInt (apvts.getRawParameterValue (ParamIDs::program)->load());
    openPortsFromState();
    // Total recall: the project's sound goes to the DrumStation when the project opens. Only a real
    // sound is recalled: Logic hands a new instance a state with the default values, which must not
    // overwrite the unit's edit buffer.
    if (known && (bool) s.getProperty (StateIDs::recallOnLoad, true))
        requestSendAll();
    else
        resyncRequested = true;
}

int DrumstationProcessor::getCurrentProgram()
{
    return juce::roundToInt (apvts.getRawParameterValue (ParamIDs::program)->load());
}

void DrumstationProcessor::setCurrentProgram (int program)
{
    if (auto* p = apvts.getParameter (ParamIDs::program); p != nullptr && juce::isPositiveAndBelow (program, ds::numPrograms))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) program));
        p->endChangeGesture();
    }
}

const juce::String DrumstationProcessor::getProgramName (int program)
{
    if (juce::isPositiveAndBelow (program, ds::numFactoryPrograms))
        return ds::factoryProgramNames[program];
    const auto key = "name" + juce::String (program).paddedLeft ('0', 2);
    const auto name = appProperties.getUserSettings()->getValue (key);
    return name.isNotEmpty() ? name : "User " + juce::String (program).paddedLeft ('0', 2);
}

void DrumstationProcessor::changeProgramName (int program, const juce::String& name)
{
    if (program < ds::numFactoryPrograms || program >= ds::numPrograms || isHostedByValidator())
        return;
    auto* settings = appProperties.getUserSettings();
    settings->setValue ("name" + juce::String (program).paddedLeft ('0', 2), name.trim().substring (0, 24));
    settings->saveIfNeeded();
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

juce::AudioProcessorEditor* DrumstationProcessor::createEditor()
{
    return new DrumstationEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DrumstationProcessor();
}
