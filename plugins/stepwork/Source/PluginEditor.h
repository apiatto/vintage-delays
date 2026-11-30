// Stepwork SW-16 editor: flat, light panel (mockup v4). Step grid, transport, variations, pattern
// bank, and a tile that drags the pattern into Logic as a MIDI region.

#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

namespace stepwork::ui
{
namespace colours
{
inline const juce::Colour bg (0xfff4f1ea);
inline const juce::Colour ink (0xff111111);
inline const juce::Colour dim (0xff5e5a52);
inline const juce::Colour faint (0xff9a948a);
inline const juce::Colour line (0xffd6d0c4);
inline const juce::Colour cellOff (0xffe4dfd4);
inline const juce::Colour red (0xffd8382a);
inline const juce::Colour orange (0xffee8a33);
inline const juce::Colour yellow (0xffe9b82c);
inline const juce::Colour warm (0xff8f8673);
inline const juce::Colour display (0xff221d1b);
} // namespace colours

juce::Colour groupColour (int step);

class FlatLookAndFeel : public juce::LookAndFeel_V4
{
public:
    FlatLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    juce::Font getPopupMenuFont() override;
};
} // namespace stepwork::ui

class StepGrid : public juce::Component
{
public:
    explicit StepGrid (StepworkProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    static constexpr int labelWidth = 178;

private:
    int numRows() const;
    float rowHeight() const;
    juce::Rectangle<float> cellBounds (int row, int step) const;
    int rowAt (float y) const;
    int stepAt (float x) const;
    void showRowMenu (int row);
    juce::String notesText (int row) const;

    StepworkProcessor& proc;
    int dragRow = -1, lastStep = -1;
    uint8_t paintValue = 0;
};

class DragTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DragTile (StepworkProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    StepworkProcessor& proc;
    bool dragStarted = false;
    std::unique_ptr<juce::FileChooser> chooser;
};

class StepworkEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit StepworkEditor (StepworkProcessor&);
    ~StepworkEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshButtons();
    void setupCombo (juce::ComboBox&, const juce::String& paramId);
    void setupKnob (juce::Slider&, const juce::String& paramId);
    void saveBank();
    void loadBank();

    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    StepworkProcessor& proc;
    stepwork::ui::FlatLookAndFeel lnf;

    juce::ComboBox kitBox, channelBox, scaleBox, stepsBox, playBox, fillBox, barsBox;
    juce::Slider swingKnob, accentKnob, flamKnob;
    juce::TextButton startButton { "START" }, stopButton { "STOP" };
    juce::TextButton varButtons[3] { juce::TextButton ("A"), juce::TextButton ("B"), juce::TextButton ("FILL") };
    juce::TextButton slotButtons[stepwork::numSlots];
    juce::TextButton copyButton { "COPY" }, pasteButton { "PASTE" }, clearButton { "CLEAR" };
    juce::TextButton saveButton { "SAVE BANK" }, loadButton { "LOAD BANK" };
    juce::ToggleButton loudIsOneToggle { "Variante 1 = forte" };

    std::vector<std::unique_ptr<ComboAttachment>> comboAttachments;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
    std::unique_ptr<ButtonAttachment> loudAttachment;

    juce::TooltipWindow tooltips { this, 600 };
    StepGrid grid;
    DragTile dragTile;
    std::unique_ptr<juce::FileChooser> chooser;
    int clipboardSlot = -1;
    int lastKit = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StepworkEditor)
};
