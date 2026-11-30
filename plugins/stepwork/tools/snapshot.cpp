// Renders the editor with a demo pattern to a PNG: stepwork_snapshot out.png [scale]
// Built only with -DVDC_BUILD_DOC_TOOLS=ON.
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "stepwork-panel.png");
    const float scale = argc > 2 ? (float) std::atof (argv[2]) : 2.0f;

    StepworkProcessor proc;
    auto& s = proc.store;
    using namespace stepwork;
    const char* demo[] = {
        "3.....2...3.....", "....3.......3...", "2.1213.12.2131.1", "...2.......2....",
        "................", "................", "................", "................",
        "................", "..............23", "................", "3...............",
        "................", "...2......2.....", "......1.......2.", "............2..3" };
    for (int r = 0; r < 16; ++r)
        for (int st = 0; st < 16; ++st)
            if (demo[r][st] != '.')
                s.setCell (0, varA, r, st, (uint8_t) (demo[r][st] - '0'));
    s.setCell (0, varA, 1, 12, 3 | flamBit);
    s.setCell (1, varA, 0, 0, 3);
    s.setCell (2, varA, 0, 0, 3);
    s.setMuted (4, true);

    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat().writeImageToStream (image, stream);
    std::printf ("wrote %s (%d x %d)\n", out.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    editor.reset();
    return 0;
}
