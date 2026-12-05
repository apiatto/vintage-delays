// SysEx behaviour of the MKS-70 Editor, without hardware: the output port is replaced by a sink.
// Run it in CI or the cloud, not on the studio Mac: the processor opens the saved ports and settings.
#include "../Source/PluginProcessor.h"
#include <cstdio>
#include <vector>

namespace
{
int failures = 0;

void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (! ok)
        ++failures;
}

void setParam (Mks70Processor& p, const juce::String& id, int value)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 ((float) value));
}

int getParam (Mks70Processor& p, const juce::String& id)
{
    return juce::roundToInt (p.apvts.getRawParameterValue (id)->load());
}

using Bytes = mks::sysex::Bytes;

Bytes bytesOf (const juce::MidiMessage& m)
{
    return Bytes (m.getRawData(), m.getRawData() + m.getRawDataSize());
}

int toneIndex (const char* key)
{
    for (int i = 0; i < mks::numToneFields; ++i)
        if (juce::String (mks::toneFields[i].key) == key)
            return i;
    return -1;
}

int patchIndex (const char* key)
{
    for (int i = 0; i < mks::numPatchFields; ++i)
        if (juce::String (mks::patchFields[i].key) == key)
            return i;
    return -1;
}

template <size_t N, size_t M>
bool roundTrips (std::array<uint8_t, N> base, const mks::Field (&fields)[M])
{
    bool ok = true;
    for (size_t i = 0; i < M; ++i)
    {
        const auto& f = fields[i];
        for (int v : { mks::minOf (f), mks::maxOf (f), (mks::minOf (f) + mks::maxOf (f)) / 2, -1 })
        {
            if (v < mks::minOf (f))
                continue;
            auto w = base;
            mks::setField (w, f, v);
            if (mks::getField (w, f) != v)
            {
                std::printf ("      %s: wrote %d, read %d\n", f.key, v, mks::getField (w, f));
                ok = false;
            }
            for (size_t j = 0; j < M; ++j)
                if (j != i && mks::getField (w, fields[j]) != mks::getField (base, fields[j]))
                {
                    std::printf ("      %s = %d changed %s\n", f.key, v, fields[j].key);
                    ok = false;
                }
        }
    }
    return ok;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    // Fields.
    {
        check (roundTrips (mks::initTone(), mks::toneFields), "every tone parameter round-trips without touching the others");
        check (roundTrips (mks::initPatch(), mks::patchFields), "every patch parameter round-trips without touching the others");

        bool inside = true;
        for (const auto& f : mks::toneFields)
            if (f.address < 0x0b || f.address >= mks::toneBytes)
                inside = false;
        check (inside, "tone parameters live after the 10-character name (0B-3A)");

        mks::Patch p = mks::initPatch();
        const auto& shift = mks::patchFields[patchIndex ("aShift")];
        mks::setField (p, shift, -1);
        check (p[0x1e] == 0x7f, "chromatic shift -1 is 7F");
        mks::setField (p, shift, -24);
        check (p[0x1e] == 0x68, "chromatic shift -24 is 68");
        mks::setField (p, shift, 24);
        check (p[0x1e] == 0x18, "chromatic shift +24 is 18");

        const auto& keyMode = mks::patchFields[patchIndex ("keyMode")];
        mks::setField (p, keyMode, 5);
        check (p[0x18] == 0 && p[0x33] == 2, "key mode T-Voice: 18 = 0 and 33 = 2");
        mks::setField (p, keyMode, 1);
        check (p[0x18] == 1 && p[0x33] == 0, "key mode Split clears 33");

        const auto& bend = mks::patchFields[patchIndex ("bendRange")];
        mks::setField (p, bend, 4);
        check (p[0x34] == 1 && mks::getField (p, bend) == 4, "bend 12 lives in 34");
        mks::setField (p, bend, 2);
        check (p[0x34] == 0 && p[0x17] == 0x40, "bend 4 is 40 in 17");

        const auto& assign = mks::patchFields[patchIndex ("aAssign")];
        mks::setField (p, assign, 3);
        check (p[0x1f] == 0x04, "assign Poly 2 is 04");

        mks::Tone t = mks::initTone();
        mks::setField (t, mks::toneFields[toneIndex ("dco1Wave")], 3);
        check (t[0x0c] == 0x60, "DCO-1 Saw is 60");
        t[0x0c] = 0x5f;
        check (mks::getField (t, mks::toneFields[toneIndex ("dco1Wave")]) == 2, "a byte between two steps reads as the lower step");
        mks::setField (t, mks::toneFields[toneIndex ("vcaEnvMode")], 1);
        check (t[0x3a] == 0x40, "VCA env mode ENV2 is 40");
    }

    // Names typed on the panel with old firmware: digits stored as 00-09.
    {
        std::vector<uint8_t> data { 'H', 'O', 'R', 'N', 'Z', ' ', 0x01, ' ', ' ', ' ' };
        data.resize (mks::toneBytes, 0);
        mks::Tone t = mks::initTone();
        mks::sysex::toneFromData (data, t);
        char name[16];
        mks::getName (t.data(), mks::toneNameLength, name);
        check (juce::String (name).trimEnd() == "HORNZ 1" && t[6] == '1', "old-firmware digit 01 in a name reads and stores as '1'");
    }

    // Packed bulk-dump patches: pairs recorded on Ale's unit (APR 12-34 | BLD bytes 18-47).
    {
        static const char* pairs[][2] = {
            { "3e6f2726006000764759004a74004100210000004f74004001200001005a011a000001", "be6f272600764759804af4412100cff44020015a9a101080807f7e2704f9" },
            { "4954272600000175133d002b00004e011f000000410c0543001b0001004b000c000001", "495427a60075133d00ab004e1f00410c431b014b0c10b080807e7f270423" },
            { "435f27260000007f0d65000000004e01020001005700004e011e0001005a011a000101", "435f2726007f0de50080004e0201d7004e1e015a9a101080807f7f2704f9" },
            { "3d4027261700007022520031000575011c0101002e0c004d011b000100750008000001", "3d4027261770225200b100759c01ae0c4d1b017508b01080807f7f270423" },
            { "474c2c2b000001737f7f303a00045101250001004000044101250001005a021a000001", "474c2cab00737f7f30ba00512501c000412501da1a858680807e7f280423" },
            { "40410706180000635e7f002a00064001410101002a00064d01400101003e001a000000", "4041070618635e7f00aa0040c101aa004dc0013e1ad0d080807f7e270402" },
        };
        auto hex = [] (const char* h)
        {
            std::vector<uint8_t> v;
            for (size_t i = 0; h[i] != 0 && h[i + 1] != 0; i += 2)
                v.push_back ((uint8_t) juce::String (juce::String::fromUTF8 (h + i, 2)).getHexValue32());
            return v;
        };
        bool ok = true;
        for (auto& pr : pairs)
        {
            const auto apr = hex (pr[0]), bld = hex (pr[1]);
            std::vector<uint8_t> bytes (18, ' ');
            const char* name = "TEST 1";
            for (int i = 0; name[i] != 0; ++i) bytes[(size_t) i] = (uint8_t) name[i];
            bytes[5] = 0x01;   // old-firmware digit
            bytes.insert (bytes.end(), bld.begin(), bld.end());
            std::vector<uint8_t> nibbles;
            for (auto b : bytes) { nibbles.push_back ((uint8_t) (b >> 4)); nibbles.push_back ((uint8_t) (b & 15)); }
            mks::Patch p {};
            if (! mks::sysex::patchFromBld (nibbles, p)) { ok = false; continue; }
            for (size_t i = 0; i < apr.size(); ++i)
                if (p[0x12 + i] != apr[i])
                {
                    std::printf ("      address %02x: %02x, APR %02x\n", (int) (0x12 + i), p[0x12 + i], apr[i]);
                    ok = false;
                }
            if (p[5] != '1' || p[0] != 'T') ok = false;
        }
        check (ok, "packed bulk-dump patches decode to the APR the unit sends (6 patches with key modes, bends, assigns, chase)");
    }

    // Messages on control channel 6 (SysEx channel byte 05).
    {
        check (mks::sysex::toneParameter (5, 0, 0x22, 0x48) == Bytes ({ 0xf0, 0x41, 0x36, 0x05, 0x24, 0x20, 0x01, 0x22, 0x48, 0xf7 }),
               "tone A IPR (cutoff 72)");
        check (mks::sysex::toneParameter (5, 1, 0x22, 0x48)[6] == 0x02, "tone B IPR uses group 02");
        check (mks::sysex::patchParameter (5, 0x18, 1) == Bytes ({ 0xf0, 0x41, 0x36, 0x05, 0x24, 0x30, 0x01, 0x18, 0x01, 0xf7 }),
               "patch IPR (key mode split)");
        const auto apr = mks::sysex::toneApr (5, 1, mks::initTone());
        check (apr.size() == 7 + 59 + 1 && apr[2] == 0x35 && apr[5] == 0x20 && apr[6] == 0x02, "tone APR: 59 data bytes, group 02 for B");
        const auto papr = mks::sysex::patchApr (5, mks::initPatch());
        check (papr.size() == 7 + 51 + 1 && papr[5] == 0x30, "patch APR: 51 data bytes");

        const auto parsed = mks::sysex::parse (apr.data(), apr.size());
        mks::Tone back {};
        check (parsed.kind == mks::sysex::Kind::toneApr && parsed.group == 2 && mks::sysex::toneFromData (parsed.data, back)
                   && back == mks::initTone(), "tone APR parses back to the same tone");
        const Bytes pgr { 0xf0, 0x41, 0x34, 0x05, 0x24, 0x30, 0x01, 0x0a, 0xf7 };
        const auto pp = mks::sysex::parse (pgr.data(), pgr.size());
        check (pp.kind == mks::sysex::Kind::patchPgr && pp.value == 10, "patch PGR carries the patch number");
        const Bytes other { 0xf0, 0x43, 0x10, 0x00, 0xf7 };
        check (mks::sysex::parse (other.data(), other.size()).kind == mks::sysex::Kind::other, "a Yamaha message is ignored");
    }

    // Processor.
    std::vector<Bytes> sent;
    Mks70Processor proc;
    proc.stopSenderThreadForTest();
    proc.setMidiOutputForTest ([&] (const juce::MidiMessage& m) { sent.push_back (bytesOf (m)); });
    proc.setChannel (0, 1);
    proc.setChannel (1, 2);
    proc.setChannel (2, 6);
    double now = 1000.0;
    auto run = [&] (int ticks) { for (int i = 0; i < ticks; ++i) { now += 50.0; proc.runSenderTick (now); } };
    run (5);
    check (sent.empty(), "nothing is sent at startup");

    // A parameter change is one IPR.
    {
        sent.clear();
        setParam (proc, "a_cutoff", 72);
        run (3);
        check (sent.size() == 1 && sent[0] == mks::sysex::toneParameter (5, 0, 0x22, 72), "tone A cutoff -> one IPR on channel 05");

        sent.clear();
        setParam (proc, "b_dco2Wave", 1);
        setParam (proc, "p_keyMode", 4);
        run (5);
        const bool patchFirst = sent.size() == 2 && sent[0] == mks::sysex::patchParameter (5, 0x33, 1)
                             && sent[1] == mks::sysex::toneParameter (5, 1, 0x11, 0x20);
        check (patchFirst, "patch bytes go before tone bytes; X-Fade writes 33");
    }

    // Program Change on the control channel.
    {
        sent.clear();
        proc.selectPatch (9);   // I-B2
        run (2);
        check (sent.size() == 1 && sent[0] == Bytes ({ 0xc5, 0x09 }), "patch select is a Program Change on channel 6");
    }

    // A tone APR from the unit sets the parameters and is not echoed.
    {
        sent.clear();
        mks::Tone t = mks::initTone();
        mks::setName (t.data(), mks::toneNameLength, "BRASS 1");
        mks::setField (t, mks::toneFields[toneIndex ("cutoff")], 33);
        mks::setField (t, mks::toneFields[toneIndex ("lfoWave")], 0);
        const auto apr = mks::sysex::toneApr (5, 1, t);
        proc.receiveForTest (juce::MidiMessage (apr.data(), (int) apr.size()));
        run (2);
        check (sent.empty(), "nothing is sent while incoming data is pending");
        proc.applyIncomingForTest();
        run (5);
        check (getParam (proc, "b_cutoff") == 33 && getParam (proc, "b_lfoWave") == 0, "tone B APR sets the B parameters");
        check (proc.getToneName (1) == "BRASS 1", "tone B APR sets the name");
        check (sent.empty(), "an APR from the unit is not sent back");
        check (proc.soundKnown.load(), "after an APR the sound is known");
    }

    // An IPR from the unit (its panel or a PG-800) sets one parameter.
    {
        sent.clear();
        const auto ipr = mks::sysex::toneParameter (5, 0, 0x23, 90);
        proc.receiveForTest (juce::MidiMessage (ipr.data(), (int) ipr.size()));
        proc.applyIncomingForTest();
        run (5);
        check (getParam (proc, "a_res") == 90, "IPR from the unit sets tone A resonance");
        check (sent.empty(), "an IPR from the unit is not sent back");
        check (proc.getLastChange().contains ("RESONANCE"), "the display shows the last change");
    }

    // A patch APR (51 bytes) keeps 33/34, which only travel as IPR.
    {
        mks::Patch p = proc.getPatch();
        check (p[0x33] == 1, "X-Fade from before is in byte 33");
        mks::setName (p.data(), mks::patchNameLength, "STRINGS AND BRASS");
        p[0x1d] = 12;
        const auto apr = mks::sysex::patchApr (5, p);
        proc.receiveForTest (juce::MidiMessage (apr.data(), (int) apr.size()));
        proc.applyIncomingForTest();
        sent.clear();
        run (5);
        check (getParam (proc, "p_aTone") == 12 && proc.getPatchName() == "STRINGS AND BRASS", "patch APR sets the patch");
        check (sent.empty(), "a patch APR from the unit is not sent back");
    }

    // SEND TO UNIT: patch APR, both tone APRs, then 33 and 34.
    {
        sent.clear();
        proc.requestSendAll();
        run (20);
        bool ok = sent.size() == 5;
        if (ok)
        {
            ok = sent[0].size() == 59 && sent[0][5] == 0x30
              && sent[1].size() == 67 && sent[1][6] == 0x01
              && sent[2].size() == 67 && sent[2][6] == 0x02
              && sent[3] == mks::sysex::patchParameter (5, 0x33, 1)
              && sent[4] == mks::sysex::patchParameter (5, 0x34, 0);
        }
        check (ok, "send all: patch APR, tone A APR, tone B APR, IPR 33, IPR 34");
    }

    // Loading a tone from the presets sends one APR and no IPRs.
    {
        sent.clear();
        mks::Tone t = mks::initTone();
        mks::setField (t, mks::toneFields[toneIndex ("cutoff")], 5);
        mks::setField (t, mks::toneFields[toneIndex ("env1A")], 99);
        proc.applyTone (0, t, true);
        run (20);
        check (sent.size() == 1 && sent[0] == mks::sysex::toneApr (5, 0, t), "a loaded tone goes as one APR");
    }

    // Host automation after a load still sends IPRs.
    {
        sent.clear();
        setParam (proc, "a_env1A", 10);
        run (3);
        check (sent.size() == 1 && sent[0] == mks::sysex::toneParameter (5, 0, 0x2f, 10), "automation after a load sends an IPR");
    }

    // A file holding APRs.
    {
        mks::Tone t = mks::initTone();
        mks::setName (t.data(), mks::toneNameLength, "FILE TONE");
        const auto a = mks::sysex::toneApr (5, 0, t);
        juce::MemoryBlock data (a.data(), a.size());
        juce::String message;
        sent.clear();
        check (proc.importSysex (data, message) && proc.getToneName (0) == "FILE TONE", "an APR file loads into tone A");
        run (10);
        check (sent.size() == 1 && sent[0] == a, "a loaded file goes to the unit as an APR");

        const auto exported = proc.exportSysex();
        check (exported.getSize() == 59 + 67 + 67, "export holds the patch and both tones");
    }

    // Bulk dump: BLD messages are collected while BACKUP listens, then parsed for the presets.
    {
        proc.startBackup();
        for (int n = 0; n < 3; ++n)
        {
            mks::Tone t = mks::initTone();
            mks::setName (t.data(), mks::toneNameLength, ("BULK " + juce::String (n + 1)).toRawUTF8());
            Bytes b { 0xf0, 0x41, 0x37, 0x05, 0x24, 0x20, 0x01, 0x00, (uint8_t) n };
            for (auto v : t) b.push_back (v);
            b.push_back (0xf7);
            proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size()));
        }
        check (proc.isBackupListening(), "backup is listening");
        proc.finishBackupForTest();
        const auto lib = proc.getToneLibrary();
        check (lib.size() == 3 && lib[1].label.contains ("BULK 2"), "the bulk dump's tones are in the presets");
        check (! proc.isBackupListening(), "backup is finished");
    }

    // State.
    {
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        sent.clear();
        Mks70Processor other;
        other.stopSenderThreadForTest();
        other.setMidiOutputForTest ([&] (const juce::MidiMessage& m) { sent.push_back (bytesOf (m)); });
        other.setStateInformation (state.getData(), (int) state.getSize());
        double t = 1000.0;
        for (int i = 0; i < 20; ++i) { t += 50.0; other.runSenderTick (t); }
        check (other.getToneName (0) == "FILE TONE" && getParam (other, "p_aTone") == 12, "state restores the sound");
        check (sent.size() == 5, "a known sound is recalled on load (send all)");
    }

    // A bank patch: patch APR, the bank's user tone for A, nothing for the ROM tone of B, then 33/34.
    {
        Mks70Processor::Bank bank;
        bank.name = "TEST";
        mks::Patch p = mks::initPatch();
        mks::setName (p.data(), mks::patchNameLength, "BANK PATCH");
        mks::setField (p, mks::patchFields[patchIndex ("aTone")], 2);
        mks::setField (p, mks::patchFields[patchIndex ("bTone")], 60);
        bank.patches[9] = p;
        bank.patchValid[9] = true;
        mks::Tone t = mks::initTone();
        mks::setName (t.data(), mks::toneNameLength, "BANK TONE");
        bank.tones[2] = t;
        bank.toneValid[2] = true;
        sent.clear();
        const auto line = proc.loadBankPatch (bank, 9);
        run (20);
        const bool ok = sent.size() == 4 && sent[0] == mks::sysex::patchApr (5, p) && sent[1] == mks::sysex::toneApr (5, 0, t)
                     && sent[2][7] == 0x33 && sent[3][7] == 0x34;
        check (ok && proc.getToneName (0) == "BANK TONE" && proc.getPatchName() == "BANK PATCH", "bank patch: patch APR + bank tone A, ROM tone B left to the unit");
        check (line.contains ("B2") && line.contains ("ROM"), "bank patch status names the slot and the ROM tone");
    }

    // After a patch APR the unit reports the tones it loaded from its own memory: the editor's tones wait
    // for that report, are sent after it, and the stale report does not reach the panel.
    {
        mks::Patch p = mks::initPatch();
        mks::setName (p.data(), mks::patchNameLength, "HOLD PATCH");
        mks::setField (p, mks::patchFields[patchIndex ("aTone")], 3);
        mks::setField (p, mks::patchFields[patchIndex ("bTone")], 4);
        Mks70Processor::Bank bank;
        bank.patches[0] = p;
        bank.patchValid[0] = true;
        mks::Tone ta = mks::initTone(), tb = mks::initTone(), memory = mks::initTone();
        mks::setName (ta.data(), mks::toneNameLength, "BANK A");
        mks::setName (tb.data(), mks::toneNameLength, "BANK B");
        mks::setName (memory.data(), mks::toneNameLength, "MEMORY");
        bank.tones[3] = ta; bank.toneValid[3] = true;
        bank.tones[4] = tb; bank.toneValid[4] = true;
        run (20);
        sent.clear();
        proc.loadBankPatch (bank, 0);
        run (2);
        const bool onlyPatch = sent.size() == 1 && sent[0] == mks::sysex::patchApr (5, p);
        for (int t = 0; t < 2; ++t)
        {
            const auto reply = mks::sysex::toneApr (5, t, memory);
            proc.receiveForTest (juce::MidiMessage::createSysExMessage (reply.data() + 1, (int) reply.size() - 2));
        }
        proc.applyIncomingForTest();
        run (4);   // 200 ms: well before the timeout
        const bool ok = onlyPatch && sent.size() >= 3 && sent[1] == mks::sysex::toneApr (5, 0, ta) && sent[2] == mks::sysex::toneApr (5, 1, tb);
        check (ok, "bank tones go after the unit reports its own tones for the patch");
        check (proc.getToneName (0) == "BANK A" && proc.getToneName (1) == "BANK B", "the unit's stale report does not replace the bank tones on the panel");
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
