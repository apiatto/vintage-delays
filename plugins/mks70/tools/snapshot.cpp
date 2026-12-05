// Renders the editor to a PNG for the manual: mks70_snapshot out.png [width] [presets [tones] | loaded]
// Built only with -DVDC_BUILD_DOC_TOOLS=ON.
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "mks70-panel.png");
    const int width = argc > 2 ? std::atoi (argv[2]) : 1560;

    Mks70Processor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    editor->setSize (width, juce::roundToInt (width * (double) Mks70Panel::designHeight / Mks70Panel::designWidth));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    const juce::String mode = argc > 3 ? juce::String (argv[3]) : juce::String();
    if (mode == "presets" || mode == "loaded")
    {
        // Opens the preset browser and steps to a patch.
        std::function<juce::TextButton* (juce::Component&)> find = [&] (juce::Component& c) -> juce::TextButton*
        {
            if (auto* b = dynamic_cast<juce::TextButton*> (&c); b != nullptr && b->getButtonText() == "PRESETS") return b;
            for (auto* child : c.getChildren())
                if (auto* b = find (*child)) return b;
            return nullptr;
        };
        if (auto* b = find (*editor))
        {
            b->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            if (auto* browser = b->getParentComponent()->findChildWithID ("browser"))
            {
                if (mode == "loaded")
                {
                    // Loads the first patch of the first bank and closes the browser: the panel with a sound.
                    browser->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
                    browser->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
                }
                else
                {
                    if (argc > 4 && juce::String (argv[4]) == "tones")
                        browser->keyPressed (juce::KeyPress (juce::KeyPress::tabKey));
                    browser->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
                    browser->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
                    browser->keyPressed (juce::KeyPress (juce::KeyPress::downKey));
                }
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        }
    }

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat().writeImageToStream (image, stream);
    std::printf ("wrote %s (%d x %d)\n", out.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    editor.reset();
    return 0;
}
