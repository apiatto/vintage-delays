#pragma once

#include "PluginProcessor.h"

// Panel (v0.5, "clear layout" chosen by Ale on 5/12/2026):
//   top      a compact header: program number and name, the last value touched, input levels, BYPASS/COMPARE
//   left     MIDI ports, program selection, unit and Mac actions, the eight Logic automation slots
//   right    one tab per module; the module header holds On/Off and the preset; the parameters are grouped by
//            function (Mix, Delay, Reverb, Tone, Levels & Pan...) instead of by the unit's display pages.
class Studio400LookAndFeel : public juce::LookAndFeel_V4
{
public:
    Studio400LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int height) override { return juce::FontOptions (juce::jmin (14.0f, height * 0.5f)); }
};

namespace s400ui
{
inline const juce::Colour lcd { 0xff8fcb9a }, lcdInk { 0xff10301a }, green { 0xff8fd69b }, panel { 0xff151517 },
                          face { 0xff1c1c1f }, card { 0xff202024 }, text { 0xffeeeeee }, label { 0xffc8c8c8 }, dim { 0xff8a8a8a },
                          amber { 0xfff0b36a };
}

// One parameter: a knob with its name and value. Right-click assigns it to an automation slot.
class ParamKnob : public juce::Component
{
public:
    static constexpr int cellW = 96, cellH = 108;
    ParamKnob();
    void set (const juce::String& name, int value, s400::ValueKind kind = s400::ValueKind::raw, int maxValue = 0, int autoSlot = -1);
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (int)> onChange;
    std::function<void()> onAssignMenu;   // right-click: assign to an automation slot
    juce::Slider knob;
    juce::ComboBox list;   // shown instead of the knob for values that are a short list of names (In Mode, LP/HP...)
    bool isList() const { return isListKind (kind); }
    static bool isListKind (s400::ValueKind);
private:
    juce::String name;
    s400::ValueKind kind = s400::ValueKind::raw;
    int autoSlot = -1;
};

// The preset library: program files on the Mac, recall to the unit, import from the unit's User programs.
class PresetsPanel : public juce::Component, private juce::ListBoxModel
{
public:
    explicit PresetsPanel (Studio400Processor&);
    void refresh();
    void updateImportState();
    void resized() override;
    void paint (juce::Graphics&) override;
    std::function<void()> onClose;
private:
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void recallSelected();
    void applyFilter();
    Studio400Processor& proc;
    std::vector<Studio400Processor::PresetInfo> all, shown;
    juce::ListBox list;
    juce::TextEditor search;
    juce::TextButton recallButton { "RECALL" }, finderButton { "SHOW IN FINDER" }, closeButton { "CLOSE" }, importButton { "IMPORT" }, userImport { "USER" }, factoryImport { "FACTORY" };
    juce::Slider fromBox, toBox;
    juce::Label importLabel;
    // Filters: STEREO, 100% WET, then one per family (bit order of PresetInfo::families).
    juce::OwnedArray<juce::TextButton> filters;
};

class Studio400Panel : public juce::Component,
                        private juce::ChangeListener,
                        private juce::Timer
{
public:
    static constexpr int designWidth = 1180, designHeight = 720;

    explicit Studio400Panel (Studio400Processor&);
    ~Studio400Panel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Param { int number = 0; juce::String name; s400::Group group = s400::Group::other; };
    std::vector<Param> paramsOf (int module) const;
    juce::String paramName (int module, int number) const;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void rebuild();
    void refreshValues();
    void refreshPorts();
    void selectModule (int);
    void showAssignMenu (int module, int number);
    void paintHeader (juce::Graphics&);
    void layoutModuleTabs();
    juce::String routingText() const;
    void paintRouting (juce::Graphics&, juce::Rectangle<float>) const;   // IN > modules > OUT, like the unit's Effect Routing Matrix

    Studio400Processor& proc;
    Studio400LookAndFeel lnf;

    // header
    juce::TextButton bypassKey { "BYPASS" }, compareKey { "COMPARE" };

    // left column
    juce::ComboBox outPort, inPort, sysexCh;
    juce::TextButton userBank { "USER" }, factoryBank { "FACTORY" }, loadButton { "LOAD" };
    juce::Slider programNumber;
    juce::TextButton getButton { "GET" }, undoButton { "UNDO" }, backupButton { "BACKUP" },
                     logButton { "SAVE LOG" }, presetsButton { "PRESETS" }, saveButton { "SAVE" }, openButton { "OPEN" }, sendButton { "SEND" };
    std::array<juce::TextButton, Studio400Processor::numAutoSlots> autoRows;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Label statusLabel;
    PresetsPanel presets { proc };
    juce::Array<juce::MidiDeviceInfo> outDevices, inDevices;

    // modules
    juce::OwnedArray<juce::TextButton> moduleTabs;
    juce::OwnedArray<juce::TextButton> onOffKeys;   // one per module tab; visible on effects only
    juce::ComboBox defaultBox;                       // the module's Default (library preset), parameter 2
    juce::ComboBox syncBox;                          // tempo sync of the slot's Delay Time
    juce::ComboBox typeBox;                          // the module's FX Type (which effect is in the slot), parameter 1
    int pendingTypeModule = -1, pendingTypeValue = -1;
    double pendingTypeMs = 0.0;
    juce::Viewport viewport;
    struct GroupArea : juce::Component
    {
        struct Card { juce::Rectangle<int> bounds; juce::String title; };
        std::vector<Card> cards;
        void paint (juce::Graphics&) override;
    };
    GroupArea groupArea;
    juce::OwnedArray<ParamKnob> knobs;
    std::vector<Param> shownParams;

    int selectedModule = 0;
    int touchedModule = -1, touchedParam = -1;
    int lastLayoutSignature = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Studio400Panel)
};

// The plugin window: holds the panel at its design size and scales it, so the window can be resized
// (corner drag, fixed proportions, width remembered), as in the D-10 and MKS-70 editors.
class Studio400Editor : public juce::AudioProcessorEditor
{
public:
    explicit Studio400Editor (Studio400Processor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    Studio400Panel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Studio400Editor)
};
