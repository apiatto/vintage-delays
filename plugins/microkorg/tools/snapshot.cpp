// Renders the editor to a PNG: microkorg_snapshot out.png [main|library] [scale]
// Fills the panel with a made-up program (fed through the normal MIDI input path) and, for the
// library, a made-up backup. Built only with -DVDC_BUILD_DOC_TOOLS=ON.
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "microkorg-panel.png");
    const juce::String page = argc > 2 ? argv[2] : "main";
    const float scale = argc > 3 ? (float) juce::String (argv[3]).getDoubleValue() : 2.0f;

    const auto tempData = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("microkorg-snapshot-data");
    tempData.deleteRecursively();
    MkProcessor::setDataFolderForTest (tempData);

    MkProcessor proc;
    proc.stopSenderThreadForTest();
    proc.setMidiOutputForTest ([] (const juce::MidiMessage&) {});
    auto feed = [&proc] (const mk::Bytes& b) { proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); proc.applyIncomingForTest(); };

    auto set = [] (mk::Program& p, const char* id, int v) { mk::write (p, mk::params()[(size_t) MkProcessor::paramIndex (id)], v); };
    mk::Program p = mk::initProgram();
    mk::setName (p, "Polysix Pad");
    set (p, "voice", 1);
    const std::pair<const char*, int> values[] = {
        { "t1_cutoff", 72 }, { "t1_resonance", 28 }, { "t1_eg1_int", 86 }, { "t1_osc1_ctrl1", 40 }, { "t1_osc1_ctrl2", 82 }, { "t1_osc2_wave", 1 },
        { "t1_osc2_tune", 71 }, { "t1_osc2_level", 98 }, { "t1_eg1_a", 22 }, { "t1_eg1_d", 64 }, { "t1_eg1_s", 60 }, { "t1_eg1_r", 48 },
        { "t1_eg2_a", 34 }, { "t1_eg2_d", 40 }, { "t1_eg2_s", 118 }, { "t1_eg2_r", 56 }, { "t1_tune", 67 }, { "t1_vibrato", 72 },
        { "t1_lfo1_freq", 48 }, { "t1_lfo2_wave", 2 }, { "t1_lfo2_sync", 1 }, { "t1_lfo2_note", 9 }, { "t1_p1_int", 84 }, { "t1_p3_src", 0 },
        { "t1_p3_dst", 2 }, { "t1_p3_int", 76 }, { "t1_p4_int", 100 }, { "mod_speed", 30 }, { "mod_depth", 50 }, { "delay_sync", 1 },
        { "delay_depth", 36 }, { "eq_hi_gain", 67 }, { "eq_hi_freq", 22 }, { "eq_lo_freq", 15 }, { "arp_range", 1 }, { "arp_on", 1 },
        { "arp_step2", 0 }, { "arp_step5", 0 }, { "arp_last", 5 }, { "t1_unison_detune", 10 }, { "t1_eg1_reset", 1 } };
    for (const auto& kv : values)
        set (p, kv.first, kv.second);
    for (int i = 0; i < 4; ++i)
        set (p, ("t2_p" + std::to_string (i + 1) + "_int").c_str(), 64);
    proc.requestGet();
    proc.runSenderTick (1.0);
    feed (mk::currentProgramDump (0, p));
    feed ({ 0xc0, 0x00 });   // never parsed as SysEx: harmless

    if (page == "library")
    {
        const char* names[] = { "Polysix Pad", "Acid Bass", "Vox Lead", "Ring Bell", "Sync Lead", "Wobble Bass", "Strings 80", "Vocoder 1" };
        std::vector<uint8_t> all ((size_t) (mk::programBytes * mk::numPrograms + mk::globalBytes), 0);
        for (int i = 0; i < 128; ++i)
        {
            auto q = mk::initProgram();
            mk::setName (q, std::string (names[i % 8]) + (i >= 8 ? " " + std::to_string (i / 8 + 1) : ""));
            if (i % 8 == 7)
                set (q, "voice", 2);
            std::memcpy (all.data() + i * mk::programBytes, q.data(), mk::programBytes);
        }
        all[(size_t) (mk::programBytes * mk::numPrograms + 17)] = 0x45;
        proc.requestBackup();
        proc.runSenderTick (5000.0);
        feed (mk::dump (0, mk::allDump, all.data(), all.size()));
        // A second bank on the bottom side.
        const char* other[] = { "Glass Keys", "Rubber Bass", "Hoover", "Chord Stab", "Air Pad", "Square Lead", "Perc Pluck", "Noise Sweep" };
        std::vector<uint8_t> bank ((size_t) (mk::programBytes * mk::numPrograms), 0);
        for (int i = 0; i < 128; ++i)
        {
            auto q = mk::initProgram();
            q[60] = (uint8_t) i;
            mk::setName (q, std::string (other[i % 8]) + " " + std::to_string (i / 8 + 1));
            std::memcpy (bank.data() + i * mk::programBytes, q.data(), mk::programBytes);
        }
        const auto f = tempData.getChildFile ("Banks/Demo bank.syx");
        f.getParentDirectory().createDirectory();
        const auto m = mk::dump (0, mk::programsDump, bank.data(), bank.size());
        f.replaceWithData (m.data(), m.size());
        proc.loadBank (f, 1);
        proc.copyProgram (proc.getLibrary (1).programs[3], 0, 20);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* editor = dynamic_cast<MkEditor*> (ed.get());
    editor->setScale100 (100);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    if (page == "global")
    {
        mk::Bytes g ((size_t) mk::globalBytes, 0);
        const int def[] = { 5, 77, 14, 15, 78, 82, 18, 19, 20, 21, 22, 83, 74, 71, 79, 85, 7, 10, 255, 92, 23, 24, 25, 26, 73, 75, 70, 72, 87, 27, 88, 76, 28, 29, 30, 31, 255, 12, 93, 13, 94 };
        for (int i = 0; i < mk::ccMapSize; ++i)
            g[(size_t) (mk::global::ccMap + i)] = (uint8_t) def[i];
        g[(size_t) mk::global::timbreCc] = 95; g[(size_t) mk::global::syncCc] = 90; g[(size_t) mk::global::velValue] = 100;
        g[(size_t) mk::global::velCurve] = 3; g[(size_t) mk::global::localProtect] = 0x04; g[(size_t) mk::global::clock] = 1;
        g[(size_t) mk::global::sysexFilter] = 0x80; g[(size_t) mk::global::filters] = 0x45;
        proc.readGlobal();
        proc.runSenderTick (9000.0);
        feed (mk::dump (0, mk::globalDump, g.data(), g.size()));
    }
    if (page == "library")
    {
        editor->showLibrary();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    }
    if (page == "global")
    {
        editor->showGlobal();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    }
    const auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
    juce::FileOutputStream os (out);
    if (! os.openedOk())
        return 1;
    os.setPosition (0);
    os.truncate();
    juce::PNGImageFormat().writeImageToStream (img, os);
    tempData.deleteRecursively();
    std::printf ("wrote %s\n", out.getFullPathName().toRawUTF8());
    return 0;
}
