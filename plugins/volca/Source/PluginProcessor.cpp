#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int senderIntervalMs = 4;
constexpr int maxMessagesPerTick = 2;   // ~500 messages/s, well below a DIN cable through a MIDI THRU

juce::String findDevice (const juce::Array<juce::MidiDeviceInfo>& devices, const juce::String& id, const juce::String& name)
{
    for (const auto& d : devices)
        if (id.isNotEmpty() && d.identifier == id)
            return d.identifier;
    for (const auto& d : devices)
        if (name.isNotEmpty() && d.name == name)
            return d.identifier;
    // Nothing chosen yet: the port the unit hangs off (exact name first), then any port named after the volca.
    if (id.isEmpty() && name.isEmpty())
    {
        for (const auto& d : devices)
            if (d.name == volca::defaultPortName)
                return d.identifier;
        for (const auto& d : devices)
            if (d.name.containsIgnoreCase (volca::modelName))
                return d.identifier;
    }
    return {};
}

const char* settingsName()
{
   #if VOLCA_KEYS
    return "Volca Keys Editor";
   #else
    return "Volca Bass Editor";
   #endif
}
} // namespace

VolcaProcessor::VolcaProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "VolcaState", createLayout())
{
    for (int i = 0; i < volca::numParams; ++i)
    {
        values[(size_t) i] = apvts.getRawParameterValue (volca::params[i].id);
        params[(size_t) i] = apvts.getParameter (volca::params[i].id);
    }

    juce::PropertiesFile::Options options;
    options.applicationName = settingsName();
    options.folderName = "Slopebox Audio";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);

    auto& s = apvts.state;
    auto* settings = appProperties.getUserSettings();
    s.setProperty (StateIDs::outPort, settings->getValue (StateIDs::outPort), nullptr);
    s.setProperty (StateIDs::outPortName, settings->getValue (StateIDs::outPortName), nullptr);
    s.setProperty (StateIDs::channel, settings->getIntValue (StateIDs::channel, volca::defaultChannel), nullptr);
    s.setProperty (StateIDs::recallOnLoad, true, nullptr);
    s.setProperty (StateIDs::notesThru, true, nullptr);
    s.setProperty (StateIDs::presetName, "Init", nullptr);
    channelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::channel));

    markAllSent();
    openPortFromState();

    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

VolcaProcessor::~VolcaProcessor()
{
    juce::HighResolutionTimer::stopTimer();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiOut.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout VolcaProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    for (const auto& p : volca::params)
    {
        const String name (p.name);
        switch (p.kind)
        {
            case volca::Kind::choice:
                layout.add (std::make_unique<AudioParameterChoice> (ParameterID { p.id, 1 }, name,
                                                                    StringArray::fromTokens (p.choices, "|", ""), p.defaultValue));
                break;
            case volca::Kind::toggle:
                layout.add (std::make_unique<AudioParameterBool> (ParameterID { p.id, 1 }, name, p.defaultValue != 0));
                break;
            case volca::Kind::bipolar:
                layout.add (std::make_unique<AudioParameterInt> (ParameterID { p.id, 1 }, name, 0, 127, p.defaultValue,
                    AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int)
                    {
                        const int d = v - 64;
                        return d > 0 ? "+" + String (d) : String (d);
                    })));
                break;
            case volca::Kind::knob:
                layout.add (std::make_unique<AudioParameterInt> (ParameterID { p.id, 1 }, name, 0, 127, p.defaultValue,
                    AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return String (v); })));
                break;
        }
    }
    return layout;
}

bool VolcaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

//==============================================================================
// MIDI port

void VolcaProcessor::setOutputPort (const juce::String& identifier)
{
    std::unique_ptr<juce::MidiOutput> port;
    juce::String name;
    if (identifier.isNotEmpty())
    {
        port = juce::MidiOutput::openDevice (identifier);
        if (port != nullptr)
        {
            name = port->getName();
            port->startBackgroundThread();   // timed notes and clock (sendBlockOfMessages)
        }
    }
    {
        const juce::SpinLock::ScopedLockType lock (portLock);
        std::swap (midiOut, port);
    }
    apvts.state.setProperty (StateIDs::outPort, identifier, nullptr);
    apvts.state.setProperty (StateIDs::outPortName, name, nullptr);
    rememberPortAsDefault();
}

bool VolcaProcessor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }

// Plug-in validators (auval, pluginval) load the plug-in and move every parameter. With the port open
// that would send controllers to the unit, so under a validator no port is ever opened.
bool VolcaProcessor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval");
}

void VolcaProcessor::openPortFromState()
{
    if (isHostedByValidator())
        return;
    const auto& s = apvts.state;
    const auto savedName = s.getProperty (StateIDs::outPortName);
    const auto out = findDevice (juce::MidiOutput::getAvailableDevices(),
                                 s.getProperty (StateIDs::outPort).toString(), savedName.toString());
    setOutputPort (out);
    if (out.isEmpty())
        apvts.state.setProperty (StateIDs::outPortName, savedName, nullptr);
}

void VolcaProcessor::rememberPortAsDefault()
{
    if (isHostedByValidator())
        return;
    auto* settings = appProperties.getUserSettings();
    for (auto* key : { StateIDs::outPort, StateIDs::outPortName, StateIDs::channel })
        settings->setValue (key, apvts.state.getProperty (key));
    settings->saveIfNeeded();
}

void VolcaProcessor::setChannel (int ch)
{
    ch = juce::jlimit (1, 16, ch);
    apvts.state.setProperty (StateIDs::channel, ch, nullptr);
    channelCached = ch;
    rememberPortAsDefault();
}

void VolcaProcessor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

void VolcaProcessor::send (const juce::MidiMessage& m)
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

void VolcaProcessor::requestSendAll() { sendAllRequested = true; }

void VolcaProcessor::markAllSent()
{
    for (int i = 0; i < volca::numParams; ++i)
        lastSent[(size_t) i] = paramValue (i);
}

void VolcaProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    // No audio: the volca is patched in through the audio interface.
    audio.clear();

    // The track's notes, pitch bend and controllers go to the volca on its channel, at their place in the block.
    if ((bool) apvts.state.getProperty (StateIDs::notesThru, true) && ! midi.isEmpty() && isOutputOpen())
    {
        const int ch = channelCached.load();
        juce::MidiBuffer out;
        for (const auto meta : midi)
        {
            auto m = meta.getMessage();
            if (m.getChannel() <= 0)
                continue;   // SysEx and system messages are not for the volca
            m.setChannel (ch);
            out.addEvent (m, meta.samplePosition);
        }
        const juce::SpinLock::ScopedLockType lock (portLock);
        if (testSink != nullptr)
        {
            for (const auto meta : out)
                testSink (meta.getMessage());
        }
        else if (midiOut != nullptr && ! out.isEmpty())
        {
            midiOut->sendBlockOfMessages (out, juce::Time::getMillisecondCounterHiRes(), getSampleRate());
            midiOutActivity = true;
        }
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

void VolcaProcessor::sendClock (const juce::AudioPlayHead::PositionInfo& pos, int numSamples)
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

    // The volcas take Song Position, so a jump is a Song Position followed by Continue.
    if (! clockWasPlaying || start < nextTickPpq - 2.0 * tick || start > nextTickPpq + 2.0 * tick)
    {
        if (clockWasPlaying)
            send (juce::MidiMessage::midiStop());
        nextTickPpq = std::ceil (start / tick - 1.0e-6) * tick;
        if (start < 1.0e-3)
            send (juce::MidiMessage::midiStart());
        else
        {
            send (juce::MidiMessage::songPositionPointer (juce::roundToInt (std::floor (nextTickPpq * 4.0 + 1.0e-6))));
            send (juce::MidiMessage::midiContinue());
        }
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

    const double msPerPpq = 60000.0 / *bpm;
    clockBlock.clear();
    for (; nextTickPpq < end; nextTickPpq += tick)
    {
        const double atMs = anchorMs + (nextTickPpq - anchorPpq) * msPerPpq;
        clockBlock.addEvent (juce::MidiMessage::midiClock(), juce::jmax (0, (int) ((atMs - now) * 0.001 * getSampleRate())));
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

void VolcaProcessor::hiResTimerCallback()
{
    if (resyncRequested.exchange (false))
        markAllSent();

    if (! isOutputOpen())
        return;

    if (sendAllRequested.exchange (false))
    {
        for (auto& v : lastSent)
            v = -1;
        ++sendAllCount;
    }

    const int ch = channelCached.load();
    int budget = maxMessagesPerTick;
    for (int i = 0; i < volca::numParams && budget > 0; ++i)
    {
        const auto& p = volca::params[i];
        if (p.cc < 0)
            continue;   // panel only: the volca has no controller for it
        const int v = paramValue (i);
        if (v == lastSent[(size_t) i].load())
            continue;
        send (juce::MidiMessage::controllerEvent (ch, p.cc, volca::toController (p, v)));
        lastSent[(size_t) i] = v;
        soundKnown = true;
        --budget;
    }
}

//==============================================================================
// Presets

void VolcaProcessor::setParamValue (int index, int value)
{
    if (auto* p = params[(size_t) index])
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
        p->endChangeGesture();
    }
}

void VolcaProcessor::applyValues (const juce::String& name, const std::array<int, volca::numParams>& v)
{
    for (int i = 0; i < volca::numParams; ++i)
        setParamValue (i, v[(size_t) i]);
    apvts.state.setProperty (StateIDs::presetName, name, nullptr);
    requestSendAll();
}

void VolcaProcessor::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, volca::numPresets))
        return;
    currentPreset = index;
    std::array<int, volca::numParams> v {};
    for (int i = 0; i < volca::numParams; ++i)
        v[(size_t) i] = volca::presets[index].values[i];
    applyValues (volca::presets[index].name, v);
}

void VolcaProcessor::setCurrentProgram (int index)
{
    // Hosts may set the current program again while restoring a project: only a change applies a preset.
    if (juce::isPositiveAndBelow (index, volca::numPresets) && index != currentPreset)
        applyPreset (index);
}

const juce::String VolcaProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, volca::numPresets) ? juce::String (volca::presets[index].name) : juce::String();
}

juce::File VolcaProcessor::userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("Volca Editor").getChildFile (VOLCA_KEYS ? "Keys" : "Bass");
}

juce::Array<juce::File> VolcaProcessor::userPresets() const
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.volca");
    files.sort();
    return files;
}

bool VolcaProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty())
        return false;
    juce::XmlElement xml ("VolcaPreset");
    xml.setAttribute ("model", volca::modelName);
    xml.setAttribute ("name", rawName.trim());
    for (int i = 0; i < volca::numParams; ++i)
        xml.setAttribute (volca::params[i].id, paramValue (i));
    const auto folder = userPresetFolder();
    folder.createDirectory();
    if (! xml.writeTo (folder.getChildFile (name + ".volca")))
        return false;
    apvts.state.setProperty (StateIDs::presetName, rawName.trim(), nullptr);
    return true;
}

bool VolcaProcessor::loadUserPreset (const juce::File& file)
{
    const auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("VolcaPreset") || xml->getStringAttribute ("model") != volca::modelName)
        return false;
    std::array<int, volca::numParams> v {};
    for (int i = 0; i < volca::numParams; ++i)
        v[(size_t) i] = xml->getIntAttribute (volca::params[i].id, paramValue (i));
    applyValues (xml->getStringAttribute ("name", file.getFileNameWithoutExtension()), v);
    return true;
}

juce::String VolcaProcessor::panelReminder() const
{
    juce::StringArray parts;
    for (int i = 0; i < volca::numParams; ++i)
    {
        const auto& p = volca::params[i];
        if (p.cc >= 0)
            continue;
        const int v = paramValue (i);
        juce::String name (p.label);
        if (juce::String (p.id).startsWith ("wave"))
            name = "VCO" + name;
        else if (juce::String (p.id).startsWith ("lfo"))
            name = "LFO " + name;
        if (p.kind == volca::Kind::knob)
        {
            // 0-127 over the knob's travel, 7 to 5 o'clock.
            int hour = juce::roundToInt (7.0 + 10.0 * v / 127.0);
            if (hour > 12) hour -= 12;
            parts.add (name + " ore " + juce::String (hour));
        }
        else if (p.kind == volca::Kind::choice)
            parts.add (name + " " + juce::StringArray::fromTokens (p.choices, "|", "")[v]);
        else
            parts.add (name + (v != 0 ? " ON" : " OFF"));
    }
    return parts.joinIntoString (juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")));
}

//==============================================================================

void VolcaProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty (StateIDs::soundKnown, soundKnown.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void VolcaProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    const auto& s = apvts.state;
    channelCached = juce::jlimit (1, 16, (int) s.getProperty (StateIDs::channel, volca::defaultChannel));
    const bool known = (bool) s.getProperty (StateIDs::soundKnown, false);
    soundKnown = known;

    openPortFromState();
    // Only a sound that was really played is recalled. A state with the default values (Logic hands one to a
    // new instance) must not change the unit: nothing goes out until a knob moves or SEND TO VOLCA.
    if (known && (bool) s.getProperty (StateIDs::recallOnLoad, true))
        requestSendAll();
    else
        resyncRequested = true;
}

juce::AudioProcessorEditor* VolcaProcessor::createEditor()
{
    return new VolcaEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VolcaProcessor();
}
