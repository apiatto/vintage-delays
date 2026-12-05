// Renders the editor to a PNG: studio400_snapshot out.png [demo]
// "demo" fills the panel with a made-up program (Quad Delay, Stereo Reverb, Dual Chorus) for the manual.
// Built only with -DVDC_BUILD_DOC_TOOLS=ON.
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "studio400-panel.png");
    Studio400Processor proc;
    if (argc > 2 && juce::String (argv[2]) == "demo")
    {
        // The documented messages, as the unit would send them, through the normal input path.
        namespace sx = s400::sysex;
        auto msg = [] (uint8_t procedure, std::vector<int> data)
        {
            auto b = sx::header (1, procedure);
            for (auto d : data) sx::putSplit (b, d);
            return sx::finish (b);
        };
        auto feed = [&proc] (const sx::Bytes& b) { proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); };
        feed (msg (0x26, { 6, 0x0d, 0x16, 0x0c, 0x0d, 0x0c, 0x1f, 0x01, 0x01, 0x07, 0x02, 0x03, 0x03 }));
        std::vector<int> all { 6, 0x7f };
        auto module = [&all] (std::vector<int> v) { all.push_back (0); all.push_back ((int) v.size()); all.insert (all.end(), v.begin(), v.end()); };
        module ({ 1, 0x16, 3, 100, 40, 0, 70, 35, 0, 25, 50, 75, 100, 100, 157, 85, 99, 70, 206, 60, 50 });
        module ({ 1, 0x0d, 2, 100, 0, 0, 3, 45, 60, 80, 40, 100, 100 });
        module ({ 0, 0x1f, 1, 100, 60, 0, 30, 40, 1, 12, 18, 100, 157, 100, 99 });
        module ({ 0, 0, 0, 0, 0, 0, 0, 0 });
        module ({ 2 });
        module ({ 100, 100, 100, 100 });
        feed (msg (0x24, all));
        feed (msg (0x14, { 70, 55, 30, 30 }));
        proc.applyIncomingForTest();
    }
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat().writeImageToStream (image, stream);
    std::printf ("wrote %s (%d x %d)\n", out.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    editor.reset();
    return 0;
}
