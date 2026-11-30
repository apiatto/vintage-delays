#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "ToTape9Engine.h"

// The same sources build two plugins: Reel Nine (stereo, ToTape9) and Reel Nine Mono
// (ToTape9Mono, one independent tape track per channel). REELNINE_MONO selects the second.
#ifndef REELNINE_MONO
 #define REELNINE_MONO 0
#endif

namespace ParamIDs
{
inline constexpr const char* input        = "input";
inline constexpr const char* tilt         = "tilt";
inline constexpr const char* shape        = "shape";
inline constexpr const char* flutter      = "flutter";
inline constexpr const char* flutterSpeed = "flutterSpeed";
inline constexpr const char* bias         = "bias";
inline constexpr const char* headBump     = "headBump";
inline constexpr const char* headFreq     = "headFreq";
inline constexpr const char* output       = "output";
inline constexpr const char* source       = "source";        // monitor SOURCE (dry) instead of TAPE
inline constexpr const char* monoOriginal = "monoOriginalGain"; // mono only: original doubled input gain
} // namespace ParamIDs

class ReelNineProcessor : public juce::AudioProcessor
{
public:
    static constexpr bool isMono = REELNINE_MONO != 0;

    ReelNineProcessor();
    ~ReelNineProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // Set by the audio thread when the output clipper engaged; the editor reads and clears it.
    std::atomic<bool> clipFlag { false };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    reelnine::Params readParams() const;

    static constexpr int maxChannels = 2;
    reelnine::StereoEngine stereo;
    reelnine::MonoEngine mono[maxChannels];

    // SOURCE/TAPE monitor: the dry path is delayed by the engine latency and the switch crossfades.
    juce::AudioBuffer<float> dry, wet;
    float dryHistory[maxChannels] {};
    juce::SmoothedValue<float> tapeGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReelNineProcessor)
};
