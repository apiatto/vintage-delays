// MIDI behaviour of the S-550 editor without hardware: the processor against a fake output and a simulated
// unit that answers RQ1 like Ale's S-550 does (DT1 of 128 nibbles). Main points: nothing goes out until asked,
// a panel change is one two-nibble DT1 at the right address, a newer value replaces one still waiting, a request
// waits for its answer, GET ALL fills the image and writes a backup, the editor never writes function, MIDI or
// wave data, and a scene file saved and loaded again gives the same memory.
#include "../Source/PluginProcessor.h"
#include <cstdio>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

struct Sink
{
    std::vector<s5::Bytes> sent;
    void operator() (const juce::MidiMessage& m) { sent.emplace_back (m.getRawData(), m.getRawData() + m.getRawDataSize()); }
};

static int idx (const char* id) { return S5Processor::paramIndex (id); }

// A simulated unit: a byte image of the parameter areas and the DT1 answers to an RQ1.
struct FakeUnit
{
    std::vector<uint8_t> patches = std::vector<uint8_t> (32 * 256, 0), tones = std::vector<uint8_t> (64 * 128, 0),
                         function = std::vector<uint8_t> (512, 0), midi = std::vector<uint8_t> (256, 0);

    FakeUnit()
    {
        auto name = [] (uint8_t* p, const char* s, int len) { for (int i = 0; i < len; ++i) p[i] = (uint8_t) (*s ? *s++ : ' '); };
        for (int n = 0; n < 32; ++n) name (&patches[(size_t) n * 256], "", 12);
        for (int n = 0; n < 64; ++n) name (&tones[(size_t) n * 128], "", 8);
        name (&patches[0], "D50 Monster", 12);
        name (&tones[0], "0R Xpres", 8);
        name (&tones[9 * 128], "EP Gen.", 8);
        for (int n = 1; n <= 6; ++n) name (&tones[(size_t) n * 128], "Drum", 8);   // named, used only by the drum-kit test
        tones[0x0c] = 78;            // orig key
        tones[0x25] = (uint8_t) -9;  // fine tune
        tones[0x47] = 127;           // level
        tones[0x13] = 0; tones[0x14] = 0x74; tones[0x15] = 0xec;   // end 29932
        patches[0x0f] = 3;           // key mode V-Mix
        for (int k = 0; k < 109; ++k) patches[(size_t) (0x11 + k)] = (uint8_t) (k < 50 ? 0 : 11);
        midi[s5::miSysex] = 1;
        function[s5::fnExtCtrl] = 1;
    }

    std::vector<s5::Bytes> answer (const s5::Bytes& rq) const
    {
        std::vector<s5::Bytes> out;
        auto p = s5::parse (rq.data(), rq.size());
        if (! p || p->cmd != s5::RQ1)
            return out;
        std::vector<uint8_t> nib;
        for (uint32_t a = p->address; a < p->address + p->size; a += 2)
        {
            const auto loc = s5::locate (a);
            if (loc.area == s5::Area::wave)
            {
                // A test wave: sample i of bank k = ((i * 7 + k * 100) % 4096) - 2048.
                uint8_t two[2];
                s5::putSample (two, ((loc.byteOffset * 7 + loc.index * 100) % 4096) - 2048);
                nib.push_back (two[0]);
                nib.push_back (two[1]);
                continue;
            }
            uint8_t b = 0;
            if (loc.area == s5::Area::patch) b = patches[(size_t) (loc.index * 256 + loc.byteOffset)];
            if (loc.area == s5::Area::tone) b = tones[(size_t) (loc.index * 128 + loc.byteOffset)];
            if (loc.area == s5::Area::function) b = function[(size_t) loc.byteOffset];
            if (loc.area == s5::Area::midi) b = midi[(size_t) loc.byteOffset];
            nib.push_back (b >> 4);
            nib.push_back (b & 15);
        }
        for (size_t at = 0; at < nib.size(); at += 128)
            out.push_back (s5::dataMessage (0, s5::DT1, p->address + (uint32_t) at, nib.data() + at, std::min ((size_t) 128, nib.size() - at)));
        return out;
    }
};

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("s550-midi-test");
    temp.deleteRecursively();
    S5Processor::setDataFolderForTest (temp);

    FakeUnit unit;
    S5Processor proc;
    proc.stopSenderThreadForTest();
    Sink sink;
    proc.setMidiOutputForTest (std::ref (sink));
    double t = 1000.0;
    auto tick = [&] (double ms) { for (double e = t + ms; t < e; t += 2.0) { proc.setNowForTest (t); proc.runSenderTick (t); } };
    // Run the sender, answering every RQ1 like the unit.
    auto run = [&] (double ms)
    {
        const double end = t + ms;
        while (t < end)
        {
            const size_t before = sink.sent.size();
            proc.setNowForTest (t);
            proc.runSenderTick (t);
            for (size_t i = before; i < sink.sent.size(); ++i)
                for (auto& a : unit.answer (sink.sent[i]))
                    proc.receiveForTest (juce::MidiMessage (a.data(), (int) a.size()));
            t += 2.0;
        }
        proc.applyIncomingForTest();
    };

    // Nothing at start, nothing on parameter restore.
    tick (200);
    CHECK (sink.sent.empty());
    CHECK (idx ("t_tvfCutoff") >= 0 && idx ("p_keyMode") >= 0 && idx ("t_startPoint") < 0);
    // Envelope graph geometry: rate <-> drawn length round trip, clamped to 1-127.
    {
        bool rt = true;
        for (int r = 1; r <= 127; ++r)
            rt = rt && s5::envRateForLength (s5::envSegLen (r)) == r;
        CHECK (rt);
        CHECK (s5::envRateForLength (1000.0f) == 1 && s5::envRateForLength (-50.0f) == 127);
        CHECK (s5::envSegLen (0) == s5::envSegLen (1) && s5::envSegLen (127) > 0.0f);
        CHECK (idx ("t_tvfL8") >= 0 && idx ("t_tvaR8") >= 0 && idx ("t_tvfSus") >= 0 && idx ("t_tvaEnd") >= 0);
    }

    // GET: tone and patch being edited.
    proc.requestCurrent();
    run (3000);
    CHECK (sink.sent.size() == 2);
    CHECK (sink.sent[0] == s5::rq1 (0, s5::toneAddr (0), s5::toneSpan));
    CHECK (sink.sent[1] == s5::rq1 (0, s5::patchAddr (0), s5::patchSpan));
    CHECK (proc.isToneKnown (0) && proc.isPatchKnown (0) && ! proc.isToneKnown (1));
    CHECK (proc.toneName (0) == "0R Xpres" && proc.patchName (0) == "D50 Monster");
    CHECK (proc.getValue (idx ("t_origKey")) == 78);
    CHECK (proc.getValue (idx ("t_fineTune")) == -9);
    CHECK (proc.getValue (idx ("p_keyMode")) == 3);
    CHECK (S5Processor::valueText (idx ("p_keyMode"), 3) == "V-Mix");
    CHECK (S5Processor::valueText (idx ("t_origKey"), 78) == "F#5 (78)");
    CHECK (S5Processor::valueText (idx ("t_tvaSus"), 1) == "2" && S5Processor::valueText (idx ("t_tvfEnd"), 2) == "3");
    CHECK (! proc.isBusy());

    // A panel change: one DT1 of two nibbles at tone 0 + 2 * 0x26.
    sink.sent.clear();
    proc.setValue (idx ("t_tvfCutoff"), 90);
    tick (100);
    CHECK (sink.sent.size() == 1);
    if (! sink.sent.empty())
        CHECK (sink.sent[0] == s5::dt1Byte (0, s5::toneAddr (0), 0x26, 90));
    CHECK (proc.getTone (0)[0x26] == 90);

    // Signed values: fine tune -20 goes out as EC.
    sink.sent.clear();
    proc.setValue (idx ("t_fineTune"), -20);
    tick (100);
    CHECK (sink.sent.size() == 1 && sink.sent[0] == s5::dt1Byte (0, s5::toneAddr (0), 0x25, 0xec));

    // A burst of values for the same parameter: the newer replaces the one still waiting.
    sink.sent.clear();
    for (int v = 0; v < 30; ++v)
    {
        proc.setValue (idx ("t_tvfReso"), v);
        tick (4);
    }
    tick (200);
    CHECK (sink.sent.size() < 30 && ! sink.sent.empty());
    CHECK (sink.sent.back() == s5::dt1Byte (0, s5::toneAddr (0), 0x27, 29));

    // DT1 from the panel of the unit (edit of the current tone) updates the parameters.
    {
        const auto m = s5::dt1Byte (0, s5::toneAddr (0), 0x47, 64);
        proc.receiveForTest (juce::MidiMessage (m.data(), (int) m.size()));
        proc.applyIncomingForTest();
        CHECK (proc.getValue (idx ("t_level")) == 64);
        sink.sent.clear();
        tick (100);
        CHECK (sink.sent.empty());   // nothing echoed back
    }

    // Key map: a range of keys in one DT1 at patch offset 0x7e + key.
    sink.sent.clear();
    proc.setKeys (1, 10, 19, 12);
    tick (200);
    CHECK (sink.sent.size() == 1);
    if (! sink.sent.empty())
    {
        auto p = s5::parse (sink.sent[0].data(), sink.sent[0].size());
        CHECK (p && p->address == s5::patchAddr (0) + 2 * (0x7e + 10) && p->nibbles.size() == 20 && p->checksumOk);
    }
    CHECK (proc.getPatch (0)[(size_t) (0x7e + 15)] == 12);

    // Names.
    sink.sent.clear();
    proc.setToneName ("Bright");
    tick (100);
    CHECK (proc.toneName (0) == "Bright" && sink.sent.size() == 1 && sink.sent[0].size() == 9 + 16 + 2);

    // Select another tone: not known -> one RQ1.
    sink.sent.clear();
    proc.selectTone (9);
    run (2000);
    CHECK (sink.sent.size() == 1 && proc.toneName (9) == "EP Gen.");

    // GET ALL: four requests, image full, backup written.
    sink.sent.clear();
    proc.requestAll();
    run (60000);
    CHECK (sink.sent.size() == 4);
    CHECK (proc.isFunctionKnown() && proc.isMidiKnown() && proc.isPatchKnown (31) && proc.isToneKnown (63));
    CHECK (proc.getMidi()[s5::miSysex] == 1 && proc.getFunction()[s5::fnExtCtrl] == 1);
    const auto backups = temp.getChildFile ("Backups").findChildFiles (juce::File::findFiles, false, "BACKUP-*.syx");
    CHECK (backups.size() == 1);
    // GET ALL read the unit again: tone 0 is the unit's (cutoff 0, name 0R Xpres), the editor's changes were not sent as a tone.
    CHECK (proc.toneName (0) == "0R Xpres");
    // PLAY page: part C to channel 3 -> one DT1 at function + 2 * (0x11 + 2); level; MIDI area never written.
    {
        sink.sent.clear();
        proc.setPartValue (S5Processor::partChannel, 2, 2);
        proc.setPartValue (S5Processor::partLevel, 0, 100);
        proc.setVoiceMode (1);
        tick (200);
        CHECK (sink.sent.size() == 3);
        if (sink.sent.size() == 3)
        {
            CHECK (sink.sent[0] == s5::dt1Byte (0, s5::functionBase, s5::fnMultiCh + 2, 2));
            CHECK (sink.sent[1] == s5::dt1Byte (0, s5::functionBase, s5::fnMultiLevel, 100));
            CHECK (sink.sent[2] == s5::dt1Byte (0, s5::functionBase, s5::fnVoiceMode, 1));
        }
        CHECK (proc.getFunction()[(size_t) (s5::fnMultiCh + 2)] == 2);
        auto parsed = [] (const s5::Bytes& b) { return *s5::parse (b.data(), b.size()); };
        CHECK (! S5Processor::isPlayPageWrite (parsed (s5::dt1Byte (0, s5::midiBase, s5::miDeviceId, 3))));
        CHECK (! S5Processor::isPlayPageWrite (parsed (s5::dt1Byte (0, s5::functionBase, s5::fnExtCtrl, 0))));
        CHECK (! S5Processor::isPlayPageWrite (parsed (s5::dt1Byte (0, s5::functionBase, s5::fnLabel1, 65))));
        CHECK (S5Processor::isPlayPageWrite (parsed (s5::dt1Byte (0, s5::functionBase, s5::fnMultiPatch + 7, 3))));
        // Output of a patch that is not being edited.
        sink.sent.clear();
        proc.setPatchOutput (5, 2);
        tick (100);
        CHECK (sink.sent.size() == 1 && sink.sent[0] == s5::dt1Byte (0, s5::patchAddr (5), 0xf3, 2));
    }

    // Sample points: relative to the tone's first segment, clamped to its segments (tone 0 has one segment
    // here: last sample 12287), one DT1 of 9 bytes for start/end/loop and one for loop length = end - loop.
    {
        sink.sent.clear();
        proc.setPoints (100, 5000, 20000);
        tick (200);
        CHECK (sink.sent.size() == 2);
        if (sink.sent.size() == 2)
        {
            auto a = *s5::parse (sink.sent[0].data(), sink.sent[0].size());
            auto b = *s5::parse (sink.sent[1].data(), sink.sent[1].size());
            CHECK (a.address == s5::toneAddr (0) + 2 * 0x10 && a.nibbles.size() == 18);
            CHECK (b.address == s5::toneAddr (0) + 2 * 0x66 && b.nibbles.size() == 6);
        }
        const auto t = proc.getTone (0);
        auto pt = [&] (int o) { return (t[(size_t) o] << 16) | (t[(size_t) o + 1] << 8) | t[(size_t) o + 2]; };
        CHECK (pt (0x10) == 100 && pt (0x13) == 12287 && pt (0x16) == 5000 && pt (0x66) == 12287 - 5000);
        // Loop before start is pulled up to start.
        proc.setPoints (3000, 10, 9000);
        tick (200);
        const auto t2 = proc.getTone (0);
        CHECK (((t2[0x16] << 16) | (t2[0x17] << 8) | t2[0x18]) == 3000);
        // A tone not read yet: nothing is sent.
        S5Processor fresh;
        fresh.stopSenderThreadForTest();
        Sink s4;
        fresh.setMidiOutputForTest (std::ref (s4));
        fresh.setPoints (0, 10, 100);
        for (double x = 0; x < 300; x += 2) { fresh.setNowForTest (x); fresh.runSenderTick (x); }
        CHECK (s4.sent.empty());
    }

    // Virtual front panel: exact bytes, INC as press + release at least 50 ms apart, quick presses all sent.
    {
        sink.sent.clear();
        proc.pressPanelKey (S5Processor::keyMode);
        tick (100);
        const s5::Bytes mode { 0xf0, 0x41, 0x00, 0x1e, 0x12, 0x00, 0x04, 0x00, 0x00, 0x01, 0x0b, 0x70, 0xf7 };
        CHECK (sink.sent.size() == 1 && sink.sent[0] == mode);
        sink.sent.clear();
        proc.pressPanelKey (S5Processor::keyInc);
        double tPress = -1, tRelease = -1;
        for (double e = t + 300; t < e; t += 1.0)
        {
            const size_t before = sink.sent.size();
            proc.setNowForTest (t);
            proc.runSenderTick (t);
            if (sink.sent.size() > before)
                (tPress < 0 ? tPress : tRelease) = t;
        }
        CHECK (sink.sent.size() == 2);
        if (sink.sent.size() == 2)
        {
            CHECK (sink.sent[0][9] == 0x09 && sink.sent[0][10] == 0x04 && sink.sent[1][9] == 0x09 && sink.sent[1][10] == 0x0c);
            CHECK (tRelease - tPress >= 50.0);
        }
        sink.sent.clear();
        for (int i = 0; i < 3; ++i)
            proc.pressPanelKey (S5Processor::keyDown);
        tick (300);
        CHECK (sink.sent.size() == 3);
        auto parsed = [] (const s5::Bytes& b) { return *s5::parse (b.data(), b.size()); };
        const uint8_t bad[2] = { 0x01, 0x10 }, bad3[3] = { 0x01, 0x0b, 0x00 };
        CHECK (! S5Processor::isPanelKeyWrite (parsed (s5::dataMessage (0, s5::DT1, s5::swBase, bad, 2))));
        CHECK (! S5Processor::isPanelKeyWrite (parsed (s5::dataMessage (0, s5::DT1, s5::swBase, bad3, 3))));
        CHECK (S5Processor::isPanelKeyWrite (parsed (mode)));

        // Dial: INC/DEC presses beyond the cap are dropped, each press is followed by its release.
        sink.sent.clear();
        int accepted = 0;
        for (int i = 0; i < 6; ++i)
            accepted += proc.pressPanelKey (S5Processor::keyInc) ? 1 : 0;
        CHECK (accepted == S5Processor::maxQueuedPanelSteps);
        CHECK (proc.queuedPanelSteps() == S5Processor::maxQueuedPanelSteps);
        tick (600);
        CHECK ((int) sink.sent.size() == 2 * S5Processor::maxQueuedPanelSteps);
        bool paired = sink.sent.size() % 2 == 0;
        for (size_t i = 0; paired && i + 1 < sink.sent.size(); i += 2)
            paired = sink.sent[i][10] == 0x04 && sink.sent[i + 1][10] == 0x0c;
        CHECK (paired);
        CHECK (proc.queuedPanelSteps() == 0);
        CHECK (proc.pressPanelKey (S5Processor::keyDec));
        tick (200);

        // EXECUTE: nothing without ARM, one press per ARM, ARM expires.
        sink.sent.clear();
        proc.setNowForTest (t);
        proc.pressPanelKey (S5Processor::keyExecute);
        tick (100);
        CHECK (sink.sent.empty());
        proc.setNowForTest (t);
        proc.armExecute (true);
        CHECK (proc.isExecuteArmed());
        proc.pressPanelKey (S5Processor::keyExecute);
        proc.pressPanelKey (S5Processor::keyExecute);
        tick (100);
        CHECK (sink.sent.size() == 1 && sink.sent[0][9] == 0x01 && sink.sent[0][10] == 0x0f);
        CHECK (! proc.isExecuteArmed());
        sink.sent.clear();
        proc.setNowForTest (t);
        proc.armExecute (true);
        t += S5Processor::executeArmMs + 10.0;
        proc.setNowForTest (t);
        CHECK (! proc.isExecuteArmed());
        proc.pressPanelKey (S5Processor::keyExecute);
        tick (100);
        CHECK (sink.sent.empty());
        proc.armExecute (true);
        proc.armExecute (false);
        proc.pressPanelKey (S5Processor::keyExecute);
        tick (100);
        CHECK (sink.sent.empty());
        // EXECUTE behind other queued messages: refused, not delayed.
        proc.pressPanelKey (S5Processor::keyMode);
        proc.setNowForTest (t);
        proc.armExecute (true);
        proc.pressPanelKey (S5Processor::keyExecute);
        tick (200);
        CHECK (sink.sent.size() == 1 && sink.sent[0][10] == 0x0b);
        CHECK (! proc.isExecuteArmed());
        // During a read (GET): panel keys refused.
        sink.sent.clear();
        proc.requestCurrent();
        CHECK (proc.isBusy());
        proc.setNowForTest (t);
        proc.armExecute (true);
        proc.pressPanelKey (S5Processor::keyExecute);
        proc.pressPanelKey (S5Processor::keyDown);
        run (20000);
        bool anyKey = false;
        for (auto& m : sink.sent)
            anyKey = anyKey || (m.size() == 13 && m[5] == 0x00 && m[6] == 0x04);
        CHECK (! anyKey);
    }

    // READ WAVE: tone 0 (wave A, segment 1, one segment) -> one RQ1 of a segment, samples decoded.
    {
        sink.sent.clear();
        proc.readToneWave();
        run (40000);
        CHECK (sink.sent.size() == 1 && sink.sent[0] == s5::rq1 (0, s5::segmentAddr (0, 0), s5::segmentSpan));
        CHECK (proc.isSegmentKnown (0, 0) && ! proc.isSegmentKnown (0, 1) && proc.waveSegmentsPending() == 0);
        const auto w = proc.getWave (0, 0, 3000);
        bool same = true;
        for (int i = 0; i < 3000; ++i)
            same = same && w[(size_t) i] == ((i * 7) % 4096) - 2048;
        CHECK (same);
    }

    // The tone being edited follows the patch: tone 9 is not in patch I-11, its middle C tone (0) is.
    CHECK (proc.patchTones (0).size() == 1 && proc.patchTones (0)[0] == 0);
    CHECK (proc.getCurrentTone() == 0);
    CHECK (proc.middleCTone (0) == 0);

    // A patch with many tones (a drum kit): all of them, once each, in number order.
    {
        for (int i = 0; i < 6; ++i)
            proc.setKeys (0, 10 + i, 10 + i, 6 - i);
        const auto ts = proc.patchTones (0);
        bool sortedUnique = true;
        for (size_t i = 1; i < ts.size(); ++i)
            sortedUnique = sortedUnique && ts[i - 1] < ts[i];
        CHECK (sortedUnique && ts.size() > 4 && std::find (ts.begin(), ts.end(), 6) != ts.end());
        proc.setKeys (0, 10, 15, 0);   // back as it was
        tick (300);
        sink.sent.clear();
    }

    // A slow unit (one DT1 of 139 bytes every 100 ms, 64 tones in 12.8 s) still completes GET ALL.
    {
        const auto temp2 = temp.getChildFile ("slow");
        S5Processor::setDataFolderForTest (temp2);
        S5Processor slow;
        slow.stopSenderThreadForTest();
        Sink s3;
        slow.setMidiOutputForTest (std::ref (s3));
        slow.requestAll();
        std::vector<std::pair<double, s5::Bytes>> pending;
        double ts = 0.0;
        for (; ts < 60000.0 && (slow.isBusy() || ! pending.empty()); ts += 2.0)
        {
            const size_t before = s3.sent.size();
            slow.setNowForTest (ts);
            slow.runSenderTick (ts);
            for (size_t i = before; i < s3.sent.size(); ++i)
            {
                double at = ts + 100.0;
                for (auto& a : unit.answer (s3.sent[i]))
                {
                    pending.emplace_back (at, a);
                    at += 100.0;
                }
            }
            while (! pending.empty() && pending.front().first <= ts)
            {
                slow.receiveForTest (juce::MidiMessage (pending.front().second.data(), (int) pending.front().second.size()));
                pending.erase (pending.begin());
            }
            slow.applyIncomingForTest();
        }
        CHECK (slow.isPatchKnown (31) && slow.isToneKnown (63));
        CHECK (temp2.getChildFile ("Backups").findChildFiles (juce::File::findFiles, false, "BACKUP-*.syx").size() == 1);
        S5Processor::setDataFolderForTest (temp);
    }

    // A request with no answer times out and does not block the queue.
    {
        S5Processor mute;
        mute.stopSenderThreadForTest();
        Sink s2;
        mute.setMidiOutputForTest (std::ref (s2));
        mute.requestCurrent();
        for (double x = 0; x < 8000; x += 2) { mute.setNowForTest (x); mute.runSenderTick (x); }
        mute.applyIncomingForTest();
        CHECK (s2.sent.size() == 2 && ! mute.isBusy() && ! mute.isToneKnown (0));
    }

    // The editor never writes function/MIDI/wave data, even if asked through the queue.
    {
        sink.sent.clear();
        const uint8_t b = 0;
        auto m = s5::dt1Byte (0, s5::midiBase, s5::miSysex, b);
        // Through a file: function/MIDI blocks are ignored on load, so nothing is queued for them.
        const auto f = temp.getChildFile ("midi-only.syx");
        f.replaceWithData (m.data(), m.size());
        CHECK (! proc.loadFile (f, true));
        tick (200);
        CHECK (sink.sent.empty());
    }

    // Scene round trip: save, change, load -> same memory; with "send" the patches/tones go out, after a "Before load" copy.
    {
        const auto scene = temp.getChildFile ("scene.syx");
        CHECK (proc.saveSceneFile (scene));
        const auto before = proc.getTone (0);
        proc.selectTone (0);
        proc.setValue (idx ("t_tvfCutoff"), 3);
        tick (200);
        CHECK (proc.getTone (0)[0x26] == 3);
        sink.sent.clear();
        CHECK (proc.loadFile (scene, true));
        CHECK (proc.getTone (0) == before);
        tick (30000);
        int dt1 = 0, bad = 0;
        for (auto& m : sink.sent)
        {
            auto p = s5::parse (m.data(), m.size());
            if (p && p->cmd == s5::DT1) ++dt1;
            if (p && p->address >= s5::functionBase && p->address < s5::toneBase) ++bad;
        }
        CHECK (dt1 == 32 * 4 + 64 * 2);   // patches and tones only, 128 nibbles each
        CHECK (bad == 0);
        CHECK (temp.getChildFile ("Backups").findChildFiles (juce::File::findFiles, false, "Before load-*.syx").size() == 1);
    }

    // State: image and selection travel with the project, and restoring sends nothing.
    {
        juce::MemoryBlock st;
        proc.getStateInformation (st);
        S5Processor other;
        other.stopSenderThreadForTest();
        Sink s3;
        other.setMidiOutputForTest (std::ref (s3));
        other.setStateInformation (st.getData(), (int) st.getSize());
        for (double x = 0; x < 500; x += 2) { other.setNowForTest (x); other.runSenderTick (x); }
        CHECK (s3.sent.empty());
        CHECK (other.toneName (0) == "0R Xpres" && other.isPatchKnown (0) && other.getCurrentTone() == proc.getCurrentTone());
    }

    // The real backup of Ale's unit (20/12/2026, MIDI-STACK disk), when present in testdata.
    {
        const auto f = juce::File (S5_TESTDATA).getChildFile ("BACKUP-PARAMS-2026-12-20_18-39-34.syx");
        if (f.existsAsFile())
        {
            S5Processor real;
            real.stopSenderThreadForTest();
            CHECK (real.loadFile (f, false));
            CHECK (real.patchName (0) == "D50 Monster" && real.toneName (0) == "0R Xpres" && real.toneName (9) == "EP Gen.");
            real.selectTone (0);
            CHECK (real.getValue (idx ("t_origKey")) == 78 && real.getValue (idx ("t_fineTune")) == -9);
        }
        else
            std::printf ("(real backup not in testdata, skipped)\n");
    }

    temp.deleteRecursively();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
