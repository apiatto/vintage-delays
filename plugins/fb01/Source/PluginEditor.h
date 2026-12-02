#pragma once

#include "PluginProcessor.h"

// FB-01 look: black case, amber backlit display, eight flat keys with green (global), white (data entry)
// and blue (instrument and voice) stripes, white Helvetica lettering. The editor sections below the
// front strip use the same palette, with values shown as amber display cells.
class Fb01LookAndFeel : public juce::LookAndFeel_V4
{
public:
    Fb01LookAndFeel();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
};

// An amber display cell holding a number: drag up/down or use the wheel to change it, double-click resets.
class LcdField : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<int()> get;
    std::function<void (int)> set;
    std::function<juce::String (int)> format;
    std::function<void (bool)> gesture;   // true at mouse down, false at mouse up
    int minValue = 0, maxValue = 127, defaultValue = 0;
    float fontSize = 15.0f;
    bool dim = false;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void change (int v);
    int dragStartValue = 0;
    float wheelAccum = 0.0f;
};

// A lit chip: one value of a choice, or an on/off toggle.
class Chip : public juce::Component, public juce::SettableTooltipClient
{
public:
    juce::String text;
    std::function<bool()> isOn;
    std::function<void()> onClick;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

class Fb01Panel : public juce::Component, private juce::Timer
{
public:
    static constexpr int designWidth = 1560;
    static constexpr int designHeight = 880;

    explicit Fb01Panel (Fb01Processor&);
    ~Fb01Panel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    LcdField& addParamField (const juce::String& id, juce::Rectangle<int> bounds, float fontSize = 15.0f);
    LcdField& addField (juce::Rectangle<int> bounds);
    Chip& addParamChip (const juce::String& id, int value, const juce::String& text, juce::Rectangle<int> bounds);
    Chip& addChip (const juce::String& text, juce::Rectangle<int> bounds);
    void label (const juce::String& text, juce::Rectangle<int> above);
    int paramValue (const juce::String& id) const;
    void setParam (const juce::String& id, int value);
    void refreshPortLists();
    void showSystemMenu();
    void showVoiceMenu();
    void stepVoice (int delta);
    void loadFile();
    void saveFile();
    void showPresetMenu();
    void showStoreMenu();
    void confirmStore (int bank, int slot);
    void askLibraryName();
    juce::String voiceNameFor (int bank, int voice) const;

    void drawSection (juce::Graphics&, juce::Rectangle<int>, const juce::String& title, juce::Colour stripe) const;
    void drawFront (juce::Graphics&) const;
    void drawEnvelope (juce::Graphics&, juce::Rectangle<float>, int op) const;
    void drawAlgorithm (juce::Graphics&, juce::Rectangle<float>, int algorithm, bool selected) const;

    Fb01Processor& proc;
    Fb01LookAndFeel lnf;

    std::vector<std::unique_ptr<LcdField>> fields;
    std::vector<std::unique_ptr<Chip>> chips;
    struct Label { juce::String text; juce::Rectangle<int> area; };
    std::vector<Label> labels;

    juce::TextEditor nameEditor;
    juce::ComboBox outBox, inBox, sysChBox;
    juce::TextButton getButton, sendButton, presetsButton, storeButton, backupButton, loadButton, saveButton, recallButton;
    juce::StringArray outIds, inIds;
    std::unique_ptr<juce::FileChooser> chooser;

    std::array<juce::Rectangle<int>, 8> keyRects;
    std::array<juce::Rectangle<int>, 8> algRects;
    std::array<juce::Rectangle<int>, 4> envRects;
    juce::Rectangle<int> voiceSec, lfoSec, functionSec, opsSec, configSec;
    int flashSection = -1, flashCount = 0, pressedKey = -1, keyFlash = 0;

    juce::String status;
    int portRefreshCountdown = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Fb01Panel)
};

class Fb01Editor : public juce::AudioProcessorEditor
{
public:
    explicit Fb01Editor (Fb01Processor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    Fb01Panel panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Fb01Editor)
};
