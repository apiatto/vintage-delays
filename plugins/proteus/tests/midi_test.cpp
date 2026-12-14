// MIDI behaviour of the Proteus editor without hardware: the message encoding, the real RAM backup of
// Ale's 1XR (13/12/2026, firmware 2.03) and the processor against a fake output. The main points: a
// dump read and written back is byte for byte the same, values go out one at a time at MIDI speed, a
// newer value replaces one still waiting, a request waits for its answer, and STORE never writes a
// preset before the copy of the slot is saved.
#include "../Source/PluginProcessor.h"
#include <cstdio>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

struct Sink
{
    std::vector<pr::Bytes> sent;
    void operator() (const juce::MidiMessage& m) { sent.emplace_back (m.getRawData(), m.getRawData() + m.getRawDataSize()); }
};

static int idx (const char* id) { return PrProcessor::paramIndex (id); }

static std::vector<pr::Bytes> fileMessages (const char* name)
{
    juce::MemoryBlock mb;
    juce::File (PR_TESTDATA).getChildFile (name).loadFileAsData (mb);
    return pr::splitSysex (static_cast<const uint8_t*> (mb.getData()), mb.getSize());
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    // Encoding.
    {
        pr::Bytes m;
        pr::put14 (m, -1);
        CHECK (m == pr::Bytes ({ 0x7f, 0x7f }));
        CHECK (pr::get14 (m.data()) == -1);
        m.clear();
        pr::put14 (m, 300);
        CHECK (m == pr::Bytes ({ 0x2c, 0x02 }) && pr::get14 (m.data()) == 300);
        m.clear();
        pr::put14 (m, -128);
        CHECK (pr::get14 (m.data()) == -128);
        CHECK (pr::requestPreset (0, pr::xrRam) == pr::Bytes ({ 0xf0, 0x18, 0x04, 0x00, 0x00, 0x7d, 0x7f, 0xf7 }));
        CHECK (pr::requestPreset (0, pr::xrRom) == pr::Bytes ({ 0xf0, 0x18, 0x04, 0x00, 0x00, 0x7c, 0x7f, 0xf7 }));
        CHECK (pr::requestParam (0, pr::gCurrentPreset) == pr::Bytes ({ 0xf0, 0x18, 0x04, 0x00, 0x02, 0x03, 0x02, 0xf7 }));
        CHECK (pr::paramMessage (3, 80, -5) == pr::Bytes ({ 0xf0, 0x18, 0x04, 0x03, 0x03, 0x50, 0x00, 0x7b, 0x7f, 0xf7 }));
        CHECK (pr::simpleRequest (0, pr::versionRequest) == pr::Bytes ({ 0xf0, 0x18, 0x04, 0x00, 0x0a, 0xf7 }));
        CHECK (pr::presetLabel (7) == std::string ("007") || pr::presetLabel (7).find ("007") != std::string::npos);
        CHECK (pr::noteName (60) == "C3" && pr::noteName (0) == "C-2");
    }

    // The real backup: 256 blocks, all checksums right, written back identical.
    {
        const auto msgs = fileMessages ("BACKUP-RAM-2026-12-13_21-19-08.syx");
        CHECK (msgs.size() == 256);
        int ok = 0, same = 0, inRange = 0;
        const auto& ps = pr::params();
        for (size_t i = 0; i < msgs.size(); ++i)
        {
            const auto p = pr::parse (msgs[i].data(), msgs[i].size());
            if (! p || p->cmd != pr::presetData)
                continue;
            ok += (p->checksumOk && p->number == (int) i) ? 1 : 0;
            same += pr::presetMessage (p->dev, p->number, p->preset) == msgs[i] ? 1 : 0;
            bool all = true;
            for (const auto& d : ps)
            {
                const int v = p->preset[(size_t) d.num];
                if (v < d.min || v > d.max)
                {
                    all = false;
                    if (inRange >= (int) i - 3)
                        std::printf ("  preset %d: %s = %d outside %d..%d\n", p->number, d.id, v, d.min, d.max);
                }
            }
            inRange += all ? 1 : 0;
        }
        CHECK (ok == 256);
        CHECK (same == 256);
        CHECK (inRange == 256);
        // Preset 256 of the unit: the name.
        const auto one = fileMessages ("preset-256.syx");
        CHECK (one.size() == 1);
        if (one.size() == 1)
        {
            const auto p = pr::parse (one[0].data(), one[0].size());
            CHECK (p && p->checksumOk && p->number == 256 && pr::trimmed (pr::presetName (p->preset)) == "Stereo Piano");
        }
        // The version answer of the unit.
        const auto v = fileMessages ("version.syx");
        CHECK (v.size() == 1);
        if (v.size() == 1)
        {
            const auto p = pr::parse (v[0].data(), v[0].size());
            CHECK (p && p->cmd == pr::versionData && p->xr && p->version == "2.03");
        }
        // A broken checksum is seen.
        auto bad = msgs[0];
        bad[20] ^= 1;
        const auto pb = pr::parse (bad.data(), bad.size());
        CHECK (pb && ! pb->checksumOk);
        // A short block is refused.
        pr::Bytes shortMsg (msgs[0].begin(), msgs[0].begin() + 100);
        shortMsg.push_back (0xf7);
        CHECK (! pr::parse (shortMsg.data(), shortMsg.size()).has_value());
    }

    const auto tempData = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("proteus-test-data");
    tempData.deleteRecursively();
    PrProcessor::setDataFolderForTest (tempData);

    const auto backup = fileMessages ("BACKUP-RAM-2026-12-13_21-19-08.syx");
    auto presetOf = [&backup] (int n) { return pr::parse (backup[(size_t) n].data(), backup[(size_t) n].size())->preset; };

    // GET: version, then the current preset number, then that preset.
    {
        PrProcessor proc;
        proc.stopSenderThreadForTest();
        Sink sink;
        proc.setMidiOutputForTest ([&sink] (const juce::MidiMessage& m) { sink (m); });
        double t = 1000.0;
        proc.setNowForTest (t);
        auto feed = [&proc] (const pr::Bytes& b) { proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); proc.applyIncomingForTest(); };

        proc.runSenderTick (t);
        CHECK (sink.sent.empty());   // nothing goes out on its own

        proc.requestGet();
        proc.runSenderTick (t);
        CHECK (sink.sent.size() == 1 && sink.sent[0] == pr::simpleRequest (0, pr::versionRequest));
        t += 5.0;
        proc.runSenderTick (t);
        CHECK (sink.sent.size() == 1);   // waits for the answer
        proc.setNowForTest (t);
        feed (fileMessages ("version.syx")[0]);
        CHECK (proc.getUnitVersion() == "XR 2.03");
        t += 40.0;
        proc.setNowForTest (t);
        proc.runSenderTick (t);
        CHECK (sink.sent.size() == 2 && sink.sent[1] == pr::requestParam (0, pr::gBasicChannel));
        t += 10.0;
        proc.setNowForTest (t);
        feed (pr::paramMessage (0, pr::gBasicChannel, 4));
        CHECK (proc.getEditChannel() == 4);
        t += 40.0;
        proc.setNowForTest (t);
        proc.runSenderTick (t);
        CHECK (sink.sent.size() == 3 && sink.sent[2] == pr::requestParam (0, pr::gCurrentPreset));
        t += 10.0;
        proc.setNowForTest (t);
        feed (pr::paramMessage (0, pr::gCurrentPreset, 7));
        CHECK (proc.getMix()[4].preset == 7);
        t += 40.0;
        proc.setNowForTest (t);
        proc.runSenderTick (t);
        CHECK (sink.sent.size() == 4 && sink.sent[3] == pr::requestPreset (0, 7));
        t += 10.0;
        proc.setNowForTest (t);
        feed (backup[7]);
        CHECK (proc.isSoundKnown() && proc.getPresetNumber() == 7);
        CHECK (proc.getPreset() == presetOf (7));
        CHECK (proc.getPresetName() == juce::String (pr::trimmed (pr::presetName (presetOf (7)))));
        CHECK (! proc.isBusy());
        t += 100.0;
        proc.setNowForTest (t);
        proc.runSenderTick (t);
        CHECK (sink.sent.size() == 4);   // reading sends nothing back

        // A panel edit: one Parameter Value; a newer value replaces one still waiting.
        sink.sent.clear();
        const int rate = idx ("lfo1_rate");
        CHECK (rate >= 0);
        proc.setValue (rate, 10);
        proc.runSenderTick (t);
        CHECK (sink.sent.size() == 1 && sink.sent[0] == pr::paramMessage (0, pr::params()[(size_t) rate].num, 10));
        proc.setValue (rate, 11);
        proc.setValue (rate, 12);
        proc.setValue (idx ("aux_amount"), -40);
        proc.runSenderTick (t + 1.0);   // too soon after the first
        CHECK (sink.sent.size() == 1 && proc.queuedForTest() == 2);
        t += 30.0;
        proc.runSenderTick (t);
        CHECK (sink.sent.size() == 2 && sink.sent[1] == pr::paramMessage (0, pr::params()[(size_t) rate].num, 12));
        t += 30.0;
        proc.runSenderTick (t);
        CHECK (sink.sent.size() == 3 && sink.sent[2] == pr::paramMessage (0, 80, -40));
        CHECK (proc.getPreset()[80] == -40);

        // An edit on the unit's panel comes back as a value: followed, not echoed.
        sink.sent.clear();
        proc.setNowForTest (t);
        feed (pr::paramMessage (0, pr::params()[(size_t) rate].num, 33));
        CHECK (proc.getValue (rate) == 33);
        t += 100.0;
        proc.runSenderTick (t);
        CHECK (sink.sent.empty());

        // SEND: all 128 parameters, paced.
        proc.sendToUnit();
        for (int i = 0; i < 200; ++i)
        {
            t += 20.0;
            proc.runSenderTick (t);
        }
        CHECK (sink.sent.size() == 128);
        CHECK (sink.sent.size() == 128 && sink.sent[80] == pr::paramMessage (0, 80, proc.getPreset()[80]));

        // UNDO: back to the preset as read.
        proc.undoEdits();
        CHECK (proc.getPreset() == presetOf (7));
    }

    // No answer: the request gives up and the queue goes on.
    {
        PrProcessor proc;
        proc.stopSenderThreadForTest();
        Sink sink;
        proc.setMidiOutputForTest ([&sink] (const juce::MidiMessage& m) { sink (m); });
        proc.setNowForTest (0.0);
        proc.requestGet();
        double t = 100.0;
        for (int i = 0; i < 500; ++i)
        {
            t += 10.0;
            proc.setNowForTest (t);
            proc.runSenderTick (t);
            proc.applyIncomingForTest();
        }
        CHECK (sink.sent.size() == 4);   // version, basic channel, current preset, one retry: no answer
        CHECK (sink.sent.size() == 4 && sink.sent[3] == pr::requestParam (0, pr::gCurrentPreset));
        CHECK (! proc.isBusy());
        CHECK (! proc.isSoundKnown());
    }

    // STORE: read the slot, save the copy, only then write the preset, then read it back.
    {
        PrProcessor proc;
        proc.stopSenderThreadForTest();
        Sink sink;
        proc.setMidiOutputForTest ([&sink] (const juce::MidiMessage& m) { sink (m); });
        double t = 1000.0;
        proc.setNowForTest (t);
        auto feed = [&proc] (const pr::Bytes& b) { proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); proc.applyIncomingForTest(); };
        auto step = [&] (double dt) { t += dt; proc.setNowForTest (t); proc.runSenderTick (t); proc.applyIncomingForTest(); };

        proc.loadFile (juce::File (PR_TESTDATA).getChildFile ("preset-256.syx"));   // "Stereo Piano" into the editor
        CHECK (proc.getPresetName() == "Stereo Piano");
        for (int i = 0; i < 200; ++i)
            step (20.0);
        sink.sent.clear();

        proc.storePreset (300);   // ROM: refused
        step (20.0);
        CHECK (sink.sent.empty());

        const auto wanted = proc.getPreset();
        proc.storePreset (5);
        step (20.0);
        CHECK (sink.sent.size() == 1 && sink.sent[0] == pr::requestPreset (0, 5));
        step (20.0);
        CHECK (sink.sent.size() == 1);   // nothing written before the copy
        feed (backup[5]);
        step (50.0);
        step (50.0);
        CHECK (sink.sent.size() >= 2 && sink.sent[1] == pr::presetMessage (0, 5, wanted));
        juce::Array<juce::File> copies;
        tempData.getChildFile ("Before store").findChildFiles (copies, juce::File::findFiles, false, "*.syx");
        CHECK (copies.size() == 1);
        if (copies.size() == 1)
        {
            juce::MemoryBlock mb;
            copies[0].loadFileAsData (mb);
            CHECK (mb.getSize() == backup[5].size() && std::memcmp (mb.getData(), backup[5].data(), mb.getSize()) == 0);
        }
        step (100.0);
        step (100.0);
        CHECK (sink.sent.size() == 3 && sink.sent[2] == pr::requestPreset (0, 5));
        feed (pr::presetMessage (0, 5, wanted));
        step (20.0);
        CHECK (proc.getUnitLibrary()[5].valid && proc.getUnitLibrary()[5].preset == wanted);
        CHECK (! proc.isBusy());
    }

    // STORE with no answer when reading the slot: nothing is written.
    {
        PrProcessor proc;
        proc.stopSenderThreadForTest();
        Sink sink;
        proc.setMidiOutputForTest ([&sink] (const juce::MidiMessage& m) { sink (m); });
        double t = 0.0;
        proc.storePreset (9);
        for (int i = 0; i < 400; ++i)
        {
            t += 10.0;
            proc.setNowForTest (t);
            proc.runSenderTick (t);
            proc.applyIncomingForTest();
        }
        CHECK (sink.sent.size() == 1);
        for (const auto& m : sink.sent)
            CHECK (m.size() > 4 && m[4] != pr::presetData);
    }

    // BACKUP: 256 blocks into a dated file, the library filled.
    {
        tempData.deleteRecursively();
        PrProcessor proc;
        proc.stopSenderThreadForTest();
        Sink sink;
        proc.setMidiOutputForTest ([&sink] (const juce::MidiMessage& m) { sink (m); });
        double t = 10.0;
        proc.setNowForTest (t);
        proc.requestBackup();
        proc.runSenderTick (t);
        CHECK (sink.sent.size() == 1 && sink.sent[0] == pr::requestPreset (0, pr::xrRam));
        for (const auto& m : backup)
        {
            t += 140.0;
            proc.setNowForTest (t);
            proc.receiveForTest (juce::MidiMessage (m.data(), (int) m.size()));
            proc.applyIncomingForTest();
            proc.runSenderTick (t);
        }
        for (int i = 0; i < 50; ++i)
        {
            t += 100.0;
            proc.setNowForTest (t);
            proc.runSenderTick (t);
            proc.applyIncomingForTest();
        }
        juce::Array<juce::File> files;
        tempData.getChildFile ("Backups").findChildFiles (files, juce::File::findFiles, false, "Backup *.syx");
        CHECK (files.size() == 1 && ! files[0].getFileName().contains ("INCOMPLETE"));
        if (files.size() == 1)
            CHECK (files[0].getSize() == 256 * 265);
        int valid = 0;
        for (int i = 0; i < 256; ++i)
            valid += proc.getUnitLibrary()[(size_t) i].valid ? 1 : 0;
        CHECK (valid == 256);
        CHECK (proc.getUnitLibrary()[7].preset == presetOf (7));

        // The saved file reads back into a new instance's library (in a host the latest backup is
        // loaded at start; under a validator or this test nothing is read on its own).
        PrProcessor again;
        again.stopSenderThreadForTest();
        CHECK (files.size() == 1 && again.loadBackupFile (files[0]));
        CHECK (again.getUnitLibrary()[200].valid && again.getUnitLibrary()[200].preset == presetOf (200));
    }

    // MIX: the master settings of the unit (13/12/2026) fill the 16 channels; changes go out framed.
    {
        PrProcessor proc;
        proc.stopSenderThreadForTest();
        Sink sink;
        proc.setMidiOutputForTest ([&sink] (const juce::MidiMessage& m) { sink (m); });
        double t = 10.0;
        proc.setNowForTest (t);
        proc.requestMix();
        proc.runSenderTick (t);
        CHECK (sink.sent.size() == 1 && sink.sent[0] == pr::simpleRequest (0, pr::masterRequest));
        const auto master = fileMessages ("master-settings.syx");
        CHECK (master.size() == 3);
        for (const auto& m : master)
        {
            const auto p = pr::parse (m.data(), m.size());
            CHECK (p && p->cmd == pr::paramValue && p->pairs.size() > 10);
            t += 30.0;
            proc.setNowForTest (t);
            proc.receiveForTest (juce::MidiMessage (m.data(), (int) m.size()));
            proc.applyIncomingForTest();
        }
        t += 30.0;
        proc.setNowForTest (t);
        proc.runSenderTick (t);
        proc.applyIncomingForTest();
        CHECK (proc.isMixKnown() && ! proc.isBusy());
        const auto& mx = proc.getMix();
        CHECK (proc.getEditChannel() == 4);   // the dump ends with the basic channel
        CHECK (mx[0].volume == 94 && mx[0].pan == 0 && mx[0].preset == 5);
        CHECK (mx[3].volume == 95 && mx[3].pan == -7 && mx[3].preset == 70);
        CHECK (mx[13].pan == 7 && mx[13].preset == 0);
        CHECK (mx[15].enable == 0 && mx[14].enable == 1);
        CHECK (mx[0].out == 0 && mx[9].out == 1 && mx[15].out == 2);

        // Volume of channel 2 (not the edit channel): 256 = 1, 257, 256 = 4.
        sink.sent.clear();
        proc.setMixValue (1, PrProcessor::MixField::volume, 100);
        proc.setMixValue (1, PrProcessor::MixField::volume, 101);   // replaces the one waiting
        for (int i = 0; i < 20; ++i) { t += 20.0; proc.runSenderTick (t); }
        CHECK (sink.sent.size() == 3);
        if (sink.sent.size() == 3)
        {
            CHECK (sink.sent[0] == pr::paramMessage (0, pr::gBasicChannel, 1));
            CHECK (sink.sent[1] == pr::paramMessage (0, pr::gChanVolume, 101));
            CHECK (sink.sent[2] == pr::paramMessage (0, pr::gBasicChannel, 4));
        }
        // Output of channel 16: one parameter of its own.
        sink.sent.clear();
        proc.setMixValue (15, PrProcessor::MixField::out, 1);
        for (int i = 0; i < 5; ++i) { t += 20.0; proc.runSenderTick (t); }
        CHECK (sink.sent.size() == 1 && sink.sent[0] == pr::paramMessage (0, pr::gChanOut + 15, 1));
        // Preset of the edit channel: no framing, then the preset is read.
        sink.sent.clear();
        proc.setMixValue (4, PrProcessor::MixField::preset, 12);
        for (int i = 0; i < 5; ++i) { t += 20.0; proc.runSenderTick (t); }
        CHECK (sink.sent.size() == 2 && sink.sent[0] == pr::paramMessage (0, pr::gCurrentPreset, 12) && sink.sent[1] == pr::requestPreset (0, 12));
        proc.setNowForTest (t);
        proc.receiveForTest (juce::MidiMessage (backup[12].data(), (int) backup[12].size()));
        proc.applyIncomingForTest();
        CHECK (proc.getPresetNumber() == 12 && proc.getPreset() == presetOf (12));
        // Another edit channel: 256, then its preset is read.
        sink.sent.clear();
        for (int i = 0; i < 20; ++i) { t += 100.0; proc.setNowForTest (t); proc.runSenderTick (t); proc.applyIncomingForTest(); }
        proc.setEditChannel (0);
        for (int i = 0; i < 3; ++i) { t += 20.0; proc.runSenderTick (t); }
        CHECK (proc.getEditChannel() == 0);
        CHECK (sink.sent.size() == 2 && sink.sent[0] == pr::paramMessage (0, pr::gBasicChannel, 0) && sink.sent[1] == pr::requestParam (0, pr::gCurrentPreset));
    }

    // State: the image and the preset number survive a save and reload, nothing goes out on load.
    {
        PrProcessor a;
        a.stopSenderThreadForTest();
        a.loadFile (juce::File (PR_TESTDATA).getChildFile ("preset-256.syx"));
        juce::MemoryBlock st;
        a.getStateInformation (st);
        PrProcessor b;
        b.stopSenderThreadForTest();
        Sink sink;
        b.setMidiOutputForTest ([&sink] (const juce::MidiMessage& m) { sink (m); });
        b.setStateInformation (st.getData(), (int) st.getSize());
        b.applyIncomingForTest();
        for (int i = 0; i < 20; ++i)
            b.runSenderTick (1000.0 + i * 20.0);
        CHECK (b.getPreset() == a.getPreset());
        CHECK (sink.sent.empty());   // total recall is off by default
    }

    tempData.deleteRecursively();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
