#pragma once

#include "PluginProcessor.h"

// Panel in the style of the volca (approved mockup volca/volca-mockup.html, 12/12/2026): the controls the
// volca receives over MIDI as dark knobs with their controller and value in orange; the controls it does not
// receive drawn dashed ("a mano"), kept only as a reminder stored with the preset. Drawn in code, no bitmaps.
class VolcaLookAndFeel : public juce::LookAndFeel_V4
{
public:
    explicit VolcaLookAndFeel (bool darkPanel);

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;

    const bool dark;
};

// A row of small switches bound to one choice or toggle parameter (or a single label for a toggle).
class SegmentSwitch : public juce::Component, public juce::SettableTooltipClient
{
public:
    SegmentSwitch (juce::RangedAudioParameter&, const juce::StringArray& labels, bool panelOnly, bool darkPanel);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int preferredWidth() const { return labels.size() * 40 + (labels.size() - 1) * 3; }

private:
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment attachment;
    juce::StringArray labels;
    bool panelOnly, dark;
    int value = 0;
};

class VolcaPanel : public juce::Component,
                   private juce::Timer
{
public:
    static constexpr int designWidth = 1180;
    static constexpr int faceHeight = 450;
    static constexpr int stripHeight = 52;
    static constexpr int designHeight = faceHeight + stripHeight;

    explicit VolcaPanel (VolcaProcessor&);
    ~VolcaPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        int index = 0;
        juce::Point<float> centre;
    };
    struct Switch
    {
        std::unique_ptr<SegmentSwitch> component;
        juce::String title;
        juce::Point<float> topLeft;
    };
    struct Box { juce::Rectangle<float> area; juce::String title; bool tag; };
    struct Legend { juce::Point<float> at; juce::String text; };

    void timerCallback() override;
    void addKnob (const char* id, float x, float y);
    void addSwitch (const juce::String& title, float x, float y, std::initializer_list<const char*> ids, const juce::StringArray& labels = {});
    void refreshPortList();
    void showPresetMenu();
    void stepPreset (int delta);
    void savePreset();

    VolcaProcessor& proc;
    VolcaLookAndFeel lnf;
    const bool dark;

    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<Switch> switches;
    std::vector<Box> boxes;
    std::vector<Legend> legends;
    juce::Rectangle<float> reminderArea;

    juce::ComboBox outBox, channelBox;
    juce::TextButton presetButton, saveButton, prevButton, nextButton, notesButton, clockButton, recallButton, sendButton;
    juce::StringArray outIds;
    juce::String status;
    int portRefreshCountdown = 0, midiLedHold = 0, lastSendAll = 0;
    std::unique_ptr<juce::AlertWindow> saveDialog;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VolcaPanel)
};

class VolcaEditor : public juce::AudioProcessorEditor
{
public:
    explicit VolcaEditor (VolcaProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    VolcaPanel panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VolcaEditor)
};
