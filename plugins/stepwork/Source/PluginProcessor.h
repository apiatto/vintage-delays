// Stepwork SW-16: step sequencer for drum machines (MIDI effect). Plays the pattern in time with the
// host, and renders it as a .mid file that the editor drags into Logic.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "StepworkEngine.h"

namespace stepwork::ids
{
extern const juce::String kit, channel, scale, steps, swing, flam, accent, playMode, fillEvery, loudIsOne, exportBars;
}

class StepworkProcessor : public juce::AudioProcessor
{
public:
    StepworkProcessor();

    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Current settings from the parameters (any thread).
    stepwork::Settings currentSettings() const;

    // Renders the current slot to a temporary .mid file for dragging (message thread).
    juce::File writeMidiForDrag (int bars) const;
    juce::MidiFile renderCurrent (int bars) const;

    // Pattern bank as XML (for the SAVE/LOAD buttons and the plugin state).
    std::unique_ptr<juce::XmlElement> bankToXml() const;
    void bankFromXml (const juce::XmlElement&);

    juce::AudioProcessorValueTreeState params;
    stepwork::PatternStore store;

    std::atomic<int> currentSlot { 0 };
    std::atomic<int> editVariation { stepwork::varA };
    std::atomic<bool> internalRunning { false };

    // Read by the editor for the play head.
    std::atomic<int> playStep { -1 };
    std::atomic<int> playVariation { stepwork::varA };
    std::atomic<bool> hostPlaying { false };
    std::atomic<double> hostBpm { 120.0 };

    static constexpr int exportBarChoices[] = { 1, 2, 4, 8 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void flushNoteOffs (juce::MidiBuffer&, int sampleOffset);

    struct PendingOff { int note; int channel; double samplesLeft; };
    std::vector<PendingOff> pending;

    double sampleRate = 44100.0;
    double internalPpq = 0.0;
    double expectedPpq = -1.0;
    bool wasPlaying = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StepworkProcessor)
};
