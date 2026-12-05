// Renders the editor to a PNG: d10_snapshot out.png [demo]
// "demo" fills the panel with a made-up tone and patch, fed through the normal MIDI input path.
// Built only with -DVDC_BUILD_DOC_TOOLS=ON.
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "d10-panel.png");
    D10Processor proc;
    if (argc > 2 && juce::String (argv[2]) == "demo")
    {
        namespace sx = d10::sysex;
        namespace pp = d10::partial;
        auto t = d10::initTone();
        d10::setToneName (t, "Glass Pad");
        t[d10::common::structure12] = 2;   // P + S
        t[d10::common::structure34] = 1;   // S + ring
        t[d10::common::mute] = 0x07;
        auto set = [&t] (int p, int off, int v) { t[(size_t) (d10::partialBase (p) + off)] = (uint8_t) v; };
        set (0, pp::waveform, 0); set (0, pp::pcmWave, 32); set (0, pp::tvaLevel, 88); set (0, pp::tvaVelo, 62);
        set (0, pp::tvaT1, 2); set (0, pp::tvaT2, 45); set (0, pp::tvaT3, 60); set (0, pp::tvaT4, 28);
        set (0, pp::tvaL1, 100); set (0, pp::tvaL2, 70); set (0, pp::tvaSustain, 50); set (0, pp::tvaBiasPoint1, 39);
        set (0, pp::penvT1, 12); set (0, pp::penvT2, 30); set (0, pp::penvT3, 22); set (0, pp::penvT4, 40);
        set (0, pp::penvL0, 58); set (0, pp::penvL1, 46); set (0, pp::lfoRate, 32); set (0, pp::modSens, 20);
        set (1, pp::waveform, 1); set (1, pp::cutoff, 60); set (1, pp::resonance, 6);
        set (2, pp::waveform, 0); set (2, pp::pulseWidth, 40);
        auto feed = [&proc] (const sx::Bytes& b) { proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); };
        for (auto& m : sx::dataSetChunks (0x10, sx::toneTemp (0), t.data(), t.size()))
            feed (m);
        d10::Patch p {};
        const char* name = "Glass Pad Split ";
        for (int i = 0; i < 16; ++i) p[(size_t) (d10::patchOff::name + i)] = (uint8_t) name[i];
        p[d10::patchOff::keyMode] = 1; p[d10::patchOff::upperGroup] = 2; p[d10::patchOff::lowerGroup] = 1; p[d10::patchOff::lowerNumber] = 32;
        p[d10::patchOff::reverbMode] = 2; p[d10::patchOff::reverbTime] = 4; p[d10::patchOff::reverbLevel] = 4;
        p[d10::patchOff::balance] = 62; p[d10::patchOff::level] = 80;
        feed (sx::dataSet (0x10, sx::patchTemp, p.data(), p.size()));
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
