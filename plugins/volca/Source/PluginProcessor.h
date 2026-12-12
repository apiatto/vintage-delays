#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include "VolcaMap.h"

// Editor state saved with the project that is not a host parameter.
namespace StateIDs
{
inline constexpr const char* outPort      = "outPort";
inline constexpr const char* outPortName  = "outPortName";
inline constexpr const char* channel      = "channel";
inline constexpr const char* recallOnLoad = "recallOnLoad";
inline constexpr const char* soundKnown   = "soundKnown";    // the saved sound was sent to the unit at least once
inline constexpr const char* clockOut     = "clockOut";      // send MIDI clock from the host tempo
inline constexpr const char* notesThru    = "notesThru";     // the track's notes go to the volca
inline constexpr const char* presetName   = "presetName";
} // namespace StateIDs

// Hardware editor for a Korg volca bass or volca keys, built like the Filter Factory editor: an instrument
// with a silent output that opens the MIDI output port itself. The volcas only receive, so the plug-in is the
// sound memory they lack: every parameter the unit takes as a controller is a host parameter (automatable,
// saved with the project) and goes out as that controller. Panel-only controls are kept as parameters too,
// never sent, so a preset also says how to set the knobs that MIDI cannot reach.
class VolcaProcessor : public juce::AudioProcessor,
                       private juce::HighResolutionTimer
{
public:
    VolcaProcessor();
    ~VolcaProcessor() override;

    void prepareToPlay (double, int) override { clockWasPlaying = false; clockBlock.ensureSize (256); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // Factory presets, offered to the host as programs.
    int getNumPrograms() override { return volca::numPresets; }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    // Presets (message thread). Applying one sets every parameter and sends the whole sound.
    void applyPreset (int factoryIndex);
    void applyValues (const juce::String& name, const std::array<int, volca::numParams>& values);
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File&);
    static juce::File userPresetFolder();
    juce::Array<juce::File> userPresets() const;
    juce::String getPresetName() const { return apvts.state.getProperty (StateIDs::presetName).toString(); }

    // Knobs and switches that MIDI cannot set, with their stored positions ("CUTOFF ore 11 · PEAK ore 3").
    juce::String panelReminder() const;

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // MIDI output port (message thread). An empty identifier closes it.
    void setOutputPort (const juce::String& identifier);
    bool isOutputOpen() const;

    int getChannel() const { return channelCached.load(); }
    void setChannel (int);

    void requestSendAll();   // every controller: the plug-in's sound replaces the unit's

    int paramValue (int index) const { return juce::roundToInt (values[(size_t) index]->load()); }

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<bool> soundKnown { false };   // the unit has this sound (sent to it)
    std::atomic<bool> midiOutActivity { false };
    std::atomic<int> sendAllCount { 0 };

    // For tests.
    void stopSenderThreadForTest() { juce::HighResolutionTimer::stopTimer(); }
    void runSenderTick() { hiResTimerCallback(); }
    void setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void hiResTimerCallback() override;
    void sendClock (const juce::AudioPlayHead::PositionInfo&, int numSamples);
    bool clockWasPlaying = false;
    double nextTickPpq = 0.0, anchorPpq = 0.0, anchorMs = 0.0, anchorBpm = 120.0;
    juce::MidiBuffer clockBlock;
    void send (const juce::MidiMessage&);
    void markAllSent();
    static bool isHostedByValidator();
    void openPortFromState();
    void rememberPortAsDefault();
    void setParamValue (int index, int value);

    std::array<std::atomic<float>*, volca::numParams> values {};
    std::array<juce::RangedAudioParameter*, volca::numParams> params {};
    std::array<std::atomic<int>, volca::numParams> lastSent;   // parameter values; -1 = send

    std::atomic<bool> sendAllRequested { false }, resyncRequested { false };
    std::atomic<int> channelCached { volca::defaultChannel };

    juce::SpinLock portLock;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::function<void (const juce::MidiMessage&)> testSink;

    juce::ApplicationProperties appProperties;
    int currentPreset = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VolcaProcessor)
};
