#pragma once

#include "PluginProcessor.h"

class PrPanel;

// The editor window: the panel of the mockup (proteus/proteus-mockup.html in the project folder),
// drawn in code and scaled as a whole.
class PrEditor : public juce::AudioProcessorEditor,
                 private juce::ChangeListener,
                 private juce::Timer
{
public:
    explicit PrEditor (PrProcessor&);
    ~PrEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void setScale100 (int);
    void showLibraryTab (int tab);   // 0 RAM, 1 ROM, 2 FILE (also for the snapshot tool)
    void showMix (bool);

    static constexpr int panelWidth = 1500, panelHeight = 1000;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    PrProcessor& proc;
    std::unique_ptr<PrPanel> panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrEditor)
};
