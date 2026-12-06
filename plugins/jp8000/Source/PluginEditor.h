#pragma once

#include "PluginProcessor.h"

class JpPanel;

// The editor window: the JE-8086 "jeTrancy" panel at 2772 x 1460, scaled to the window width.
class JpEditor : public juce::AudioProcessorEditor,
                 private juce::ChangeListener,
                 private juce::Timer
{
public:
    explicit JpEditor (JpProcessor&);
    ~JpEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int panelWidth = 2772, panelHeight = 1460;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    JpProcessor& proc;
    std::unique_ptr<JpPanel> panel;
    juce::ComponentBoundsConstrainer constrainer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JpEditor)
};
