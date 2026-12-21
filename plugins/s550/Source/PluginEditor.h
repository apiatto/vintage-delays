#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// Panel of the S-550 editor: a rack strip on top, then a green phosphor "monitor" with the pages
// TONE, PATCH, MULTI / MIDI, LIBRARY and MIDI MONITOR (mockup: s550/s550-mockup.png in the project folder).
class S5Panel : public juce::Component,
                 private juce::ChangeListener,
                 private juce::Timer
{
public:
    explicit S5Panel (S5Processor&);
    static constexpr int W = 1180, H = 800;
    ~S5Panel() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    enum Page { tonePage, patchPage, multiPage, libraryPage, monitorPage, wavePage, panelPage, keymapPage, numPages };
    void showPage (int);
    S5Processor& proc;

    struct Field;
    struct EnvGraph;
    struct KeyMap;
    struct Library;
    struct MultiView;
    struct MonitorView;
    struct WaveView;
    struct RemoteView;
    struct KeymapView;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refresh();
    Field* addField (const juce::String& id, const juce::String& label, int page);
    void layoutGrid (const std::vector<Field*>&, juce::Rectangle<int> area, int cols, int rowH);
    void showSetup();
    void chooseTone();
    void choosePatch();
    void chooseBrush();
    void loadFile();
    void saveFile (int what);   // 0 scene, 1 tone, 2 patch

    juce::OwnedArray<Field> fields;
    std::vector<Field*> pageFields[numPages];
    std::unique_ptr<EnvGraph> tvfGraph, tvaGraph;
    std::unique_ptr<KeyMap> keyMap;
    std::unique_ptr<Library> library;
    std::unique_ptr<MultiView> multiView;
    std::unique_ptr<MonitorView> monitorView;
    std::unique_ptr<WaveView> waveView;
    juce::TextButton readWaveBtn { "READ WAVE" }, waveZoomBtn { "ZOOM: LOOP" }, restorePointsBtn { "RESTORE POINTS" };
    juce::TextButton nudgeBtn[4];
    std::unique_ptr<RemoteView> remoteView;
    std::unique_ptr<KeymapView> keymapView;
    juce::Label panelHint;
    bool remoteArmed = false;
    juce::TooltipWindow tooltips { this, 600 };
    bool keyPressed (const juce::KeyPress&) override;

    juce::TextButton getBtn { "GET" }, getAllBtn { "GET ALL" }, sendToneBtn { "SEND TONE" }, sendPatchBtn { "SEND PATCH" },
                     loadBtn { "LOAD .SYX" }, saveBtn { "SAVE .SYX" }, setupBtn { "SETUP" };
    juce::TextButton toneSel, patchSel, brushSel;
    juce::TextEditor toneNameEd, patchNameEd;
    juce::Label pointsLabel, patchTonesLabel;
    static constexpr int toneButtons = 12;   // on the TONE page; beyond that the last one opens a menu
    juce::TextButton patchToneBtn[toneButtons];
    std::vector<int> shownPatchTones;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::LookAndFeel_V4 lnf;

    int page = tonePage, brushTone = 0, lastRevision = -1, lastWaveRevision = -1;
    juce::String statusText { "Ready. GET reads the tone and patch being edited, GET ALL the whole memory." };
    juce::Rectangle<int> tabArea, monitorArea, boxes[numPages][4];
    juce::String boxTitles[numPages][4];
    bool inLed = false, outLed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (S5Panel)
};

// The plugin window: the panel above, scaled to the window. Drag the corner to resize; the width is remembered.
class S5Editor : public juce::AudioProcessorEditor
{
public:
    explicit S5Editor (S5Processor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff141416)); }
    S5Panel& getPanel() { return panel; }
    void showPage (int pg) { panel.showPage (pg); }

private:
    S5Processor& proc;
    S5Panel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (S5Editor)
};
