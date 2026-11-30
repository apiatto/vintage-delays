#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int senderIntervalMs = 4;
constexpr int maxMessagesPerTick = 3;           // ~750 messages/s, below what a DIN cable carries
constexpr double programHoldOffMs = 150.0;      // let the unit load the program first
constexpr double auditionMs = 400.0;
constexpr int auditionNote = 36;                // C2
constexpr int noPending = -1000;                // pendingIncomingLocated: nothing waiting (values can be negative)
constexpr double dumpIntervalMs = 100.0;        // a 76-byte dump takes about 25 ms on a DIN cable

juce::String twoDigits (int v) { return juce::String (v).paddedLeft ('0', 2); }

juce::String findDevice (const juce::Array<juce::MidiDeviceInfo>& devices, const juce::String& id, const juce::String& name)
{
    for (const auto& d : devices)
        if (id.isNotEmpty() && d.identifier == id)
            return d.identifier;
    for (const auto& d : devices)
        if (name.isNotEmpty() && d.name == name)
            return d.identifier;
    // Nothing chosen yet: a port named after the unit (on Ale's MIDISPORT "Basstation").
    if (id.isEmpty() && name.isEmpty())
        for (const auto& d : devices)
            if (d.name.containsIgnoreCase ("basstation") || d.name.containsIgnoreCase ("bass station"))
                return d.identifier;
    return {};
}
} // namespace

BassstationProcessor::BassstationProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BassstationState", createLayout())
{
    for (auto& p : pendingIncoming)
        p.store (-1);
    for (auto& p : pendingIncomingLocated)
        p.store (noPending);

    for (const auto& p : bs::params)
        if (p.cc >= 0)
        {
            jassert (byController[(size_t) p.cc].param == nullptr);
            byController[(size_t) p.cc] = { apvts.getRawParameterValue (p.id), apvts.getParameter (p.id) };
        }

    for (int i = 0; i < bs::sysex::numLocations; ++i)
    {
        const auto& l = bs::sysex::locations[i];
        located[(size_t) i] = { apvts.getRawParameterValue (l.id), apvts.getParameter (l.id) };
        jassert (located[(size_t) i].param != nullptr);
        locatedCc[(size_t) i] = bs::params[bs::findParam (l.id)].cc;
    }

    juce::PropertiesFile::Options options;
    options.applicationName = "BassStation Editor";
    options.folderName = "Slopebox Audio";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);

    auto& s = apvts.state;
    auto* settings = appProperties.getUserSettings();
    s.setProperty (StateIDs::outPort, settings->getValue (StateIDs::outPort), nullptr);
    s.setProperty (StateIDs::outPortName, settings->getValue (StateIDs::outPortName), nullptr);
    s.setProperty (StateIDs::inPort, settings->getValue (StateIDs::inPort), nullptr);
    s.setProperty (StateIDs::inPortName, settings->getValue (StateIDs::inPortName), nullptr);
    s.setProperty (StateIDs::rxChannel, settings->getIntValue (StateIDs::rxChannel, bs::defaultChannel), nullptr);
    s.setProperty (StateIDs::txChannel, settings->getIntValue (StateIDs::txChannel, bs::defaultTxChannel), nullptr);
    s.setProperty (StateIDs::recallOnLoad, true, nullptr);
    s.setProperty (StateIDs::envSelect, 0, nullptr);
    s.setProperty (StateIDs::oscSelect, 0, nullptr);
    rxChannelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::rxChannel));
    txChannelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::txChannel));

    markAllSent();
    openPortsFromState();

    juce::Timer::startTimerHz (30);
    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

BassstationProcessor::~BassstationProcessor()
{
    juce::HighResolutionTimer::stopTimer();
    juce::Timer::stopTimer();
    if (midiIn != nullptr)
        midiIn->stop();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiIn.reset();
    midiOut.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout BassstationProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterInt> (ParameterID { ParamIDs::program, 1 }, "Program", 0, bs::numPrograms - 1, 0,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return twoDigits (v); })));

    for (const auto& p : bs::params)
    {
        const String name (p.name);
        if (p.kind == bs::Kind::choice)
        {
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { p.id, 1 }, name,
                                                                StringArray::fromTokens (p.choices, "|", ""), p.defaultValue));
            continue;
        }
        auto attrs = AudioParameterIntAttributes();
        if (p.kind == bs::Kind::unipolar)
            attrs = attrs.withStringFromValueFunction ([] (int v, int) { return String (v / 12.7f, 1); });
        else if (p.kind == bs::Kind::bipolar)
            attrs = attrs.withStringFromValueFunction ([] (int v, int)
            {
                const float x = (v - 64) / 12.7f;
                return (x > 0.04f ? "+" : "") + String (x, 1);
            });
        else if (p.minValue < 0)
            attrs = attrs.withStringFromValueFunction ([] (int v, int) { return (v > 0 ? "+" : "") + String (v); });
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { p.id, 1 }, name, p.minValue, p.maxValue, p.defaultValue, attrs));
    }
    return layout;
}

bool BassstationProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

//==============================================================================
// MIDI ports

void BassstationProcessor::setOutputPort (const juce::String& identifier)
{
    std::unique_ptr<juce::MidiOutput> port;
    juce::String name;
    if (identifier.isNotEmpty())
    {
        port = juce::MidiOutput::openDevice (identifier);
        if (port != nullptr)
        {
            name = port->getName();
            port->startBackgroundThread();   // timed MIDI clock (sendBlockOfMessages)
        }
    }
    {
        const juce::SpinLock::ScopedLockType lock (portLock);
        std::swap (midiOut, port);
    }
    apvts.state.setProperty (StateIDs::outPort, identifier, nullptr);
    apvts.state.setProperty (StateIDs::outPortName, name, nullptr);
    rememberPortsAsDefault();
}

void BassstationProcessor::setInputPort (const juce::String& identifier)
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

bool BassstationProcessor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }
bool BassstationProcessor::isInputOpen() const { return midiIn != nullptr; }

// Plug-in validators (auval, pluginval) load the plug-in and move every parameter.
// With the hardware ports open, that would send CCs, program changes and dumps
// to the unit, so under a validator the plug-in never opens a port.
bool BassstationProcessor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath)
                          .getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval");
}

void BassstationProcessor::openPortsFromState()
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

void BassstationProcessor::rememberPortsAsDefault()
{
    if (isHostedByValidator())
        return;
    auto* settings = appProperties.getUserSettings();
    for (auto* key : { StateIDs::outPort, StateIDs::outPortName, StateIDs::inPort, StateIDs::inPortName,
                       StateIDs::rxChannel, StateIDs::txChannel })
        settings->setValue (key, apvts.state.getProperty (key));
    settings->saveIfNeeded();
}

void BassstationProcessor::setRxChannel (int ch)
{
    ch = juce::jlimit (1, 16, ch);
    apvts.state.setProperty (StateIDs::rxChannel, ch, nullptr);
    rxChannelCached = ch;
    rememberPortsAsDefault();
}

void BassstationProcessor::setTxChannel (int ch)
{
    ch = juce::jlimit (1, 16, ch);
    apvts.state.setProperty (StateIDs::txChannel, ch, nullptr);
    txChannelCached = ch;
    rememberPortsAsDefault();
}

void BassstationProcessor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

void BassstationProcessor::send (const juce::MidiMessage& m)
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

void BassstationProcessor::requestSendAll() { sendAllRequested = true; }
void BassstationProcessor::requestAudition() { auditionRequested = true; }

void BassstationProcessor::markAllSent()
{
    for (size_t cc = 0; cc < 128; ++cc)
        lastSent[cc] = byController[cc].value != nullptr ? juce::roundToInt (byController[cc].value->load()) : -1;
    for (size_t i = 0; i < located.size(); ++i)
        lastDumped[i] = juce::roundToInt (located[i].value->load());
    lastProgramSent = juce::roundToInt (apvts.getRawParameterValue (ParamIDs::program)->load());
}

//==============================================================================
// Program dumps

// Raw parameter value: the index for choice parameters, the value for int parameters.
static int paramValue (std::atomic<float>* raw) { return juce::roundToInt (raw->load()); }

bs::sysex::Body BassstationProcessor::currentBody()
{
    bs::sysex::Body b;
    {
        const juce::SpinLock::ScopedLockType lock (bodyLock);
        b = body;
    }
    // Write only what differs, so the unit's full 8-bit values survive a round trip.
    for (int i = 0; i < bs::sysex::numLocations; ++i)
    {
        const auto& l = bs::sysex::locations[i];
        const int v = paramValue (located[(size_t) i].value);
        if (bs::sysex::getValue (b, l) != v)
            bs::sysex::setValue (b, l, v);
    }
    return b;
}

void BassstationProcessor::applyDump (const bs::sysex::Body& b)
{
    {
        const juce::SpinLock::ScopedLockType lock (bodyLock);
        body = b;
    }
    // The parameters take the dump's values on the message thread; until then the sender holds
    // them back, so nothing goes back to the unit.
    for (int i = 0; i < bs::sysex::numLocations; ++i)
    {
        const int v = bs::sysex::getValue (b, bs::sysex::locations[i]);
        if (const int cc = locatedCc[(size_t) i]; cc >= 0)
        {
            lastSent[(size_t) cc] = v;
            pendingIncoming[(size_t) cc] = v;
        }
        lastDumped[(size_t) i] = v;
        pendingIncomingLocated[(size_t) i] = v;
    }
    bodyChanged = true;
    unitProgramUnknown = false;
    soundKnown = true;
    ++dumpsApplied;
}

bool BassstationProcessor::loadDumpFile (const juce::MemoryBlock& data)
{
    const auto* bytes = static_cast<const uint8_t*> (data.getData());
    const size_t size = data.getSize();
    for (size_t i = 0; i + bs::sysex::singleMessageSize <= size; ++i)
    {
        bs::sysex::Body b;
        if (bytes[i] == 0xf0 && bs::sysex::decodeSingle (bytes + i, bs::sysex::singleMessageSize, b))
        {
            applyDump (b);
            dumpRequested = true;
            return true;
        }
    }
    return false;
}

juce::MemoryBlock BassstationProcessor::currentDumpMessage()
{
    const auto m = bs::sysex::encodeSingle (currentBody());
    return juce::MemoryBlock (m.data(), m.size());
}

void BassstationProcessor::storeBodyInState()
{
    bs::sysex::Body b;
    {
        const juce::SpinLock::ScopedLockType lock (bodyLock);
        b = body;
    }
    apvts.state.setProperty (StateIDs::dumpBody, juce::String::toHexString (b.data(), (int) b.size(), 0), nullptr);
}

void BassstationProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    // No audio: the BassStation's output goes to the audio interface.
    audio.clear();

    const int rx = rxChannelCached.load();
    for (const auto meta : midi)
    {
        auto m = meta.getMessage();
        if (m.getChannel() > 0)
            m.setChannel (rx);
        send (m);
    }
    midi.clear();

    if ((bool) apvts.state.getProperty (StateIDs::clockOut, false) && isOutputOpen())
    {
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                sendClock (*pos, audio.getNumSamples());
    }
    else if (clockWasPlaying)
    {
        send (juce::MidiMessage::midiStop());
        clockWasPlaying = false;
    }
}

void BassstationProcessor::sendClock (const juce::AudioPlayHead::PositionInfo& pos, int numSamples)
{
    const auto bpm = pos.getBpm();
    const auto ppq = pos.getPpqPosition();
    const bool playing = pos.getIsPlaying() && bpm.hasValue() && ppq.hasValue() && *bpm > 0.0;

    if (! playing)
    {
        if (clockWasPlaying)
            send (juce::MidiMessage::midiStop());
        clockWasPlaying = false;
        return;
    }

    constexpr double tick = 1.0 / 24.0;
    const double start = *ppq;
    const double end = start + (double) numSamples / getSampleRate() * (*bpm / 60.0);
    const double now = juce::Time::getMillisecondCounterHiRes();

    // Start from the top, or continue from the song position; also after a jump (loop, locate).
    if (! clockWasPlaying || start < nextTickPpq - 2.0 * tick || start > nextTickPpq + 2.0 * tick)
    {
        if (clockWasPlaying)
            send (juce::MidiMessage::midiStop());
        nextTickPpq = std::ceil (start / tick - 1.0e-6) * tick;
        if (start < 1.0e-3)
            send (juce::MidiMessage::midiStart());
        else
        {
            send (juce::MidiMessage::songPositionPointer (juce::roundToInt (std::floor (start * 4.0))));
            send (juce::MidiMessage::midiContinue());
        }
        clockWasPlaying = true;
        anchorPpq = start;
        anchorMs = now;
        anchorBpm = *bpm;
    }
    else if (! juce::approximatelyEqual (anchorBpm, *bpm))
    {
        // Tempo change: keep the timeline continuous from this block's start.
        anchorMs += (start - anchorPpq) * 60000.0 / anchorBpm;
        anchorPpq = start;
        anchorBpm = *bpm;
    }

    // Ticks are timed on a steady timeline (anchor + musical distance), not on when the host happens to
    // call us: hosts that render ahead (Logic's non-live tracks) call in bursts, and the ticks still go out
    // evenly spaced. MidiOutput's thread holds them until their time.
    const double msPerPpq = 60000.0 / *bpm;
    clockBlock.clear();
    for (; nextTickPpq < end; nextTickPpq += tick)
    {
        const double atMs = anchorMs + (nextTickPpq - anchorPpq) * msPerPpq;
        clockBlock.addEvent (juce::MidiMessage::midiClock(),
                             juce::jmax (0, (int) ((atMs - now) * 0.001 * getSampleRate())));
    }
    if (clockBlock.isEmpty())
        return;

    const juce::SpinLock::ScopedLockType lock (portLock);
    if (testSink != nullptr)
    {
        for (const auto meta : clockBlock)
            testSink (meta.getMessage());
    }
    else if (midiOut != nullptr)
        midiOut->sendBlockOfMessages (clockBlock, now, getSampleRate());
}

void BassstationProcessor::hiResTimerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const int rx = rxChannelCached.load();

    if (resyncRequested.exchange (false))
        markAllSent();

    if (! isOutputOpen())
        return;

    if (sendAllRequested.exchange (false))
    {
        unitProgramUnknown = false;   // the plugin imposes its whole sound
        soundKnown = true;
        lastProgramSent = -1;
        for (auto& v : lastSent)
            v = -1;
        dumpRequested = true;
        resendControllers = true;
    }

    if (auditionRequested.exchange (false))
    {
        if (auditionNoteOn >= 0)
            send (juce::MidiMessage::noteOff (rx, auditionNoteOn));
        send (juce::MidiMessage::noteOn (rx, auditionNote, (juce::uint8) 100));
        auditionNoteOn = auditionNote;
        auditionOffAtMs = now + auditionMs;
    }
    else if (auditionNoteOn >= 0 && now >= auditionOffAtMs)
    {
        send (juce::MidiMessage::noteOff (rx, auditionNoteOn));
        auditionNoteOn = -1;
    }

    // A plain program change does not resend the controllers: the unit loads its stored program.
    // SEND TO UNIT and total recall resend everything after it.
    const int program = juce::roundToInt (apvts.getRawParameterValue (ParamIDs::program)->load());
    if (program != lastProgramSent.load() && pendingIncomingProgram.load() < 0)
    {
        if (! dumpRequested.load())
            unitProgramUnknown = true;   // a plain program change: the unit now plays its stored program
        send (juce::MidiMessage::programChange (rx, program));
        lastProgramSent = program;
        holdOffUntilMs = now + programHoldOffMs;
    }

    if (now < holdOffUntilMs)
        return;

    // Parameters without a controller: the whole program goes to the edit buffer as one dump.
    bool locatedChanged = false;
    for (size_t i = 0; i < located.size() && ! locatedChanged; ++i)
        locatedChanged = locatedCc[i] < 0 && pendingIncomingLocated[i].load() == noPending
                      && juce::roundToInt (located[i].value->load()) != lastDumped[i].load();
    if (locatedChanged && ! dumpRequested.load() && unitProgramUnknown.load())
        locatedChanged = false;   // held until the unit's dump arrives (see unitProgramUnknown)
    if ((locatedChanged || dumpRequested.load()) && now >= nextDumpAtMs)
    {
        dumpRequested = false;
        const auto m = bs::sysex::encodeSingle (currentBody());
        send (juce::MidiMessage (m.data(), (int) m.size()));
        ++dumpsSent;
        for (size_t i = 0; i < located.size(); ++i)
        {
            const int v = juce::roundToInt (located[i].value->load());
            lastDumped[i] = v;
            if (locatedCc[i] >= 0 && ! resendControllers)
                lastSent[(size_t) locatedCc[i]] = v;   // the dump carries the controllers too
        }
        resendControllers = false;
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

void BassstationProcessor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (m.isSysEx())
    {
        // Universal SysEx (7E, 7F) never comes from the unit's panel: hosts send it, a THRU loop brings it back.
        const auto* data = m.getSysExData();
        if (m.getSysExDataSize() > 0 && (data[0] == 0x7e || data[0] == 0x7f))
            return;
        {
            const juce::ScopedLock sl (sysexLock);
            sysexLog.append (m.getRawData(), (size_t) m.getRawDataSize());
            ++sysexReceived;
        }
        midiInActivity = true;
        bs::sysex::Body b;
        if (bs::sysex::decodeSingle (m.getRawData(), (size_t) m.getRawDataSize(), b))
            applyDump (b);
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
            if (cc >= 108 && cc <= 112) lastIncomingEnvelope = 1;
            if (cc >= 114 && cc <= 118) lastIncomingEnvelope = 2;
        }
    }
    else if (m.isProgramChange() && m.getProgramChangeNumber() < bs::numPrograms)
    {
        unitProgramUnknown = true;
        lastProgramSent = m.getProgramChangeNumber();
        pendingIncomingProgram = m.getProgramChangeNumber();
        midiInActivity = true;
    }
}

juce::MemoryBlock BassstationProcessor::takeReceivedSysex()
{
    const juce::ScopedLock sl (sysexLock);
    juce::MemoryBlock out;
    out.swapWith (sysexLog);
    sysexReceived = 0;
    return out;
}

void BassstationProcessor::timerCallback()
{
    // Values from the unit's knobs; the sender holds these controllers back until the parameter has them.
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

    for (size_t i = 0; i < located.size(); ++i)
    {
        const int v = pendingIncomingLocated[i].load();
        if (v == noPending)
            continue;
        if (auto* p = located[i].param)
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) v));
            p->endChangeGesture();
        }
        pendingIncomingLocated[i] = noPending;
    }
    if (bodyChanged.exchange (false))
        storeBodyInState();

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

void BassstationProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty (StateIDs::soundKnown, soundKnown.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void BassstationProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    const auto& s = apvts.state;
    rxChannelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::rxChannel, bs::defaultChannel));
    txChannelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::txChannel, bs::defaultTxChannel));

    bool known = (bool) s.getProperty (StateIDs::soundKnown, false);
    {
        juce::MemoryBlock hex;
        hex.loadFromHexString (s.getProperty (StateIDs::dumpBody).toString());
        if (hex.getSize() == (size_t) bs::sysex::bodyBytes)
        {
            const juce::SpinLock::ScopedLockType lock (bodyLock);
            std::memcpy (body.data(), hex.getData(), body.size());
            known = true;   // projects saved before soundKnown: a stored dump came from the unit
        }
    }
    soundKnown = known;

    openPortsFromState();
    // Only a real sound is recalled. A state with the default values (Logic hands one to a new instance)
    // must not overwrite the unit's edit buffer: the plugin waits for the unit's sound instead.
    if (known && (bool) s.getProperty (StateIDs::recallOnLoad, true))
    {
        requestSendAll();
    }
    else
    {
        unitProgramUnknown = true;
        resyncRequested = true;
    }
}

int BassstationProcessor::getCurrentProgram()
{
    return juce::roundToInt (apvts.getRawParameterValue (ParamIDs::program)->load());
}

void BassstationProcessor::setCurrentProgram (int program)
{
    if (auto* p = apvts.getParameter (ParamIDs::program); p != nullptr && juce::isPositiveAndBelow (program, bs::numPrograms))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) program));
        p->endChangeGesture();
    }
}

const juce::String BassstationProcessor::getProgramName (int program)
{
    if (juce::isPositiveAndBelow (program, bs::numFactoryPrograms))
        return bs::factoryProgramNames[program];
    const auto name = appProperties.getUserSettings()->getValue ("name" + twoDigits (program));
    return name.isNotEmpty() ? name : "User " + twoDigits (program);
}

void BassstationProcessor::changeProgramName (int program, const juce::String& name)
{
    if (program < bs::numFactoryPrograms || program >= bs::numPrograms)
        return;
    auto* settings = appProperties.getUserSettings();
    settings->setValue ("name" + twoDigits (program), name.trim().substring (0, 24));
    settings->saveIfNeeded();
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

juce::AudioProcessorEditor* BassstationProcessor::createEditor()
{
    return new BassstationEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BassstationProcessor();
}
