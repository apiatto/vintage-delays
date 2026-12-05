#pragma once

#include "PluginProcessor.h"

// Panel: a strip after the D-10's own panel (sliders, yellow-green LCD, buttons, the LA block diagram),
// the editor toolbar, then the tone: Common and the patch on the left, the four partials as tabs and
// the partial's sections (WG, pitch envelope, TVA, TVF, TVF envelope) on the right.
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
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (12.0f); }
};

// One parameter: name above, knob, value below.
class ParamKnob : public juce::Component
{
public:
    ParamKnob();
    void attach (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& label);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider knob;
private:
    juce::String label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Envelope drawing from four times and the levels of the partial in edit.
class EnvelopeView : public juce::Component
{
public:
    std::function<std::vector<juce::Point<float>>()> points;   // x in time units, y 0-1
    juce::Colour colour { d10ui::synth };
    bool sustainMarker = true;
    void paint (juce::Graphics&) override;
};

class D10Editor : public juce::AudioProcessorEditor,
                  private juce::ChangeListener,
                  private juce::Timer
{
public:
    static constexpr int designWidth = 1480, designHeight = 950;

    explicit D10Editor (D10Processor&);
    ~D10Editor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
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
    void paintSection (juce::Graphics&, juce::Rectangle<int>, const juce::String& title, const juce::String& note, bool off);

    D10Processor& proc;
    D10LookAndFeel lnf;

    // toolbar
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
        D10Editor* owner = nullptr;
        juce::StringArray rows;
        std::vector<int> slots;            // user tone slot, or -1
        juce::Array<juce::File> files;     // for file rows
        int getNumRows() override { return rows.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    } libraryModel;

    // partials
    std::array<juce::TextButton, 4> partialTabs;
    int partial = 0;
    juce::ComboBox waveBox, pcmBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> waveAtt, pcmAtt;
    juce::OwnedArray<ParamKnob> knobs;   // every knob of the partial sections
    std::vector<std::pair<int, juce::Rectangle<int>>> knobPlaces;   // partial field, bounds
    EnvelopeView pitchEnv, tvaEnv, tvfEnv;
    std::array<juce::TextButton, 4> copyTo;
    juce::Rectangle<int> secWg, secPenv, secTva, secTvf, secFenv, secTools;

    juce::Label statusLabel;
    juce::String lastStatus;
    int portRefreshCountdown = 0;
    juce::String lastLibrarySignature;
    int lastPcmBank = -1;

    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (D10Editor)
};
