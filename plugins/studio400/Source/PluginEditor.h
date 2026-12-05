#pragma once

#include "PluginProcessor.h"

// Panel: a 1U-style faceplate with a green LCD (program, the page of four values the unit itself would
// show, page dots) and the unit's buttons and wheel, then the program selector on the left and, on the
// right, a tab per module with every parameter of the module grouped by page.
//
// Values are shown raw (0-255) until the coding of each kind of parameter is confirmed on the unit:
// the SysEx document lists the parameters but not how their values are encoded.
class Studio400LookAndFeel : public juce::LookAndFeel_V4
{
public:
    Studio400LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int height) override { return juce::FontOptions (juce::jmin (13.0f, height * 0.5f)); }
};

namespace s400ui
{
inline const juce::Colour lcd { 0xff8fcb9a }, lcdInk { 0xff10301a }, green { 0xff7fc08b }, panel { 0xff151517 },
                          face { 0xff1c1c1f }, card { 0xff1b1b1e }, text { 0xffdddddd }, dim { 0xff7a7a7a }, amber { 0xfff0b36a };
}

// One parameter: a knob with its name and value; a click on the name selects it for the wheel.
class ParamKnob : public juce::Component
{
public:
    ParamKnob();
    void set (const juce::String& name, int value, bool selected, s400::ValueKind kind = s400::ValueKind::raw, int maxValue = 0, int autoSlot = -1);
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (int)> onChange;
    std::function<void()> onSelect;
    std::function<void()> onAssignMenu;   // right-click: assign to an automation slot
    juce::Slider knob;
private:
    juce::String name;
    bool selected = false;
    s400::ValueKind kind = s400::ValueKind::raw;
    int autoSlot = -1;
};

class Studio400Editor : public juce::AudioProcessorEditor,
                        private juce::ChangeListener,
                        private juce::Timer
{
public:
    static constexpr int designWidth = 1180, designHeight = 700;

    explicit Studio400Editor (Studio400Processor&);
    ~Studio400Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Param { int number = 0, page = 1; juce::String name; };
    std::vector<Param> paramsOf (int module) const;
    int pagesOf (int module) const;
    juce::String paramName (int module, int number) const;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void rebuild();
    void refreshValues();
    void refreshPorts();
    void selectModule (int);
    void nudgeSelected (int delta);
    void paintLcd (juce::Graphics&, juce::Rectangle<float>);
    void layoutModuleTabs();

    Studio400Processor& proc;
    Studio400LookAndFeel lnf;

    // faceplate
    juce::TextButton programKey { "PROGRAM" }, fxEditKey { "FX EDIT" }, prevKey { "PREV PAGE" }, nextKey { "NEXT PAGE" },
                     storeKey { "STORE" }, utilityKey { "UTILITY" }, inLevelsKey { "IN LEVELS" }, bypassKey { "BYPASS" };
    std::array<juce::TextButton, 4> slotKeys;
    juce::Slider wheel;
    double lastWheel = 0.0;

    // left column
    juce::ComboBox outPort, inPort, sysexCh;
    juce::TextButton userBank { "USER" }, factoryBank { "FACTORY" }, loadButton { "LOAD" };
    juce::Slider programNumber;
    juce::TextButton getButton { "GET" }, undoButton { "UNDO" }, compareButton { "COMPARE" }, backupButton { "BACKUP" },
                     logButton { "SAVE LOG" }, saveButton { "SAVE" }, openButton { "OPEN" }, sendButton { "SEND" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Label statusLabel;
    juce::Array<juce::MidiDeviceInfo> outDevices, inDevices;

    // modules
    juce::OwnedArray<juce::TextButton> moduleTabs;
    juce::ComboBox fxType;
    juce::Viewport viewport;
    juce::Component pageArea;
    juce::OwnedArray<ParamKnob> knobs;
    std::vector<Param> shownParams;

    int selectedModule = 0, lcdPage = 1, lcdSlot = 1;
    int lastLayoutSignature = -1;
    juce::String lastStatus;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Studio400Editor)
};
