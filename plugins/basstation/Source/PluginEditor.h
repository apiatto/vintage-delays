#pragma once

#include "PluginProcessor.h"

// Front panel look of the BassStation Rack: black 1U panel, black knobs with a white pointer and
// tick scale, light grey label strips, grey keys, red two-digit display. Drawn in code, no bitmaps or logos.
class PanelLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PanelLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
};

// Slide switch with 2-4 positions.
class SlideSwitch : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SlideSwitch (int numPositions) : positions (numPositions) {}

    void setPosition (int p, bool notify);
    int getPosition() const { return position; }
    int getNumPositions() const { return positions; }
    std::function<void (int)> onChange;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    int positionAt (float x) const;
    int positions, position = 0;
};

// The panel in fixed design coordinates; the editor scales it.
class BassstationPanel : public juce::Component,
                         private juce::Timer
{
public:
    static constexpr int designWidth = 2000;
    static constexpr int panelHeight = 186;
    static constexpr int stripHeight = 44;
    static constexpr int designHeight = panelHeight + stripHeight;

    explicit BassstationPanel (BassstationProcessor&);
    ~BassstationPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        juce::String label, scaleLeft = "0", scaleRight = "10";
        juce::Point<float> centre;
        float stripWidth = 76.0f;
    };

    struct Switch
    {
        std::unique_ptr<SlideSwitch> sw;
        std::unique_ptr<juce::ParameterAttachment> attachment;
        juce::String label;
        juce::StringArray positionNames;
        juce::Point<float> centre;
        float width = 44.0f;
    };

    enum Mode { modeProgram = 0, modeRx, modeTx, modeUtility, numModes };

    void timerCallback() override;
    Knob& addKnob (const juce::String& label, juce::Point<float> centre);
    Switch& addSwitch (const juce::String& label, const juce::StringArray& names, juce::Point<float> centre, float width);
    void bindKnob (Knob&, const char* paramId);
    void bindSwitch (Switch&, const char* paramId);
    void rebindShared();                      // OSCILLATOR and ENVELOPE switches
    void keypadPressed (int key);             // 0-9, 10 = '-', 11 = '+'
    int modeValue() const;
    void setModeValue (int v);
    juce::RangedAudioParameter* utilityParam() const;

    void refreshPortLists();
    void showProgramList();
    void renameProgram (int program);

    void drawStrip (juce::Graphics&, juce::Rectangle<float>, const juce::String& text) const;
    void drawLabel (juce::Graphics&, juce::Point<float> centre, const juce::String&, float size = 9.5f,
                    juce::Colour = juce::Colours::white, float width = 120.0f) const;
    void drawLed (juce::Graphics&, juce::Point<float>, bool on) const;
    void drawSevenSegment (juce::Graphics&, juce::Rectangle<float>, int segments) const;

    BassstationProcessor& proc;
    PanelLookAndFeel lnf;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<Switch>> switches;
    Knob *modEnv = nullptr, *modLfo = nullptr, *modPw = nullptr;
    Knob *envKnobs[5] {};
    Switch *pwmSource = nullptr;
    SlideSwitch oscSwitch { 2 }, envSwitch { 3 };

    juce::TextButton keys[12];
    juce::TextButton auditionButton, modeButton;

    juce::ComboBox outBox, inBox, rxBox, txBox;
    juce::TextButton programsButton, sendButton, recallButton, loadButton, saveDumpButton, clockButton;
    std::unique_ptr<juce::AlertWindow> renameWindow;
    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::StringArray outIds, inIds;
    juce::String status;
    int portRefreshCountdown = 0;

    int mode = modeProgram;
    int firstDigit = -1;
    int utilityKey = 1;
    bool utilityAlt = false;
    int inLedHold = 0, outLedHold = 0;
    double lfoPhase = 0.0, lastTickMs = 0.0;   // LFO SPEED LED

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassstationPanel)
};

class BassstationEditor : public juce::AudioProcessorEditor
{
public:
    explicit BassstationEditor (BassstationProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    BassstationPanel panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassstationEditor)
};
