#pragma once

#include "PluginProcessor.h"

// Front panel of the Electrix Filter Factory as on the unit: dark green panel with khaki-outlined sections
// (BUZZ, STEREO FILTER, LFO, GLOBAL), white knobs, grey push buttons with a red ring when lit, yellow LEDs,
// TAP TEMPO with a yellow ring, light aluminium rails. Drawn in code from photos of the unit; no bitmaps.
class PanelLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PanelLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
};

// Round push button of the panel. Small (34 px) or large (MOMENTARY, TAP TEMPO).
class PanelButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Style { small, large, tap };
    explicit PanelButton (Style s = Style::small) : style (s) {}

    void setLit (bool on) { if (on != lit) { lit = on; repaint(); } }
    std::function<void()> onPress, onRelease;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    Style style;
    bool lit = false, down = false;
};

// The panel in fixed design coordinates; the editor scales it.
class FilterFactoryPanel : public juce::Component,
                           private juce::Timer
{
public:
    static constexpr int designWidth = 1560;
    static constexpr int panelHeight = 352;
    static constexpr int stripHeight = 46;
    static constexpr int designHeight = panelHeight + stripHeight;

    explicit FilterFactoryPanel (FilterFactoryProcessor&);
    ~FilterFactoryPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        juce::String label;
        juce::StringArray scale;     // numbers around the knob, evenly spaced over the travel
        juce::Point<float> centre;
        float radius = 30.0f;
        int ticks = 11;
    };

    // A button lit by a toggle parameter, or one that steps through a choice parameter.
    struct Button
    {
        std::unique_ptr<PanelButton> button;
        std::unique_ptr<juce::ParameterAttachment> attachment;
        juce::RangedAudioParameter* param = nullptr;
        juce::Point<float> centre;
    };

    // An LED that shows one value of a choice parameter; clicking it selects that value.
    struct Led
    {
        juce::Point<float> centre;
        const char* paramId;
        int value;
    };

    void timerCallback() override;
    Knob& addKnob (const char* paramId, const juce::String& label, juce::Point<float> centre, float radius,
                   int ticks, const juce::StringArray& scale);
    Button& addToggle (const char* paramId, juce::Point<float> centre);
    Button& addStepper (const char* paramId, juce::Point<float> centre);
    int valueOf (const char* paramId) const;
    void setValue (const char* paramId, int value);
    void refreshPortLists();

    void drawLed (juce::Graphics&, juce::Point<float>, bool on, juce::Colour onColour) const;
    void drawText (juce::Graphics&, juce::Point<float> centre, const juce::String&, float size, bool bold = true,
                   juce::Colour = juce::Colours::white) const;
    void drawScale (juce::Graphics&, const Knob&) const;
    void drawWaveIcon (juce::Graphics&, juce::Point<float> topLeft, int wave) const;

    FilterFactoryProcessor& proc;
    PanelLookAndFeel lnf;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Button>> buttons;
    std::vector<Led> leds;
    PanelButton buzzMomentary { PanelButton::Style::large }, filterMomentary { PanelButton::Style::large },
                tapButton { PanelButton::Style::tap };

    juce::ComboBox outBox, inBox, channelBox;
    juce::TextButton getButton, sendButton, recallButton, clockButton, presetsButton;
    juce::StringArray outIds, inIds;
    juce::String status;
    int portRefreshCountdown = 0;
    int midiLedHold = 0, tapFlash = 0;
    int lastReceivedCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FilterFactoryPanel)
};

class FilterFactoryEditor : public juce::AudioProcessorEditor
{
public:
    explicit FilterFactoryEditor (FilterFactoryProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    FilterFactoryPanel panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FilterFactoryEditor)
};
