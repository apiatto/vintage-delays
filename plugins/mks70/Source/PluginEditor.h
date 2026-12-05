#pragma once

#include "PluginProcessor.h"

// Look of the editor: the MKS-70 front (black rack, SUPER JX / MKS-70 logo, backlit display, keys) above
// a copy of the Roland PG-800 programmer (dark grey panel, light grey section frames, black slider caps
// with an orange line, black knobs, white lettering), with the patch settings in green display cells.
class Mks70LookAndFeel : public juce::LookAndFeel_V4
{
public:
    Mks70LookAndFeel();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
};

// One PG-800 control: a slider (0-10 scale), a switch (a short slider with one stop per choice) or a knob.
class PgControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Style { fader, toggle, knob };
    Style style = Style::fader;
    juce::String label;
    juce::StringArray options;    // toggle: the stops, bottom first
    std::function<int()> get;
    std::function<void (int)> set;
    std::function<void (bool)> gesture;
    int minValue = 0, maxValue = 127, defaultValue = 0;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    static int widthFor (Style, int numOptions);
    static int heightFor (Style, int numOptions);

private:
    juce::Rectangle<float> trackArea() const;
    int valueAt (float y) const;
    void change (int v);
    int dragStartValue = 0;
    float wheelAccum = 0.0f;
};

// A green display cell with a value: drag up/down or use the wheel, double-click resets.
class LcdField : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<int()> get;
    std::function<void (int)> set;
    std::function<juce::String (int)> format;
    std::function<void (bool)> gesture;
    int minValue = 0, maxValue = 127, defaultValue = 0;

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

// Preset browser: opens over the PG-800 with the PRESETS button. Sources on the left (backups, bank
// files, saved patches), the 64 patches of a bank as the unit's A-H x 1-8 grid, or its 50 tones.
// One click loads and sends; arrow keys step through the patches.
class PresetBrowser : public juce::Component
{
public:
    explicit PresetBrowser (Mks70Processor&);
    void refresh();
    std::function<void (const juce::String&)> onStatus;
    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Source { bool header = false; juce::String title, detail; int bank = -1; bool files = false; };
    enum class View { patches, tones };

    int itemCount() const;
    int columns() const;
    int rowsVisible() const;
    juce::Rectangle<int> cellBounds (int index) const;   // empty when scrolled out
    void selectSource (int s);
    void load (int index);
    void step (int delta);
    void saveCurrent();

    Mks70Processor& proc;
    std::vector<Mks70Processor::Bank> banks;
    std::vector<juce::File> patchFiles;
    std::vector<Source> sources;
    int source = -1, item = -1, listScroll = 0, gridScroll = 0, toneTarget = 0;
    View view = View::patches;
    juce::Rectangle<int> listArea, gridArea, saveBox, closeBox, prevBox, nextBox, rescanBox, patchesTab, tonesTab, targetA, targetB;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetBrowser)
};

class Mks70Panel : public juce::Component, private juce::Timer
{
public:
    static constexpr int designWidth = 1560;
    static constexpr int designHeight = 900;

    explicit Mks70Panel (Mks70Processor&);
    ~Mks70Panel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    struct Section { juce::String title; juce::Rectangle<int> area; };

    void timerCallback() override;
    PgControl& addTone (const char* key, PgControl::Style, const juce::String& label, int x, int y);
    LcdField& addPatchField (const char* key, juce::Rectangle<int> bounds);
    void rowLabel (const juce::String& text, juce::Rectangle<int> area);
    juce::RangedAudioParameter* toneParam (int tone, const juce::String& key) const;
    juce::RangedAudioParameter* patchParam (const juce::String& key) const;
    int patchValue (const juce::String& key) const;
    void setPatchValue (const juce::String& key, int v);
    void refreshPortLists();
    void loadFile();
    void saveFile();
    void toggleBrowser();
    void showWriteHelp();

    void drawFront (juce::Graphics&) const;
    void drawPg (juce::Graphics&) const;

    Mks70Processor& proc;
    Mks70LookAndFeel lnf;

    std::vector<std::unique_ptr<PgControl>> controls;
    std::vector<std::unique_ptr<LcdField>> fields;
    std::vector<Section> sections;
    struct Label { juce::String text; juce::Rectangle<int> area; };
    std::vector<Label> rowLabels;

    juce::TextEditor toneNameEditor, patchNameEditor;
    juce::ComboBox outBox, inBox, chABox, chBBox, ctlBox;
    juce::TextButton getButton, sendButton, presetsButton, backupButton, loadButton, saveButton, recallButton;
    juce::StringArray outIds, inIds;
    std::unique_ptr<juce::FileChooser> chooser;
    PresetBrowser browser;

    std::array<juce::Rectangle<int>, 8> bankKeys, numberKeys;
    std::array<juce::Rectangle<int>, 8> functionKeys;
    std::array<juce::Rectangle<int>, 3> targetKeys;
    juce::Rectangle<int> manualKey, writeKey;
    int bank = 0, pressedKey = -1, keyFlash = 0;

    juce::String status;
    int portRefreshCountdown = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Mks70Panel)
};

class Mks70Editor : public juce::AudioProcessorEditor
{
public:
    explicit Mks70Editor (Mks70Processor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    Mks70Panel panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Mks70Editor)
};
