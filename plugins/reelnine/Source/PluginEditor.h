#pragma once

#include "PluginProcessor.h"

// Look of the panel: a 1970s four-track deck's electronics section. Matte black knobs with a fluted
// skirt, a flat cap and an orange-red pointer insert; black rectangular keys. Drawn in code.
class ReelNineLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ReelNineLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override {}
};

// The panel in fixed design coordinates; the editor scales it.
class ReelNinePanel : public juce::Component,
                      private juce::Timer,
                      private juce::AudioProcessorValueTreeState::Listener
{
public:
    static constexpr int designWidth = 1100;
    static constexpr int designHeight = 266;

    explicit ReelNinePanel (ReelNineProcessor&);
    ~ReelNinePanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        juce::String paramId, caption;
    };

    void setupKnob (Knob&, const char* paramId, const char* caption);
    void timerCallback() override;
    void parameterChanged (const juce::String& id, float value) override;
    void updateKeys();

    void drawScale (juce::Graphics&, const Knob&) const;
    void drawScrew (juce::Graphics&, juce::Point<float>) const;
    void drawWood (juce::Graphics&, juce::Rectangle<float>) const;
    void drawBadge (juce::Graphics&, juce::Rectangle<float>) const;

    ReelNineProcessor& proc;
    ReelNineLookAndFeel lnf;

    Knob input, tilt, shape, flutter, speed, bias, bump, freq, output;
    std::array<Knob*, 9> knobs { &input, &tilt, &shape, &flutter, &speed, &bias, &bump, &freq, &output };

    juce::TextButton sourceKey, tapeKey;
    bool clipLit = false;
    int clipHold = 0;

    struct Section { juce::String title; float x0, x1; };
    std::vector<Section> sections;
    juce::Rectangle<float> clipLed;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReelNinePanel)
};

class ReelNineEditor : public juce::AudioProcessorEditor
{
public:
    explicit ReelNineEditor (ReelNineProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    ReelNinePanel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReelNineEditor)
};
