#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include "FilterFactoryMap.h"

// Editor state saved with the project that is not a host parameter.
namespace StateIDs
{
inline constexpr const char* outPort      = "outPort";
inline constexpr const char* outPortName  = "outPortName";
inline constexpr const char* inPort       = "inPort";
inline constexpr const char* inPortName   = "inPortName";
inline constexpr const char* channel      = "channel";       // the unit sends and receives on one channel
inline constexpr const char* recallOnLoad = "recallOnLoad";
inline constexpr const char* soundKnown   = "soundKnown";    // the saved sound came from the unit or was sent to it
inline constexpr const char* clockOut     = "clockOut";      // send MIDI clock from the host tempo (LFO sync)
} // namespace StateIDs

// Hardware editor for the Electrix Filter Factory, built like the BassStation and DrumStation editors:
// an instrument with a silent output that opens the MIDI ports itself. Every panel control is a host
// parameter mapped to its controller, so Logic can automate it and the project remembers the whole setting
// (the unit itself has no memories). Controls moved on the unit come back as controllers and move the panel
// without echo. GET asks the unit for its state (CC 18). Notes played on the host track go to the unit,
// where they set the filter frequency.
class FilterFactoryProcessor : public juce::AudioProcessor,
                               private juce::Timer,
                               private juce::HighResolutionTimer,
                               private juce::MidiInputCallback
{
public:
    FilterFactoryProcessor();
    ~FilterFactoryProcessor() override;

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

    // The manual's artist presets, offered to the host as factory presets.
    int getNumPrograms() override { return ff::numPresets; }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}
    void applyPreset (int);   // message thread: sets every parameter and sends the whole setting

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // MIDI ports (message thread). An empty identifier closes the port.
    void setOutputPort (const juce::String& identifier);
    void setInputPort (const juce::String& identifier);
    bool isOutputOpen() const;
    bool isInputOpen() const;

    int getChannel() const { return channelCached.load(); }
    void setChannel (int);

    void requestSendAll();                       // every controller, the plugin's setting replaces the unit's
    void requestUnitState();                     // CC 18: the unit transmits all its controls
    void tapTempo();                             // CC 67
    // MOMENTARY buttons: while held, the block (buzz or filter) takes the opposite of its engage state.
    // Only the unit changes: the parameter keeps its value and is sent again on release.
    void setMomentary (bool filterBlock, bool held);

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<bool> soundKnown { false };      // the plugin's setting is the unit's (read from it or sent to it)
    std::atomic<int> controllersReceived { 0 };
    std::atomic<double> lastReceivedMs { 0.0 };
    std::atomic<bool> midiInActivity { false }, midiOutActivity { false };

    // For tests.
    void stopSenderThreadForTest() { juce::HighResolutionTimer::stopTimer(); }
    void runSenderTick() { hiResTimerCallback(); }
    void setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink);
    void receiveForTest (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }
    void applyIncomingForTest() { timerCallback(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void hiResTimerCallback() override;
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void sendClock (const juce::AudioPlayHead::PositionInfo&, int numSamples);
    bool clockWasPlaying = false;
    double nextTickPpq = 0.0, anchorPpq = 0.0, anchorMs = 0.0, anchorBpm = 120.0;
    juce::MidiBuffer clockBlock;
    void send (const juce::MidiMessage&);
    void markAllSent();
    static bool isHostedByValidator();
    void openPortsFromState();
    void rememberPortsAsDefault();
    int paramValue (int index) const { return juce::roundToInt (values[(size_t) index]->load()); }

    std::array<std::atomic<float>*, ff::numParams> values {};
    std::array<juce::RangedAudioParameter*, ff::numParams> params {};
    std::array<int, 128> indexByController {};
    std::array<std::atomic<int>, ff::numParams> lastSent, pendingIncoming;   // parameter values; -1 = none

    std::atomic<bool> sendAllRequested { false }, resyncRequested { false }, stateRequested { false }, tapRequested { false };
    std::atomic<int> momentaryHeld[2] { { -1 }, { -1 } };   // 1 pressed, 0 released, -1 nothing to send

    std::atomic<int> channelCached { ff::defaultChannel };

    juce::SpinLock portLock;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::unique_ptr<juce::MidiInput> midiIn;
    std::function<void (const juce::MidiMessage&)> testSink;

    juce::ApplicationProperties appProperties;
    int currentPreset = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FilterFactoryProcessor)
};
