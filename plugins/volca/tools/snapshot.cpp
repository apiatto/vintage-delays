// Renders the editor to a PNG: volcabass_snapshot out.png [width] [preset]
// Built only with -DVDC_BUILD_DOC_TOOLS=ON.
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "volca-panel.png");
    const int width = argc > 2 ? std::atoi (argv[2]) : VolcaPanel::designWidth;

    VolcaProcessor proc;
    if (argc > 3)
        proc.applyPreset (std::atoi (argv[3]));
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    editor->setSize (width, juce::roundToInt (width * (double) VolcaPanel::designHeight / VolcaPanel::designWidth));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat().writeImageToStream (image, stream);
    std::printf ("wrote %s (%d x %d)\n", out.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    editor.reset();
    return 0;
}
