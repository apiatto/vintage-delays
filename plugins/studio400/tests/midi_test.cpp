// MIDI behaviour of the Studio 400 editor without hardware: message builders, the parser on the
// documented layouts, and the GET / edit flow of the processor against a fake output.
#include "../Source/PluginProcessor.h"
#include <cstdio>

namespace sx = s400::sysex;

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static sx::Bytes msg (int ch, uint8_t procedure, std::vector<int> data)
{
    auto b = sx::header (ch, procedure);
    for (auto d : data) sx::putSplit (b, d);
    return sx::finish (b);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    // Builders
    CHECK ((sx::simple (1, 0x25) == sx::Bytes { 0xf0, 0x00, 0x00, 0x10, 0x00, 0x47, 0x25, 0xf7 }));
    CHECK ((sx::requestAllParams (3) == sx::Bytes { 0xf0, 0x00, 0x00, 0x10, 0x02, 0x47, 0x23, 0x00, 0x7f, 0xf7 }));
    CHECK ((sx::setParam (1, 2, 0x0b, 0xc8) == sx::Bytes { 0xf0, 0x00, 0x00, 0x10, 0x00, 0x47, 0x18, 0x00, 0x02, 0x00, 0x0b, 0x01, 0x48, 0xf7 }));
    CHECK ((sx::selectProgram (1, 1, 149) == sx::Bytes { 0xf0, 0x00, 0x00, 0x10, 0x00, 0x47, 0x1f, 0x00, 0x01, 0x01, 0x15, 0xf7 }));
    CHECK ((sx::keyScan (1, 0x09) == sx::Bytes { 0xf0, 0x00, 0x00, 0x10, 0x00, 0x47, 0x54, 0x09, 0xf7 }));
    CHECK (s400::findFx (0x83) != nullptr && s400::findFx (0x2b)->numParams == 31);

    // Parser: 26h and 24h as documented
    auto cfg = sx::parse (msg (1, 0x26, { 2, 0x0d, 0x83, 0x01, 0x01 }));
    CHECK (cfg.kind == sx::Parsed::Kind::config && cfg.layoutOk && cfg.modules.size() == 2 && cfg.modules[0].effectId == 0x83);
    auto all = sx::parse (msg (1, 0x24, { 2, 0x7f, 0, 3, 1, 2, 200, 1, 2, 9, 8 }));
    CHECK (all.kind == sx::Parsed::Kind::allParams && all.layoutOk && all.modules.size() == 2);
    CHECK (all.modules[0].values == (std::vector<int> { 1, 2, 200 }) && all.modules[1].values == (std::vector<int> { 9, 8 }));
    auto bad = sx::parse (msg (1, 0x24, { 2, 0x7f, 0, 3, 1, 2 }));
    CHECK (! bad.layoutOk);
    auto prg = sx::parse (msg (1, 0x42, { 0, 1, 0, 0, 0x0a, 6, 2, 0x0c, 0x10, 0, 2, 0x22, 0x24, 'H', 'i', 0, 7 }));
    CHECK (prg.kind == sx::Parsed::Kind::program && prg.name == "Hi" && prg.modules.size() == 2);

    // Processor: GET flow and edit
    Studio400Processor proc;
    proc.stopSenderThreadForTest();
    std::vector<sx::Bytes> sent;
    proc.setMidiOutputForTest ([&sent] (const juce::MidiMessage& m)
                               { sent.emplace_back (m.getRawData(), m.getRawData() + m.getRawDataSize()); });
    auto feed = [&proc] (const sx::Bytes& b) { proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); proc.applyIncomingForTest(); };
    double t = 1000.0;
    auto drain = [&] { for (int i = 0; i < 50; ++i) proc.runSenderTick (t += 25.0); };

    proc.setSysexChannel (1);
    proc.requestGet();
    drain();
    CHECK (sent.size() == 2 && sent[0][6] == 0x25 && sent[1][6] == 0x13);
    feed (msg (1, 0x26, { 2, 0x0d, 0x16, 0x01, 0x01 }));
    drain();
    CHECK (sent.size() == 3 && sent[2] == sx::requestAllParams (1));
    feed (msg (1, 0x24, { 2, 0x7f, 0, 4, 1, 0x16, 0, 100, 0, 2, 5, 6 }));
    CHECK (proc.getModules().size() == 2 && proc.isLayoutConfirmed());
    CHECK (proc.getModules()[0].fx() != nullptr && juce::String (proc.getModules()[0].fx()->name) == "Quad Dly(700ms)");
    CHECK (proc.getModules()[0].values[3] == 100);

    sent.clear();
    for (int v = 10; v <= 60; v += 10)
        proc.setValue (0, 3, v);   // dragging: only the newest value goes out
    drain();
    CHECK (sent.size() == 1 && sent[0] == sx::setParam (1, 0, 3, 60));

    // The unit answers on another channel: the editor follows it.
    feed (msg (5, 0x14, { 70, 70, 30, 100 }));
    CHECK (proc.getSysexChannel() == 5 && proc.getInputLevels()[3] == 100);

    // An unknown answer is kept in the log.
    CHECK (proc.getLogCount() == 3);


    // Real replies captured from Ale's unit on 5/12/2026 (User 1 after the factory reset).
    {
        const uint8_t r26[] = { 0xF0, 0x00, 0x00, 0x10, 0x00, 0x47, 0x26, 0x00, 0x07, 0x00, 0x0C, 0x00, 0x0C, 0x00, 0x0C, 0x00, 0x10, 0x00, 0x0C, 0x00, 0x15, 0x00, 0x0C, 0x00, 0x20, 0x00, 0x01, 0x00, 0x01, 0x00, 0x0A, 0x00, 0x5A, 0x00, 0x05, 0x00, 0x77, 0xF7 };
        auto c = sx::parse (r26, sizeof (r26));
        CHECK (c.kind == sx::Parsed::Kind::config && c.layoutOk && c.modules.size() == 7);
        CHECK (c.modules[0].classId == 0x0c && c.modules[0].effectId == 0x0c && c.modules[6].effectId == 0x77);
        const uint8_t r24[] = { 0xF0, 0x00, 0x00, 0x10, 0x00, 0x47, 0x24, 0x00, 0x07, 0x00, 0x7F, 0x00, 0x00, 0x00, 0x19, 0x00, 0x01, 0x00, 0x22, 0x00, 0x00, 0x00, 0x19, 0x00, 0x64, 0x00, 0x63, 0x00, 0x28, 0x00, 0x28, 0x00, 0x06, 0x00, 0x00, 0x00, 0x1D, 0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0x1E, 0x00, 0x02, 0x00, 0x07, 0x00, 0x1E, 0x00, 0x02, 0x00, 0x07, 0x00, 0x0A, 0x00, 0x0A, 0x00, 0x0A, 0x00, 0x0A, 0x00, 0x01, 0x00, 0x0C, 0x00, 0x01, 0x00, 0x24, 0x00, 0x06, 0x00, 0x23, 0x00, 0x64, 0x00, 0x63, 0x00, 0x00, 0x00, 0x0B, 0x00, 0x64, 0x00, 0x13, 0x00, 0x0F, 0x00, 0x0F, 0x00, 0x02, 0x00, 0x10, 0x00, 0x01, 0x00, 0x18, 0x00, 0x00, 0x00, 0x23, 0x00, 0x64, 0x00, 0x63, 0x00, 0x02, 0x01, 0x3C, 0x00, 0x77, 0x00, 0x00, 0x00, 0x32, 0x00, 0x64, 0x00, 0x4B, 0x00, 0x05, 0x00, 0x32, 0x01, 0x41, 0x00, 0x03, 0x00, 0x15, 0x00, 0x01, 0x00, 0x07, 0x00, 0x03, 0x00, 0x32, 0x00, 0x64, 0x00, 0x63, 0x00, 0x22, 0x00, 0x28, 0x00, 0x00, 0x00, 0x6E, 0x01, 0x01, 0x01, 0x34, 0x01, 0x16, 0x00, 0x55, 0x00, 0x00, 0x00, 0x55, 0x00, 0x3B, 0x00, 0x55, 0x01, 0x0B, 0x00, 0x55, 0x01, 0x46, 0x00, 0x04, 0x00, 0x40, 0x01, 0x7F, 0x01, 0x7F, 0x00, 0x00, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x00, 0x00, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x00, 0x00, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x00, 0x00, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x00, 0x00, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x00, 0x00, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x00, 0x00, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x00, 0x00, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x01, 0x7F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x5E, 0x00, 0x00, 0x00, 0x5E, 0x00, 0x00, 0x00, 0x64, 0x00, 0x00, 0x00, 0x05, 0x00, 0x01, 0x00, 0x06, 0x00, 0x06, 0x00, 0x02, 0x00, 0x03, 0x00, 0x32, 0xF7 };
        auto a = sx::parse (r24, sizeof (r24));
        CHECK (a.kind == sx::Parsed::Kind::allParams && a.requested == 0x7f && a.modules.size() == 7);
        CHECK (a.modules[0].values.size() == 25 && a.modules[0].values[3] == 25 && a.modules[0].values[5] == 99);
        CHECK (a.modules[2].values.size() == 16 && a.modules[2].values[6] == 0x02 && a.modules[2].values[7] == 0xbc);
        CHECK (a.modules[2].values[8] == 119);   // feedback +20 shown as raw - 99
        // Values by parameter number, as the display shows them.
        proc.receiveForTest (juce::MidiMessage (r26, (int) sizeof (r26)));
        proc.applyIncomingForTest();
        proc.receiveForTest (juce::MidiMessage (r24, (int) sizeof (r24)));
        proc.applyIncomingForTest();
        const auto* dly = proc.getModules()[2].fx();
        CHECK (proc.getValue (2, 6) == 700 && proc.getValue (2, 7) == 119);
        CHECK (s400::formatValue (s400::kindIn (dly, 7, 16), 119) == "+20");
        CHECK (s400::formatValue (s400::kindIn (dly, 6, 16), 700) == "700 ms");
        CHECK (s400::formatValue (s400::kindIn (dly, 12, 16), proc.getValue (2, 12)) == "-94");
        // Reverb crossover (captured: X-Over Type 00 = LP, Frequency 1Dh = 20kHz).
        const auto* rvb = s400::findFx (0x0c);
        CHECK (s400::formatValue (s400::kindIn (rvb, 9, 25), 0) == "LP");
        CHECK (s400::formatValue (s400::kindIn (rvb, 10, 25), 0x1d) == "20kHz");
        CHECK (s400::formatValue (s400::kindIn (rvb, 11, 25), 1) == "On");
        const auto* gated = s400::findFx (0x10);
        CHECK (s400::formatValue (s400::kindIn (gated, 7, 12), 11) == "300 ms");
        CHECK (s400::formatValue (s400::kindIn (gated, 9, 12), 19) == "8kHz");
        CHECK (s400::formatValue (s400::kindIn (gated, 6, 12), 2) == "Decay Lin");
        CHECK (s400::kindIn (s400::findFx (0x0a), 6, 12) == s400::ValueKind::reverbType);
        CHECK (s400::defaultName (0x0c, 0) == "BrightHall" && s400::defaultName (0x15, 0) == "PingPong1" && s400::defaultName (0x0c, 0xff) == "Custom");
        CHECK (s400::formatValue (s400::ValueKind::inMode, 6) == "7 Quad Mono" && s400::formatValue (s400::ValueKind::inMode, 8) == "9 Dual Stereo2");
        CHECK (s400::formatValue (s400::ValueKind::outMode, 3) == "4 Stereo" && s400::formatValue (s400::ValueKind::outMode, 7) == "8 Dual Stereo1");
        CHECK (s400::kindOf ("80Hz") == s400::ValueKind::dB12 && s400::formatValue (s400::ValueKind::dB12, 12) == "0 dB" && s400::formatValue (s400::ValueKind::dB12, 24) == "+12 dB");
        CHECK (s400::kindOf ("ShftA") == s400::ValueKind::semitones && s400::formatValue (s400::ValueKind::semitones, 12) == "-12 st");
        CHECK (s400::kindOf ("DetnC") == s400::ValueKind::signed50 && s400::kindOf ("Band1 Freq") == s400::ValueKind::raw && s400::rangeOf (s400::ValueKind::plusOne).hi == 255);
        CHECK (s400::formatValue (s400::kindIn (dly, 11, 16), proc.getValue (2, 11)) == "75%");
        CHECK (s400::formatValue (s400::kindIn (proc.getModules()[0].fx(), 8, 25), proc.getValue (0, 8)) == "7");
        CHECK (s400::formatValue (s400::kindIn (proc.getModules()[0].fx(), 0, 25), proc.getValue (0, 0)) == "On");
        // 18h addresses bytes: Delay Time goes out as two messages (offsets 6 and 7), Feedback at offset 8.
        {
            std::vector<sx::Bytes> out;
            proc.setMidiOutputForTest ([&out] (const juce::MidiMessage& mm) { out.emplace_back (mm.getRawData(), mm.getRawData() + mm.getRawDataSize()); });
            proc.setValue (2, 6, 450);
            proc.setValue (2, 7, 99 + 35);
            for (int t = 0; t < 10; ++t) proc.runSenderTick (1.0e9 + t * 1000.0);
            CHECK (out.size() == 3);
            if (out.size() == 3)
            {
                CHECK (out[0] == sx::setParam (0, 2, 6, 0x01) || out[0] == sx::setParam (1, 2, 6, 0x01));
                CHECK (out[1] == sx::setParam (0, 2, 7, 0xc2) || out[1] == sx::setParam (1, 2, 7, 0xc2));
                CHECK (out[2] == sx::setParam (0, 2, 8, 134) || out[2] == sx::setParam (1, 2, 8, 134));
            }
            proc.setValue (2, 6, 5000);
            CHECK (proc.getValue (2, 6) == 700);   // the type's longest delay
        }
        // Mac library: save, open, and send only when the unit has the same effects.
        {
            const auto f = juce::File::createTempFile ("s400.syx");
            CHECK (proc.saveProgramFile (f));
            std::vector<sx::Bytes> out;
            proc.setMidiOutputForTest ([&out] (const juce::MidiMessage& mm) { out.emplace_back (mm.getRawData(), mm.getRawData() + mm.getRawDataSize()); });
            CHECK (proc.openProgramFile (f));
            for (int t = 0; t < 400; ++t) proc.runSenderTick (2.0e9 + t * 1000.0);
            size_t total = 0;
            for (const auto& m : proc.getModules()) total += m.values.size();
            CHECK (out.size() == total && proc.getValue (2, 6) == 700);
            f.deleteFile();
        }
        // Presets: the name carries the unit program it came from; recall with the same effects sends the values.
        {
            int b = 0, n = 0; juce::String name;
            Studio400Processor::parseOrigin ("U041 Mono Delay Triplet", b, n, name);
            CHECK (b == 0 && n == 40 && name == "Mono Delay Triplet");
            Studio400Processor::parseOrigin ("My reverb", b, n, name);
            CHECK (b == -1 && n == -1 && name == "My reverb");
            const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("s400presets");
            dir.createDirectory();
            const auto f = dir.getChildFile ("U001 Test.syx");
            CHECK (proc.saveProgramFile (f));
            std::vector<sx::Bytes> out;
            proc.setMidiOutputForTest ([&out] (const juce::MidiMessage& mm) { out.emplace_back (mm.getRawData(), mm.getRawData() + mm.getRawDataSize()); });
            CHECK (proc.recallPreset (f));
            for (int t = 0; t < 400; ++t) proc.runSenderTick (2.5e9 + t * 1000.0);
            size_t total = 0;
            for (const auto& m : proc.getModules()) total += m.values.size();
            CHECK (out.size() == total && proc.getProgramName() == "Test");
            dir.deleteRecursively();
        }
        // IMPORT: each program is loaded, read (GET after a pause) and saved as "U00n name.syx".
        {
            std::vector<sx::Bytes> out;
            proc.setMidiOutputForTest ([&out] (const juce::MidiMessage& mm) { out.emplace_back (mm.getRawData(), mm.getRawData() + mm.getRawDataSize()); });
            const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("s400import");
            tmp.deleteRecursively();
            proc.setDataFolderForTest (tmp);   // never write test files into the real Documents folder
            proc.startImport (0, 1, 0);
            CHECK (proc.isImporting());
            // First the edit buffer is read and kept in "Before import".
            proc.receiveForTest (juce::MidiMessage (r26, (int) sizeof (r26)));
            proc.applyIncomingForTest();
            proc.receiveForTest (juce::MidiMessage (r24, (int) sizeof (r24)));
            proc.applyIncomingForTest();
            for (int step = 0; step < 2; ++step)
            {
                juce::Thread::sleep (1100);
                proc.applyIncomingForTest();          // the timer asks for the values now
                proc.receiveForTest (juce::MidiMessage (r26, (int) sizeof (r26)));
                proc.applyIncomingForTest();
                proc.receiveForTest (juce::MidiMessage (r24, (int) sizeof (r24)));
                proc.applyIncomingForTest();
            }
            CHECK (! proc.isImporting() && proc.getImportDone() == 2);
            int saved = 0;
            for (const auto& p : proc.listPresets())
                if (p.file.getParentDirectory().getFileName().startsWith ("From the unit") && (p.number == 0 || p.number == 1)) ++saved;
            CHECK (saved == 2);
            int before = 0;
            for (const auto& p : proc.listPresets())
                if (p.file.getParentDirectory().getFileName() == "Before import") ++before;
            CHECK (before == 1);
            tmp.deleteRecursively();
        }
        // Automation slots: Auto 1 on Delay Time (two bytes), set by the host, sent to the unit.
        {
            std::vector<sx::Bytes> out;
            proc.setMidiOutputForTest ([&out] (const juce::MidiMessage& mm) { out.emplace_back (mm.getRawData(), mm.getRawData() + mm.getRawDataSize()); });
            for (int t = 0; t < 400; ++t) proc.runSenderTick (3.0e9 + t * 1000.0);
            out.clear();
            proc.assignAuto (0, 2, 6);
            CHECK (proc.autoSlotOf (2, 6) == 0);
            CHECK (std::abs (proc.getAutoParameter (0)->get() - (float) proc.getValue (2, 6) / 700.0f) < 0.01f);
            proc.getAutoParameter (0)->setValueNotifyingHost (0.5f);
            proc.applyAutomationForTest();
            for (int t = 0; t < 10; ++t) proc.runSenderTick (4.0e9 + t * 1000.0);
            CHECK (proc.getValue (2, 6) == 350 && out.size() == 2);
            // Turning the knob in the editor moves the slot too.
            proc.setValue (2, 6, 700);
            CHECK (std::abs (proc.getAutoParameter (0)->get() - 1.0f) < 0.001f);
            proc.assignAuto (0, -1, -1);
            CHECK (proc.autoSlotOf (2, 6) == -1);
            // Two-byte jumps never pass through a value over the delay maximum (the unit drops those):
            // 255 (00 FF) -> 512 (02 00): high byte first would give 02 FF = 767 > 700, so low byte goes first.
            proc.setValue (2, 6, 255);
            for (int t = 0; t < 10; ++t) proc.runSenderTick (5.0e9 + t * 1000.0);
            out.clear();
            proc.setValue (2, 6, 512);
            for (int t = 0; t < 10; ++t) proc.runSenderTick (6.0e9 + t * 1000.0);
            CHECK (out.size() == 2 && out[0] == sx::setParam (1, 2, 7, 0x00) && out[1] == sx::setParam (1, 2, 6, 0x02));
            // The final value goes out once more when the edit settles (the unit may drop a 18h while busy).
            out.clear();
            proc.resendSettled (juce::Time::getMillisecondCounterHiRes() + 1000.0);
            for (int t = 0; t < 10; ++t) proc.runSenderTick (6.5e9 + t * 1000.0);
            CHECK (out.size() == 2 && out[0] == sx::setParam (1, 2, 6, 0x02) && out[1] == sx::setParam (1, 2, 7, 0x00));
            // Same high byte: only the low byte is sent.
            out.clear();
            proc.setValue (2, 6, 520);
            for (int t = 0; t < 10; ++t) proc.runSenderTick (7.0e9 + t * 1000.0);
            CHECK (out.size() == 1 && out[0] == sx::setParam (1, 2, 7, 520 & 0xff));
            proc.setValue (2, 6, 700);
            for (int t = 0; t < 10; ++t) proc.runSenderTick (8.0e9 + t * 1000.0);
        }
        // Tempo sync: Delay Time of the Dual Dly (700 ms) follows the song tempo.
        {
            CHECK (proc.delayTimeParam (2) == 6 && proc.delayTimeParam (0) == -1);
            proc.setHostBpmForTest (120.0);
            proc.setSyncDivision (2, 6);   // 1/4
            proc.applySyncForTest();
            CHECK (proc.getValue (2, 6) == 500);
            proc.setHostBpmForTest (90.0);
            proc.setSyncDivision (2, 10);  // 1/8T at 90 BPM = 222 ms
            proc.applySyncForTest();
            CHECK (proc.getValue (2, 6) == 222);
            proc.setSyncDivision (2, 3);   // 1/2 at 90 BPM = 1333 ms: longer than 700, held at 700
            proc.applySyncForTest();
            CHECK (proc.getValue (2, 6) == 700);
            proc.setSyncDivision (2, 0);
            // The last tempo is kept in the project, so sync works before Logic plays again.
            juce::MemoryBlock mb;
            proc.getStateInformation (mb);
            proc.setHostBpmForTest (0.0);
            proc.setStateInformation (mb.getData(), (int) mb.getSize());
            CHECK (std::abs (proc.getHostBpm() - 90.0) < 0.01);
        }
    }

    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
