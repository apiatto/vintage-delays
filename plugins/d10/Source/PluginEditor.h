#pragma once

#include "PluginProcessor.h"

// Panel: a strip after the D-10's own panel (sliders, yellow-green LCD, buttons, the LA block diagram),
// the editor toolbar, then the tone: Common and the patch on the left, and on the right the partial in
// edit as a programmer in the style of the PG-1000 (three rows of numbered faders, LCD, select buttons).
namespace d10ui
{
inline const juce::Colour panel { 0xff1c1d1f }, face { 0xff232427 }, card { 0xff2b2c30 }, line { 0xff47494f },
                          text { 0xffecece6 }, dim { 0xff9b9da3 }, synth { 0xffe98a2c }, pcm { 0xff4fb0e0 },
                          ring { 0xffc86ad8 }, lcd { 0xffb5d046 }, lcdInk { 0xff141a08 }, red { 0xffe0392b };
}

class D10LookAndFeel : public juce::LookAndFeel_V4
{
public:
    D10LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int height) override { return juce::FontOptions (juce::jmin (12.0f, height * 0.5f), juce::Font::bold); }
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 8; }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (12.0f); }
};

// One PG-1000 style fader: name above, numbered square on the track, value below.
class PgSlider : public juce::Component
{
public:
    explicit PgSlider (int number);
    void attach (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& label);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
    std::function<void()> onTouch;
private:
    juce::String label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// All the patches (Performance) and timbres (Multi Timbral) of the D-10, from the last backup.
// A click sends one to the unit's temporary area (never to memory).
class BrowserPanel : public juce::Component
{
public:
    explicit BrowserPanel (D10Processor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void()> onClose;
private:
    D10Processor& proc;
    int selPatch = -1, selTimbre = -1;
    juce::Rectangle<int> patchArea() const, timbreArea() const, closeArea() const;
    static juce::Rectangle<int> cell (juce::Rectangle<int> area, int n);
};

// TUNE/FUNC: the system area of the D-10 (master tune; in Multi Timbral reverb, partial reserve, level, pan).
// Every change goes to the unit at once: these are the unit's own settings, not a temporary area.
class SystemPanel : public juce::Component
{
public:
    explicit SystemPanel (D10Processor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    std::function<void()> onClose;
private:
    D10Processor& proc;
    bool updating = false;
    juce::TextButton readButton { "READ FROM UNIT" }, closeButton { "X" };
    juce::Slider masterTune, reverbTime, reverbLevel;
    juce::ComboBox reverbMode;
    std::array<juce::Slider, 9> reserve, level;
    std::array<juce::Slider, 8> pan;
    std::vector<std::pair<juce::Slider*, int>> sliders;
    void setUp (juce::Slider&, int offset, int lo, int hi, std::function<juce::String (double)> text);
};

class D10Panel : public juce::Component,
                  private juce::ChangeListener,
                  private juce::Timer
{
public:
    static constexpr int designWidth = 1480, designHeight = 950;

    explicit D10Panel (D10Processor&);
    ~D10Panel() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void selectPartial (int);
    void refreshPorts();
    void refreshPatch();
    void refreshLibrary();
    void refreshPcmList();
    void showWriteDialog();
    int param (const juce::String& id) const;
    int partialParam (int field) const;
    void paintFront (juce::Graphics&, juce::Rectangle<int>);
    void paintStructure (juce::Graphics&, juce::Rectangle<float>, int value);
    void paintProgrammer (juce::Graphics&);
    void touched (int spot);

    D10Processor& proc;
    D10LookAndFeel lnf;

    // toolbar
    juce::TextButton browserButton { "BROWSER" };
    BrowserPanel browser { proc };
    SystemPanel systemPanel { proc };
    juce::TextButton getButton { "GET FROM UNIT" }, sendButton { "SEND TO UNIT" }, undoButton { "UNDO" },
                     loadButton { "LOAD .SYX" }, saveButton { "SAVE .SYX" }, backupButton { "BACKUP" }, writeButton { "WRITE..." };
    juce::ComboBox modeBox, partBox, outPort, inPort, unitBox;
    juce::Array<juce::MidiDeviceInfo> outDevices, inDevices;

    // common
    juce::TextEditor nameEditor;
    juce::ComboBox struct12, struct34, envMode;
    std::array<juce::ToggleButton, 4> mutes;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> struct12Att, struct34Att, envModeAtt;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 4> muteAtt;

    // patch (Performance)
    juce::ComboBox keyMode, upperTone, lowerTone, reverbMode, reverbTime, reverbLevel;
    juce::Slider balance, patchLevel;
    juce::Label patchName;
    bool updatingPatch = false;

    // library
    juce::ListBox library;
    struct LibraryModel : juce::ListBoxModel
    {
        D10Panel* owner = nullptr;
        juce::StringArray rows;
        std::vector<int> slots;            // user tone slot, or -1
        juce::Array<juce::File> files;     // for file rows
        std::vector<int> bank;             // index into bankTones, or -1
        std::vector<D10Processor::BankTone> bankTones;
        int getNumRows() override { return rows.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    } libraryModel;

    // partial in edit: the PG-1000 style programmer
    int partial = 0;
    juce::ComboBox pcmBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> pcmAtt;
    juce::OwnedArray<PgSlider> faders;   // one per entry of the fader table, same order
    juce::TextButton lowerButton, upperButton, muteButton, requestButton, manualButton;
    std::array<juce::TextButton, 4> partialSelect;
    int lastSpot = -1;
    // Front panel keys that work: PERFORM/MULTI, A/B, BANK, NUMBER, UPPER/LOWER.
    std::vector<std::pair<juce::Rectangle<float>, juce::String>> frontKeys;
    int patchGroup = 0, patchBank = 1, patchNumber = 0;                   // fader touched last, shown on the LCD
    juce::Rectangle<int> pgArea, pgBand, pgLcd;
    int pgColW = 48, pgRowH = 200;

    juce::Label statusLabel;
    juce::String lastStatus;
    int portRefreshCountdown = 0;
    juce::String lastLibrarySignature;
    int lastPcmBank = -1;

    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (D10Panel)
};

// The plugin window: holds the panel at its design size and scales it, so the window can be resized
// (corner drag, fixed proportions), as in the MKS-70 editor.
class D10Editor : public juce::AudioProcessorEditor
{
public:
    explicit D10Editor (D10Processor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    D10Panel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (D10Editor)
};
