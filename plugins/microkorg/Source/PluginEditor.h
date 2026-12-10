#pragma once

#include "PluginProcessor.h"

class MkPanel;

// The editor window: the panel of mockup v2 (1500 x 667, light grey with wooden sides), drawn in
// code and scaled as a whole.
class MkEditor : public juce::AudioProcessorEditor,
                 private juce::ChangeListener,
                 private juce::Timer
{
public:
    explicit MkEditor (MkProcessor&);
    ~MkEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void setScale100 (int);
    void showLibrary();   // the BROWSER page (also for the snapshot tool)
    void showGlobal();    // the GLOBAL page

    static constexpr int panelWidth = 1500, panelHeight = 667;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    MkProcessor& proc;
    std::unique_ptr<MkPanel> panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MkEditor)
};
