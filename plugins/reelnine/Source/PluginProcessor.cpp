#include "PluginProcessor.h"
#include "PluginEditor.h"

ReelNineProcessor::ReelNineProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", isMono ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", isMono ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ReelNineState", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout ReelNineProcessor::createLayout()
{
    using namespace juce;
    using APF = AudioParameterFloat;

    // Shown like the 0-10 scale printed around the knobs.
    auto dial = [] (float v, int) { return String (v * 10.0f, 1); };
    auto gainDb = [] (double gain)
    {
        if (gain <= 0.000001) return String ("-inf dB");
        const double db = 20.0 * std::log10 (gain);
        return (db > 0.05 ? "+" : "") + String (db, 1) + " dB";
    };

    AudioProcessorValueTreeState::ParameterLayout layout;
    const NormalisableRange<float> unit (0.0f, 1.0f);

    // Input gain is (2 * Input)^2, output gain is 2 * Output, as in the original.
    layout.add (std::make_unique<APF> (ParameterID { ParamIDs::input, 1 }, "Input", unit, 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([gainDb] (float v, int) { return gainDb (std::pow (v * 2.0, 2.0)); })));
    layout.add (std::make_unique<APF> (ParameterID { ParamIDs::tilt, 1 }, "Tilt", unit, 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction (dial)));
    layout.add (std::make_unique<APF> (ParameterID { ParamIDs::shape, 1 }, "Shape", unit, 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction (dial)));
    layout.add (std::make_unique<APF> (ParameterID { ParamIDs::flutter, 1 }, "Flutter", unit, 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction (dial)));
    layout.add (std::make_unique<APF> (ParameterID { ParamIDs::flutterSpeed, 1 }, "Flutter Speed", unit, 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction (dial)));
    layout.add (std::make_unique<APF> (ParameterID { ParamIDs::bias, 1 }, "Bias", unit, 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            const float b = v * 2.0f - 1.0f; // the original's bias, -1 (under) .. +1 (over)
            if (std::abs (b) <= 0.0005f) return String ("0.00");
            return (b > 0 ? "+" : "") + String (b, 2);
        })));
    layout.add (std::make_unique<APF> (ParameterID { ParamIDs::headBump, 1 }, "Head Bump", unit, 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction (dial)));

    NormalisableRange<float> freqRange (25.0f, 200.0f,
        [] (float lo, float hi, float n) { return lo * std::pow (hi / lo, n); },
        [] (float lo, float hi, float v) { return std::log (v / lo) / std::log (hi / lo); });
    layout.add (std::make_unique<APF> (ParameterID { ParamIDs::headFreq, 1 }, "Head Freq", freqRange, 50.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " Hz"; })));

    layout.add (std::make_unique<APF> (ParameterID { ParamIDs::output, 1 }, "Output", unit, 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([gainDb] (float v, int) { return gainDb (v * 2.0); })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::source, 1 }, "Monitor Source", false,
        AudioParameterBoolAttributes().withStringFromValueFunction ([] (bool b, int) { return b ? String ("Source") : String ("Tape"); })));

    if (isMono)
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::monoOriginal, 1 }, "Original Mono Input Gain", false));

    return layout;
}

reelnine::Params ReelNineProcessor::readParams() const
{
    auto get = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    reelnine::Params p;
    p.input = get (ParamIDs::input);
    p.tilt = get (ParamIDs::tilt);
    p.shape = get (ParamIDs::shape);
    p.flutter = get (ParamIDs::flutter);
    p.flutterSpeed = get (ParamIDs::flutterSpeed);
    p.bias = get (ParamIDs::bias);
    p.headBump = get (ParamIDs::headBump);
    p.headFreq = get (ParamIDs::headFreq);
    p.output = get (ParamIDs::output);
    return p;
}

void ReelNineProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    stereo.prepare (sampleRate);
    for (auto& m : mono)
        m.prepare (sampleRate);
    setLatencySamples (reelnine::latencySamples (sampleRate));

    dry.setSize (maxChannels, samplesPerBlock);
    wet.setSize (maxChannels, samplesPerBlock);
    std::fill (std::begin (dryHistory), std::end (dryHistory), 0.0f);
    tapeGain.reset (sampleRate, 0.015);
    tapeGain.setCurrentAndTargetValue (*apvts.getRawParameterValue (ParamIDs::source) > 0.5f ? 0.0f : 1.0f);
}

bool ReelNineProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (isMono) // one tape track per channel
        return in == out && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    return out == juce::AudioChannelSet::stereo()
        && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void ReelNineProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = juce::jmin (getTotalNumOutputChannels(), maxChannels);
    if (n == 0 || numOut == 0)
        return;

    if (dry.getNumSamples() < n)
    {
        dry.setSize (maxChannels, n, false, false, true);
        wet.setSize (maxChannels, n, false, false, true);
    }

    // Input per output channel (a mono input feeds both sides of the stereo plugin).
    for (int ch = 0; ch < numOut; ++ch)
    {
        if (numIn > 0) dry.copyFrom (ch, 0, buffer, juce::jmin (ch, numIn - 1), 0, n);
        else           dry.clear (ch, 0, n);
    }

    const auto params = readParams();
    bool clipped = false;
    if (isMono)
    {
        const bool original = *apvts.getRawParameterValue (ParamIDs::monoOriginal) > 0.5f;
        for (int ch = 0; ch < numOut; ++ch)
        {
            mono[ch].doubleInputGain = original;
            mono[ch].process (dry.getReadPointer (ch), wet.getWritePointer (ch), n, params);
            clipped = mono[ch].takeClipFlag() || clipped;
        }
    }
    else
    {
        stereo.process (dry.getReadPointer (0), dry.getReadPointer (1), wet.getWritePointer (0), wet.getWritePointer (1), n, params);
        clipped = stereo.takeClipFlag();
    }
    if (clipped)
        clipFlag.store (true);

    // SOURCE/TAPE monitor with a short crossfade; the dry signal is delayed by the one-sample latency.
    tapeGain.setTargetValue (*apvts.getRawParameterValue (ParamIDs::source) > 0.5f ? 0.0f : 1.0f);
    const bool fading = tapeGain.isSmoothing();
    const float startGain = tapeGain.getCurrentValue();
    for (int ch = 0; ch < numOut; ++ch)
    {
        const float* d = dry.getReadPointer (ch);
        const float* w = wet.getReadPointer (ch);
        float* out = buffer.getWritePointer (ch);
        float prev = dryHistory[ch];
        if (! fading && startGain >= 1.0f)
        {
            std::copy (w, w + n, out);
        }
        else
        {
            juce::SmoothedValue<float> g = tapeGain; // same ramp for every channel
            for (int i = 0; i < n; ++i)
            {
                const float t = fading ? g.getNextValue() : startGain;
                out[i] = w[i] * t + prev * (1.0f - t);
                prev = d[i];
            }
        }
        dryHistory[ch] = d[n - 1];
    }
    if (fading)
        tapeGain.skip (n);
}

void ReelNineProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void ReelNineProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* ReelNineProcessor::createEditor()
{
    return new ReelNineEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ReelNineProcessor();
}
