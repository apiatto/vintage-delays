// Renders the editor to a PNG: reelnine_snapshot_N out.png [width] [clip]
// Built only with -DVDC_BUILD_DOC_TOOLS=ON.
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "reelnine-panel.png");
    const int width = argc > 2 ? std::atoi (argv[2]) : 2000;

    ReelNineProcessor proc;
    const int ch = ReelNineProcessor::isMono ? 1 : 2;
    proc.setPlayConfigDetails (ch, ch, 48000.0, 512);
    proc.prepareToPlay (48000.0, 512);
    juce::AudioBuffer<float> buffer (ch, 512);
    juce::MidiBuffer midi;
    for (int i = 0; i < 20; ++i)
    {
        buffer.clear();
        if (argc > 3) // a loud block lights the CLIP lamp
            for (int c = 0; c < ch; ++c)
                for (int s = 0; s < 512; ++s)
                    buffer.setSample (c, s, 1.5f * std::sin ((float) s * 0.05f));
        proc.processBlock (buffer, midi);
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    editor->setSize (width, juce::roundToInt (width * (double) ReelNinePanel::designHeight / ReelNinePanel::designWidth));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat().writeImageToStream (image, stream);
    std::printf ("wrote %s (%d x %d)\n", out.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    editor.reset();
    return 0;
}
