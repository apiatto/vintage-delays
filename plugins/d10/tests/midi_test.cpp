// MIDI behaviour of the D-10 editor without hardware: the SysEx builders against the examples of the
// owner's manual, the tone layout, and the GET / live edit / write flow of the processor against a
// fake output.
#include "../Source/PluginProcessor.h"
#include <cstdio>

namespace sx = d10::sysex;

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static sx::Bytes hexBytes (const char* s)
{
    sx::Bytes b;
    juce::MemoryBlock mb;
    mb.loadFromHexString (s);
    b.assign (static_cast<const uint8_t*> (mb.getData()), static_cast<const uint8_t*> (mb.getData()) + mb.getSize());
    return b;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    // Examples of RQ1 and DT1 in the manual (Unit # 17 = device 10H).
    CHECK (sx::request (0x10, sx::toneTemp (1), d10::toneBytes) == hexBytes ("F0 41 10 16 11 04 01 76 00 01 76 0E F7"));
    CHECK (sx::request (0x10, sx::patchTemp, d10::patchBytes) == hexBytes ("F0 41 10 16 11 03 04 00 00 00 26 53 F7"));
    CHECK (sx::writeTone (0x10, 0, 0).size() == 12);
    CHECK (sx::dataSet (0x10, sx::addr (0x40, 0x01, 0x04), { 0x4b, 0x00 }) == hexBytes ("F0 41 10 16 12 40 01 04 4B 00 70 F7"));
    CHECK (sx::dataSet (0x10, sx::systemArea + 4, { 8, 10, 0, 0, 0, 0, 0, 0, 8 }) == hexBytes ("F0 41 10 16 12 10 00 04 08 0A 00 00 00 00 00 00 08 52 F7"));

    // Address map of the manual
    CHECK (sx::toneTemp (2) == sx::addr (0x04, 0x03, 0x6c));
    CHECK (sx::toneTemp (6) == sx::addr (0x04, 0x0b, 0x44));
    CHECK (sx::toneTemp (7) == sx::addr (0x04, 0x0d, 0x3a));
    CHECK (sx::toneMemorySlot (63) == sx::addr (0x08, 0x7e, 0x00));
    CHECK (sx::patchMemory + 127 * d10::patchBytes == sx::addr (0x07, 0x25, 0x5a));
    CHECK (d10::partialBase (1) == 0x48 && d10::partialBase (2) == sx::addr (0, 0x01, 0x02) && d10::partialBase (3) == sx::addr (0, 0x01, 0x3c));
    CHECK (d10::toneBytes == sx::addr (0, 0x01, 0x76));
    CHECK (d10::partialFields().size() == 53);   // 58 bytes less 5 MT-32 dummies

    // Display
    const auto& pf = d10::partialFields();
    CHECK (d10::display (pf[(size_t) d10::findPartialField (d10::partial::pitchCoarse)], 36) == "C4");
    CHECK (d10::display (pf[(size_t) d10::findPartialField (d10::partial::tvfBiasPoint)], 0) == "<A1");
    CHECK (d10::display (pf[(size_t) d10::findPartialField (d10::partial::tvfBiasPoint)], 127) == ">C7");
    CHECK (d10::display (pf[(size_t) d10::findPartialField (d10::partial::pitchKeyf)], 16) == "s2");
    CHECK (d10::display (pf[(size_t) d10::findPartialField (d10::partial::tvaVelo)], 38) == "-12");
    CHECK (d10::memoryRef (75) == "B24" && d10::memoryRef (0) == "A11" && d10::memoryRef (127) == "B88");
    CHECK (d10::pcmName (0, 32) == "Acoustic Piano High" && d10::pcmName (1, 30) == "Loop-1" && d10::pcmName (1, 127) == "Jam-34 (Loop)");
    CHECK (d10::isPcmPartial ([] { d10::Tone t {}; t[d10::common::structure12] = 2; return t; }(), 0));

    // Parser and checksum
    auto dt = sx::dataSet (0x10, sx::toneTemp (0) + 5, { 'X' });
    auto parsed = sx::parse (dt);
    CHECK (parsed.valid && parsed.checksumOk && parsed.command == sx::dt1 && parsed.address == sx::toneTemp (0) + 5 && parsed.data.size() == 1);
    dt[dt.size() - 2] ^= 1;
    CHECK (! sx::parse (dt).checksumOk);

    // Processor: its files go to a temporary folder, not to the user's Documents.
    const auto tempFolder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("d10_midi_test", "");
    tempFolder.createDirectory();
    D10Processor::setDataFolderForTest (tempFolder);
    D10Processor proc;
    proc.stopSenderThreadForTest();
    std::vector<sx::Bytes> sent;
    proc.setMidiOutputForTest ([&sent] (const juce::MidiMessage& m)
                               { sent.emplace_back (m.getRawData(), m.getRawData() + m.getRawDataSize()); });
    double t = 1000.0;
    proc.setNowForTest (t);
    auto feed = [&proc] (const sx::Bytes& b) { proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); proc.applyIncomingForTest(); };
    auto drain = [&] { for (int i = 0; i < 400; ++i) proc.runSenderTick (t += 25.0); };
    auto set = [&proc] (const juce::String& id, int v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 ((float) v)); };
    const int cutoff = d10::findPartialField (d10::partial::cutoff);

    // A new instance sends nothing, even when a parameter moves.
    proc.setUnitNumber (17);
    set (D10Processor::partialId (0, cutoff), 40);
    drain();
    CHECK (sent.empty());

    // GET in Performance mode: tone of the Upper part, then the patch.
    proc.requestGet();
    drain();
    CHECK (sent.size() == 2 && sent[0] == sx::request (0x10, sx::toneTemp (0), 246) && sent[1] == sx::request (0x10, sx::patchTemp, 38));

    // The answer arrives in two DT1 (128 + 118 bytes).
    d10::Tone unitTone = d10::initTone();
    d10::setToneName (unitTone, "Fat Brass");
    unitTone[d10::common::structure12] = 2;   // P + S
    unitTone[d10::common::mute] = 0x0f;
    unitTone[(size_t) (d10::partialBase (1) + d10::partial::cutoff)] = 77;
    unitTone[(size_t) (d10::partialBase (2) + 0x34)] = 0x61;   // a "dummy (for MT-32)" byte: kept as read
    const auto chunks = sx::dataSetChunks (0x10, sx::toneTemp (0), unitTone.data(), unitTone.size());
    CHECK (chunks.size() == 2);
    feed (chunks[0]);
    CHECK (! proc.isSoundKnown());
    feed (chunks[1]);
    CHECK (proc.isSoundKnown() && proc.getToneName() == "Fat Brass");
    CHECK (proc.getTone() == unitTone);
    d10::Patch unitPatch {};
    unitPatch[d10::patchOff::keyMode] = 1;
    unitPatch[d10::patchOff::upperNumber] = 4;
    feed (sx::dataSet (0x10, sx::patchTemp, unitPatch.data(), unitPatch.size()));
    CHECK (proc.isPatchKnown() && proc.getPatch()[d10::patchOff::upperNumber] == 4);

    // Reading must not echo anything back.
    sent.clear();
    drain();
    CHECK (sent.empty());

    // Live edit: one DT1 of one byte at the parameter's address; dragging sends the newest value only.
    for (int v = 50; v <= 60; v += 5)
        set (D10Processor::partialId (1, cutoff), v);
    drain();
    CHECK (sent.size() == 1 && sent[0] == sx::dataSet (0x10, sx::toneTemp (0) + d10::partialBase (1) + d10::partial::cutoff, { 60 }));

    // Partial on/off is a bit of the common byte 0CH.
    sent.clear();
    set (D10Processor::muteId (3), 0);
    drain();
    CHECK (sent.size() == 1 && sent[0] == sx::dataSet (0x10, sx::toneTemp (0) + d10::common::mute, { 0x07 }));

    // Name: one DT1 per changed character.
    sent.clear();
    proc.setToneName ("Fat Bross");
    drain();
    CHECK (sent.size() == 1 && sent[0] == sx::dataSet (0x10, sx::toneTemp (0) + 6, { 'o' }));

    // GET after the edits reads them back; UNDO still returns to the tone read before the edits.
    {
        const auto edited = proc.getTone();
        CHECK (edited != unitTone);
        for (auto& m : sx::dataSetChunks (0x10, sx::toneTemp (0), edited.data(), edited.size()))
            feed (m);
        sent.clear();
        proc.undoEdits();
        drain();
        CHECK (proc.getTone() == unitTone && proc.getToneName() == "Fat Brass");
        CHECK (! sent.empty() && sx::parse (sent[0]).address == sx::toneTemp (0));
        // After UNDO nothing else goes out: the dummy bytes are not zeroed by the live-edit loop.
        const auto afterUndo = sent.size();
        drain();
        CHECK (sent.size() == afterUndo);
        // Back to the edited state for the checks below.
        proc.setToneName ("Fat Bross");
        set (D10Processor::muteId (3), 0);
        set (D10Processor::partialId (1, cutoff), 60);
        drain();
        sent.clear();
    }

    // Upper edited, switch to Lower and back: UNDO on Upper still returns to the tone read first.
    {
        const auto upperEdited = proc.getTone();
        proc.setPart (1);
        auto lowerTone = d10::initTone();
        d10::setToneName (lowerTone, "Lower One");
        for (auto& m : sx::dataSetChunks (0x10, sx::toneTemp (1), lowerTone.data(), lowerTone.size()))
            feed (m);
        CHECK (proc.getToneName() == "Lower One");
        proc.setPart (0);
        for (auto& m : sx::dataSetChunks (0x10, sx::toneTemp (0), upperEdited.data(), upperEdited.size()))
            feed (m);
        CHECK (proc.getTone() == upperEdited);
        sent.clear();
        proc.undoEdits();
        drain();
        CHECK (proc.getTone() == unitTone);
        proc.setToneName ("Fat Bross");
        set (D10Processor::muteId (3), 0);
        set (D10Processor::partialId (1, cutoff), 60);
        drain();
        sent.clear();
    }

    // Patch edit goes to the patch temporary area; a new upper tone is read back.
    sent.clear();
    proc.setPatchValue (d10::patchOff::upperNumber, 9);
    drain();
    proc.setNowForTest (t);
    proc.applyIncomingForTest();
    drain();
    CHECK (sent.size() >= 2 && sent[0] == sx::dataSet (0x10, sx::patchTemp + d10::patchOff::upperNumber, { 9 }));
    CHECK (sent.size() >= 2 && sent[1] == sx::request (0x10, sx::toneTemp (0), 246));

    // SEND: the whole tone in two DT1.
    sent.clear();
    proc.sendToUnit();
    drain();
    CHECK (sent.size() == 3 && sx::parse (sent[0]).address == sx::toneTemp (0) && sx::parse (sent[1]).address == sx::toneTemp (0) + 128);

    // Write: the slot is read first, then the tone and the Write Request; the result is reported.
    sent.clear();
    proc.writeTone (5);
    drain();
    CHECK (sent.size() == 1 && sent[0] == sx::request (0x10, sx::toneMemorySlot (5), 246));
    sent.clear();
    for (auto& m : sx::dataSetChunks (0x10, sx::toneMemorySlot (5), unitTone.data(), unitTone.size()))
        feed (m);
    drain();
    CHECK (sent.size() == 3 && sent[2] == sx::writeTone (0x10, 0, 5));
    feed (sx::dataSet (0x10, sx::writeResult, { 0 }));
    CHECK (proc.getUserTones()[5].known && d10::toneName (proc.getUserTones()[5].tone) == "Fat Bross ");

    // BACKUP: one request at a time, the next after the answer to the previous one has ended.
    {
        sent.clear();
        proc.requestBackup();
        int requests = 0;
        for (int guard = 0; guard < 200; ++guard)
        {
            drain();
            if (sent.empty())
                break;
            CHECK (sent.size() == 1);
            const auto rq = sx::parse (sent.back());
            sent.clear();
            CHECK (rq.valid && rq.command == 0x11 && rq.data.size() == 3);
            if (! (rq.valid && rq.data.size() == 3))
            {
                std::printf ("backup request %d: command %02x, %d data bytes\n", requests, rq.command, (int) rq.data.size());
                break;
            }
            ++requests;
            const int size = (rq.data[0] << 14) | (rq.data[1] << 7) | rq.data[2];
            std::vector<uint8_t> data ((size_t) size, 0);
            if (size == d10::toneBytes)
                std::copy (unitTone.begin(), unitTone.end(), data.begin());
            for (auto& m : sx::dataSetChunks (0x10, rq.address, data.data(), data.size()))
                proc.receiveForTest (juce::MidiMessage (m.data(), (int) m.size()));
            proc.applyIncomingForTest();
            proc.setNowForTest (t += 100.0);
            proc.applyIncomingForTest();   // still answering: nothing new yet
            proc.setNowForTest (t += 500.0);
            proc.applyIncomingForTest();   // quiet: next request
        }
        CHECK (requests == 1 + 4 + 2 + 64 + 1);
        int known = 0;
        for (const auto& u : proc.getUserTones())
            known += u.known ? 1 : 0;
        CHECK (known == 64);
        CHECK (proc.getUserPatches()[127].known);

        // A patch from the list goes to the patch temporary area, then the part in edit is read again.
        sent.clear();
        proc.selectPatch (67);
        drain();
        CHECK (! sent.empty() && sx::parse (sent[0]).address == sx::patchTemp && sx::parse (sent[0]).data.size() == 38);
        sent.clear();
        proc.setNowForTest (t += 600.0);
        proc.applyIncomingForTest();
        drain();
        CHECK (! sent.empty() && sent[0] == sx::request (0x10, sx::toneTemp (0), 246));

        // A timbre from the list goes to the timbre temporary area of the part in edit (Multi only).
        sent.clear();
        proc.selectTimbre (5);
        drain();
        CHECK (sent.empty());
        proc.setMode (D10Processor::multi);
        proc.setPart (2);
        drain();
        sent.clear();
        proc.selectTimbre (5);
        drain();
        CHECK (! sent.empty() && sx::parse (sent[0]).address == sx::timbreTempBase + 0x20
               && sx::parse (sent[0]).data.size() == 7);
        proc.setMode (D10Processor::performance);
        proc.setPart (0);
        drain();
        sent.clear();
    }

    // A bank from the net: tones in tone memory, as .syx and as a standard MIDI file.
    {
        juce::MemoryBlock syx;
        for (int s : { 0, 5, 63 })
        {
            auto tone = unitTone;
            d10::setToneName (tone, ("Bank " + juce::String (s)).toRawUTF8());
            for (auto& m : sx::dataSetChunks (0x10, sx::toneMemorySlot (s), tone.data(), tone.size()))
                syx.append (m.data(), m.size());
        }
        const auto f = tempFolder.getChildFile ("bank.syx");
        f.replaceWithData (syx.getData(), syx.getSize());
        const auto tones = D10Processor::readBank (f);
        CHECK (tones.size() == 3 && tones[1].ref == "i06" && juce::String (d10::toneName (tones[2].tone)).trim() == "Bank 63");

        juce::MidiMessageSequence seq;
        const auto msgs = sx::split (static_cast<const uint8_t*> (syx.getData()), syx.getSize());
        double when = 0;
        for (const auto& m : msgs)
            seq.addEvent (juce::MidiMessage (m.data(), (int) m.size(), when += 10));
        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (96);
        mf.addTrack (seq);
        const auto mid = tempFolder.getChildFile ("bank.mid");
        {
            juce::FileOutputStream out (mid);
            mf.writeTo (out);
        }
        CHECK (D10Processor::readBank (mid).size() == 3);
    }

    // TUNE/FUNC: the system area is read with one RQ1; changes go out at once, reserve as the 9-byte block.
    {
        sent.clear();
        proc.requestSystem();
        drain();
        CHECK (! sent.empty() && sent[0] == sx::request (0x10, sx::systemArea, D10Processor::systemBytes));
        uint8_t sys[D10Processor::systemBytes] {};
        sys[0] = 74; sys[1] = 2; sys[2] = 4; sys[3] = 5;
        const uint8_t reserveInit[9] = { 4, 4, 4, 4, 4, 4, 0, 0, 8 };   // 32 in all
        std::copy (std::begin (reserveInit), std::end (reserveInit), sys + D10Processor::sysReserve);
        feed (sx::dataSet (0x10, sx::systemArea, sys, sizeof (sys)));
        CHECK (proc.isSystemKnown() && proc.getSystem (D10Processor::sysMasterTune) == 74);
        sent.clear();
        proc.setSystem (D10Processor::sysMasterTune, 70);
        drain();
        CHECK (sent.size() == 1 && sx::parse (sent[0]).address == sx::systemArea && sx::parse (sent[0]).data == sx::Bytes { 70 });
        sent.clear();
        proc.setSystem (D10Processor::sysReserve + 6, 10);   // only 0 left: clamped, nothing changes
        drain();
        CHECK (sent.empty() && proc.getSystem (D10Processor::sysReserve + 6) == 0);
        proc.setSystem (D10Processor::sysReserve + 8, 2);   // rhythm 8 -> 2 frees 6
        proc.setSystem (D10Processor::sysReserve + 6, 10);  // clamped to 6
        drain();
        CHECK (sent.size() == 2 && sx::parse (sent[1]).address == sx::systemArea + D10Processor::sysReserve
               && sx::parse (sent[1]).data.size() == 9 && proc.getSystem (D10Processor::sysReserve + 6) == 6);
        sent.clear();
    }

    // Another part: nothing goes out until it is read.
    proc.setMode (D10Processor::multi);
    sent.clear();
    set (D10Processor::partialId (1, cutoff), 20);
    drain();
    CHECK (sent.empty());

    CHECK (! juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("D-10 Editor").isAChildOf (tempFolder));
    tempFolder.deleteRecursively();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
