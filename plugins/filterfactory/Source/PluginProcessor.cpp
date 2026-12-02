#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int senderIntervalMs = 4;
constexpr int maxMessagesPerTick = 3;           // ~750 messages/s, below what a DIN cable carries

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
            if (d.name.containsIgnoreCase ("filter factory") || d.name.containsIgnoreCase ("filterfactory"))
                return d.identifier;
    return {};
}
} // namespace

FilterFactoryProcessor::FilterFactoryProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "FilterFactoryState", createLayout())
{
    indexByController.fill (-1);
    for (int i = 0; i < ff::numParams; ++i)
    {
        const auto& p = ff::params[i];
        values[(size_t) i] = apvts.getRawParameterValue (p.id);
        params[(size_t) i] = apvts.getParameter (p.id);
        jassert (indexByController[(size_t) p.cc] < 0);
        indexByController[(size_t) p.cc] = i;
        pendingIncoming[(size_t) i] = -1;
    }

    juce::PropertiesFile::Options options;
    options.applicationName = "FilterFactory Editor";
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
    s.setProperty (StateIDs::channel, settings->getIntValue (StateIDs::channel, ff::defaultChannel), nullptr);
    s.setProperty (StateIDs::recallOnLoad, true, nullptr);
    channelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::channel));

    markAllSent();
    openPortsFromState();

    juce::Timer::startTimerHz (30);
    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

FilterFactoryProcessor::~FilterFactoryProcessor()
{
    juce::HighResolutionTimer::stopTimer();
    juce::Timer::stopTimer();
    if (midiIn != nullptr)
        midiIn->stop();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiIn.reset();
    midiOut.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout FilterFactoryProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    for (const auto& p : ff::params)
    {
        const String name (p.name);
        switch (p.kind)
        {
            case ff::Kind::choice:
                layout.add (std::make_unique<AudioParameterChoice> (ParameterID { p.id, 1 }, name,
                                                                    StringArray::fromTokens (p.choices, "|", ""), p.defaultValue));
                break;
            case ff::Kind::toggle:
                layout.add (std::make_unique<AudioParameterBool> (ParameterID { p.id, 1 }, name, p.defaultValue != 0));
                break;
            case ff::Kind::knob:
                layout.add (std::make_unique<AudioParameterInt> (ParameterID { p.id, 1 }, name, 0, 127, p.defaultValue,
                    AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return String (v); })));
                break;
        }
    }
    return layout;
}

bool FilterFactoryProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

//==============================================================================
// MIDI ports

void FilterFactoryProcessor::setOutputPort (const juce::String& identifier)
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

void FilterFactoryProcessor::setInputPort (const juce::String& identifier)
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

bool FilterFactoryProcessor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }
bool FilterFactoryProcessor::isInputOpen() const { return midiIn != nullptr; }

// Plug-in validators (auval, pluginval) load the plug-in and move every parameter. With the hardware
// ports open that would send controllers to the unit, so under a validator no port is ever opened.
bool FilterFactoryProcessor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath)
                          .getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval");
}

void FilterFactoryProcessor::openPortsFromState()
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

void FilterFactoryProcessor::rememberPortsAsDefault()
{
    if (isHostedByValidator())
        return;
    auto* settings = appProperties.getUserSettings();
    for (auto* key : { StateIDs::outPort, StateIDs::outPortName, StateIDs::inPort, StateIDs::inPortName, StateIDs::channel })
        settings->setValue (key, apvts.state.getProperty (key));
    settings->saveIfNeeded();
}

void FilterFactoryProcessor::setChannel (int ch)
{
    ch = juce::jlimit (1, 16, ch);
    apvts.state.setProperty (StateIDs::channel, ch, nullptr);
    channelCached = ch;
    rememberPortsAsDefault();
}

void FilterFactoryProcessor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

void FilterFactoryProcessor::send (const juce::MidiMessage& m)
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

void FilterFactoryProcessor::requestSendAll() { sendAllRequested = true; }
void FilterFactoryProcessor::requestUnitState() { stateRequested = true; }
void FilterFactoryProcessor::tapTempo() { tapRequested = true; }
void FilterFactoryProcessor::setMomentary (bool filterBlock, bool held) { momentaryHeld[filterBlock ? 1 : 0] = held ? 1 : 0; }

void FilterFactoryProcessor::markAllSent()
{
    for (int i = 0; i < ff::numParams; ++i)
        lastSent[(size_t) i] = paramValue (i);
}

void FilterFactoryProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    // No audio: the unit is patched in through the audio interface.
    audio.clear();

    // Notes set the filter frequency on the unit (manual 4.1); everything goes out on its channel.
    const int ch = channelCached.load();
    for (const auto meta : midi)
    {
        auto m = meta.getMessage();
        if (m.getChannel() > 0)
            m.setChannel (ch);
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

void FilterFactoryProcessor::sendClock (const juce::AudioPlayHead::PositionInfo& pos, int numSamples)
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

    // The unit ignores Song Position: Start restarts its LFO in sync, Continue resumes.
    if (! clockWasPlaying || start < nextTickPpq - 2.0 * tick || start > nextTickPpq + 2.0 * tick)
    {
        if (clockWasPlaying)
            send (juce::MidiMessage::midiStop());
        nextTickPpq = std::ceil (start / tick - 1.0e-6) * tick;
        send (start < 1.0e-3 ? juce::MidiMessage::midiStart() : juce::MidiMessage::midiContinue());
        clockWasPlaying = true;
        anchorPpq = start;
        anchorMs = now;
        anchorBpm = *bpm;
    }
    else if (! juce::approximatelyEqual (anchorBpm, *bpm))
    {
        anchorMs += (start - anchorPpq) * 60000.0 / anchorBpm;
        anchorPpq = start;
        anchorBpm = *bpm;
    }

    // Ticks follow a steady timeline, not the host's (possibly bursty) block calls.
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

void FilterFactoryProcessor::hiResTimerCallback()
{
    const int ch = channelCached.load();

    if (resyncRequested.exchange (false))
        markAllSent();

    if (! isOutputOpen())
        return;

    if (sendAllRequested.exchange (false))
    {
        soundKnown = true;
        for (auto& v : lastSent)
            v = -1;
    }

    if (stateRequested.exchange (false))
        send (juce::MidiMessage::controllerEvent (ch, ff::ccDumpRequest, 127));
    if (tapRequested.exchange (false))
        send (juce::MidiMessage::controllerEvent (ch, ff::ccTapTempo, 127));

    for (int block = 0; block < 2; ++block)
    {
        const int held = momentaryHeld[block].exchange (-1);
        if (held < 0)
            continue;
        const int i = ff::findParam (block == 1 ? "filterEngage" : "buzzEngage");
        const auto& p = ff::params[i];
        const int engaged = paramValue (i);
        send (juce::MidiMessage::controllerEvent (ch, p.cc, ff::toController (p, held != 0 ? 1 - engaged : engaged)));
        lastSent[(size_t) i] = engaged;
    }

    int budget = maxMessagesPerTick;
    for (int i = 0; i < ff::numParams && budget > 0; ++i)
    {
        if (pendingIncoming[(size_t) i].load() >= 0)
            continue;   // a value from the unit is on its way to the parameter: do not echo it
        const int v = paramValue (i);
        if (v == lastSent[(size_t) i].load())
            continue;
        const auto& p = ff::params[i];
        send (juce::MidiMessage::controllerEvent (ch, p.cc, ff::toController (p, v)));
        lastSent[(size_t) i] = v;
        --budget;
    }
}

void FilterFactoryProcessor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (! m.isController() || m.getChannel() != channelCached.load())
        return;

    const int cc = m.getControllerNumber();
    const int i = indexByController[(size_t) cc];
    if (i < 0)
        return;

    const int v = ff::fromController (ff::params[i], m.getControllerValue());
    lastSent[(size_t) i] = v;
    pendingIncoming[(size_t) i] = v;
    soundKnown = true;
    ++controllersReceived;
    lastReceivedMs = juce::Time::getMillisecondCounterHiRes();
    midiInActivity = true;
}

void FilterFactoryProcessor::timerCallback()
{
    // Values from the unit; the sender holds these parameters back until they have them.
    for (int i = 0; i < ff::numParams; ++i)
    {
        const int v = pendingIncoming[(size_t) i].load();
        if (v < 0)
            continue;
        if (auto* p = params[(size_t) i])
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) v));
            p->endChangeGesture();
        }
        pendingIncoming[(size_t) i] = -1;
    }
}

void FilterFactoryProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty (StateIDs::soundKnown, soundKnown.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void FilterFactoryProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    const auto& s = apvts.state;
    channelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::channel, ff::defaultChannel));
    const bool known = (bool) s.getProperty (StateIDs::soundKnown, false);
    soundKnown = known;

    openPortsFromState();
    // Only a real setting is recalled. A state with the default values (Logic hands one to a new instance)
    // must not change the unit: the plugin waits for the unit's state (GET) or SEND TO UNIT instead.
    if (known && (bool) s.getProperty (StateIDs::recallOnLoad, true))
        requestSendAll();
    else
        resyncRequested = true;
}

void FilterFactoryProcessor::setCurrentProgram (int index)
{
    // Hosts may set the current program again while restoring a project: only a change applies a preset.
    if (juce::isPositiveAndBelow (index, ff::numPresets) && index != currentPreset)
        applyPreset (index);
}

const juce::String FilterFactoryProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, ff::numPresets) ? juce::String (ff::presets[index].name) : juce::String();
}

void FilterFactoryProcessor::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, ff::numPresets))
        return;
    currentPreset = index;
    for (int i = 0; i < ff::numParams; ++i)
        if (auto* p = params[(size_t) i])
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) ff::presets[index].values[i]));
            p->endChangeGesture();
        }
    requestSendAll();
}

juce::AudioProcessorEditor* FilterFactoryProcessor::createEditor()
{
    return new FilterFactoryEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FilterFactoryProcessor();
}
