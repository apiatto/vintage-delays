// Renders the editor to a PNG: d10_snapshot out.png [demo]
// "demo" fills the panel with a made-up tone and patch, fed through the normal MIDI input path.
// Built only with -DVDC_BUILD_DOC_TOOLS=ON.
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "d10-panel.png");
    const bool browserShot = argc > 2 && juce::String (argv[2]) == "browser";
    const auto tempData = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("d10-snapshot-data");
    if (browserShot)
    {
        // A made-up backup, so the BROWSER window has names to show.
        namespace sx = d10::sysex;
        tempData.deleteRecursively();
        const auto folder = tempData.getChildFile ("Backup 2026-01-01 00-00-00");
        folder.createDirectory();
        juce::MemoryBlock mb;
        auto add = [&mb] (const sx::Bytes& b) { mb.append (b.data(), b.size()); };
        const char* names[] = { "Fantasia       ", "Pizz Strings   ", "Timbass        ", "Brass Section  ",
                                "Glass Pad Split", "Slap Bass      ", "Choir Pad      ", "Synth Lead     " };
        for (int n = 0; n < 128; ++n)
        {
            d10::Patch p {};
            const auto name = juce::String (names[n % 8]).trimEnd() + " " + juce::String (n / 8 + 1);
            for (int i = 0; i < 16; ++i)
                p[(size_t) (d10::patchOff::name + i)] = (uint8_t) (i < name.length() ? name[i] : ' ');
            add (sx::dataSet (0x10, sx::patchMemory + n * 38, p.data(), p.size()));
            const uint8_t timbre[8] = { (uint8_t) (n % 3), (uint8_t) (n % 64), 24, 50, 12, 0, 1, 0 };
            add (sx::dataSet (0x10, sx::timbreMemory + n * 8, timbre, 8));
        }
        for (int s = 0; s < 64; ++s)
        {
            auto t = d10::initTone();
            d10::setToneName (t, ("User Tone " + juce::String (s + 1)).toRawUTF8());
            for (auto& m : sx::dataSetChunks (0x10, sx::toneMemorySlot (s), t.data(), t.size()))
                add (m);
        }
        folder.getChildFile ("D-10 backup.syx").replaceWithData (mb.getData(), mb.getSize());
        D10Processor::setDataFolderForTest (tempData);
    }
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
    const bool systemShot = argc > 2 && juce::String (argv[2]) == "system";
    if (systemShot)
    {
        uint8_t sys[D10Processor::systemBytes] {};
        sys[0] = 63; sys[1] = 2; sys[2] = 4; sys[3] = 5;
        const uint8_t reserve[9] = { 4, 4, 4, 4, 4, 4, 0, 0, 8 };
        for (int i = 0; i < 9; ++i) sys[D10Processor::sysReserve + i] = reserve[i];
        for (int i = 0; i < 9; ++i) sys[D10Processor::sysLevel + i] = 80;
        for (int i = 0; i < 8; ++i) sys[D10Processor::sysPan + i] = (uint8_t) (i * 2);
        const auto m = d10::sysex::dataSet (0x10, d10::sysex::systemArea, sys, sizeof (sys));
        proc.receiveForTest (juce::MidiMessage (m.data(), (int) m.size()));
        proc.applyIncomingForTest();
    }
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    if (systemShot)
    {
        std::function<void (juce::Component&)> show = [&show] (juce::Component& parent)
        {
            for (auto* c : parent.getChildren())
            {
                if (auto* sp = dynamic_cast<SystemPanel*> (c))
                {
                    sp->setVisible (true);
                    sp->toFront (false);
                    sp->refresh();
                }
                show (*c);
            }
        };
        show (*editor);
    }
    if (browserShot)
    {
        std::function<void (juce::Component&)> click = [&click] (juce::Component& parent)
        {
            for (auto* c : parent.getChildren())
            {
                if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && b->getButtonText() == "BROWSER")
                    b->triggerClick();
                click (*c);
            }
        };
        click (*editor);
    }
    if (argc > 3)
        editor->setSize (juce::String (argv[3]).getIntValue(), juce::roundToInt (juce::String (argv[3]).getIntValue() * 950.0 / 1480.0));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat().writeImageToStream (image, stream);
    std::printf ("wrote %s (%d x %d)\n", out.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    editor.reset();
    if (browserShot)
        tempData.deleteRecursively();
    return 0;
}
