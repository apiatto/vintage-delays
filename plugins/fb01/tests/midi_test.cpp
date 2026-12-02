// SysEx behaviour of the FB-01 Editor, without hardware: the output port is replaced by a sink.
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

void setParam (Fb01Processor& p, const juce::String& id, int value)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 ((float) value));
}

int getParam (Fb01Processor& p, const juce::String& id)
{
    return juce::roundToInt (p.apvts.getRawParameterValue (id)->load());
}

fb::sysex::Bytes bytesOf (const juce::MidiMessage& m)
{
    return fb::sysex::Bytes (m.getRawData(), m.getRawData() + m.getRawDataSize());
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    // Bit fields round-trip and stay inside their byte.
    {
        fb::Voice v = fb::initVoice();
        bool ok = true;
        for (int i = 0; i < fb::numParams; ++i)
        {
            const auto ref = fb::paramRef (i);
            for (int value : { ref.field->minValue, ref.field->maxValue, (ref.field->minValue + ref.field->maxValue) / 2 })
            {
                fb::Voice w = v;
                fb::setField (w, *ref.field, ref.op, value);
                if (fb::getField (w, *ref.field, ref.op) != value)
                    ok = false;
                for (int j = 0; j < fb::numParams; ++j)
                    if (j != i)
                    {
                        const auto other = fb::paramRef (j);
                        if (fb::getField (w, *other.field, other.op) != fb::getField (v, *other.field, other.op))
                            ok = false;
                    }
            }
        }
        check (ok, "every voice parameter round-trips without touching the others");

        fb::Voice w {};
        fb::setField (w, fb::operatorFields[11], 0, 2);    // KLS type of OP1 = 2: bit 1 only
        const int base = fb::operatorBlockBase (fb::blockOfOperator[0]);
        check (w[(size_t) base + 1] == 0x00 && w[(size_t) base + 3] == 0x80, "level scaling type split over $01 bit 7 and $03 bit 7");
        fb::setField (w, fb::operatorFields[1], 0, 127);   // level 127 = TL 0
        check (w[(size_t) base] == 0, "level 127 is total level 0");
        fb::setField (w, fb::voiceFields[2], -1, -12);
        check (w[0x0f] == 0xf4, "transpose -12 is two's complement");
        fb::setField (w, fb::operatorFields[0], 3, 1);     // OP4 on
        check (w[0x0b] == (1 << (3 + fb::blockOfOperator[3])), "operator enable bit in $0B");
    }

    // Messages.
    {
        const auto r = fb::sysex::requestInstrumentVoice (0, 0);
        check (r == fb::sysex::Bytes ({ 0xf0, 0x43, 0x75, 0x00, 0x28, 0x00, 0x00, 0xf7 }), "voice request for instrument 1 (manual p.47)");
        const auto pc = fb::sysex::voiceParameter (0, 2, 0x0c, 0x35);
        check (pc == fb::sysex::Bytes ({ 0xf0, 0x43, 0x75, 0x00, 0x1a, 0x4c, 0x05, 0x03, 0xf7 }), "voice parameter change, low nibble first (p.49)");
        const auto bank = fb::sysex::requestVoiceBank (0, 1);
        check (bank == fb::sysex::Bytes ({ 0xf0, 0x43, 0x75, 0x00, 0x20, 0x00, 0x01, 0xf7 }), "bank 2 request");

        fb::Voice v = fb::initVoice();
        fb::setName (v, "Brass");
        v[0x30] = 0x5a;   // reserved byte kept
        const auto dump = fb::sysex::instrumentVoiceDump (0, 0, v);
        check (dump.size() == 7 + 2 + 128 + 1 + 1, "instrument voice dump is 139 bytes");
        check (dump[7] == 0x01 && dump[8] == 0x00, "packet count 128 = 01 00");
        const auto p = fb::sysex::parse (dump.data(), dump.size());
        fb::Voice back {};
        check (p.kind == fb::sysex::Kind::instrumentVoice && p.checksumOk && fb::sysex::voiceFromPacket (p.packets[0], back) && back == v,
               "voice dump parses back with a valid checksum");
        auto broken = dump;
        broken[20] ^= 1;
        check (! fb::sysex::parse (broken.data(), broken.size()).checksumOk, "a corrupted dump fails the checksum");

        // A bank dump as the unit sends it: header packet (32 bytes in nibbles) + 48 voice packets.
        fb::sysex::Bytes b { 0xf0, 0x43, 0x75, 0x00, 0x00, 0x00, 0x00 };
        fb::sysex::appendPacket (b, fb::sysex::Bytes (64, 0));
        for (int i = 0; i < 48; ++i)
        {
            fb::Voice x = fb::initVoice();
            fb::setName (x, ("V" + juce::String (i)).toRawUTF8());
            fb::sysex::appendPacket (b, fb::sysex::nibbles (x.data(), x.size()));
        }
        b.push_back (0xf7);
        const auto pb = fb::sysex::parse (b.data(), b.size());
        const auto voices = fb::sysex::voicesFromBank (pb);
        char name[8];
        if (voices.size() == 48) fb::getName (voices[47], name);
        check (pb.kind == fb::sysex::Kind::voiceBank && voices.size() == 48 && juce::String (name).trim() == "V47", "bank dump: 48 voices");
    }

    // Processor.
    std::vector<juce::MidiMessage> sent;
    Fb01Processor proc;
    proc.stopSenderThreadForTest();
    proc.setMidiOutputForTest ([&sent] (const juce::MidiMessage& m) { sent.push_back (m); });
    proc.setSendGapsForTest (0.0, 0.0);
    proc.setSysChannel (1);
    double now = 1000.0;
    auto tick = [&] (int n = 1) { for (int i = 0; i < n; ++i) proc.runSenderTick (now += 50.0); };

    tick (5);
    check (sent.empty(), "a new instance sends nothing");

    setParam (proc, "algorithm", 4);
    tick();
    check (sent.size() == 1 && bytesOf (sent[0]) == fb::sysex::Bytes ({ 0xf0, 0x43, 0x75, 0x00, 0x18, 0x4c, 0x04, 0x00, 0xf7 }),
           "algorithm 5 -> voice byte $0C to instrument 1");
    sent.clear();

    setParam (proc, "op1_ar", 20);
    setParam (proc, "op1_d1r", 7);   // a different byte
    tick (3);
    check (sent.size() == 2, "two changed bytes -> two parameter messages");
    sent.clear();

    proc.requestGet();
    tick (3);
    check (sent.size() == 2 && bytesOf (sent[0]) == fb::sysex::requestCurrentConfig (0)
           && bytesOf (sent[1]) == fb::sysex::requestInstrumentVoice (0, 0), "GET asks for the configuration and the voice");
    sent.clear();

    // The unit answers with a voice: the panel follows, nothing is echoed back.
    {
        fb::Voice v = fb::initVoice();
        fb::setName (v, "EGrand");
        fb::setField (v, fb::voiceFields[0], -1, 6);
        fb::setField (v, fb::operatorFields[2], 2, 17);   // OP3 AR
        const auto dump = fb::sysex::instrumentVoiceDump (0, 0, v);
        proc.receiveForTest (juce::MidiMessage (dump.data(), (int) dump.size()));
        tick();
        check (sent.empty(), "nothing is sent while a dump waits for the parameters");
        proc.applyIncomingForTest();
        tick (4);
        check (getParam (proc, "algorithm") == 6 && getParam (proc, "op3_ar") == 17 && proc.getVoiceName().trim() == "EGrand",
               "a voice dump sets the panel");
        check (sent.empty(), "and is not echoed back to the unit");
        check (proc.soundKnown.load(), "the voice is known after a dump");
    }

    // A dump on another system channel is someone else's.
    {
        fb::Voice v = fb::initVoice();
        fb::setField (v, fb::voiceFields[0], -1, 1);
        const auto dump = fb::sysex::instrumentVoiceDump (5, 0, v);
        proc.receiveForTest (juce::MidiMessage (dump.data(), (int) dump.size()));
        proc.applyIncomingForTest();
        check (getParam (proc, "algorithm") == 6, "dumps on another system channel are ignored");
    }

    // Instrument parameters: dragging coalesces into the last value.
    for (int v = 0; v < 20; ++v)
        proc.setInstrumentParameter (0, fb::inst::level, 100 + v);
    tick (3);
    check (sent.size() == 1 && bytesOf (sent[0]) == fb::sysex::instrumentParameter (0, 0, fb::inst::level, 119),
           "a dragged instrument value goes out once, with its last value");
    sent.clear();

    proc.requestSendAll();
    tick (2);
    check (sent.size() == 1 && sent[0].getRawDataSize() == 139, "SEND TO UNIT sends one instrument voice dump");
    sent.clear();

    // Backup requests banks 1-2 and the configurations, in that order.
    proc.requestBackup();
    tick (4);
    check (sent.size() == 3 && bytesOf (sent[0]) == fb::sysex::requestVoiceBank (0, 0) && bytesOf (sent[1]) == fb::sysex::requestVoiceBank (0, 1)
           && bytesOf (sent[2]) == fb::sysex::requestAllConfigs (0), "backup asks for banks 1, 2 and all configurations");
    // The backup is not completed here: the bank answers below belong to the store test.

    sent.clear();

    // STORE: reads the bank, keeps a copy, writes it back with one slot replaced between protect OFF and ON,
    // then reads it again to check.
    {
        auto bankDump = [] (const std::vector<fb::Voice>& voices)
        {
            fb::sysex::Bytes header (64, 0);
            const char* name = "DX21_3";
            for (int k = 0; k < 6; ++k) { header[(size_t) (2 * k)] = (uint8_t) (name[k] & 15); header[(size_t) (2 * k + 1)] = (uint8_t) (name[k] >> 4); }
            return fb::sysex::voiceBankDump (0, 0, header, voices);
        };
        std::vector<fb::Voice> bank;
        for (int i = 0; i < 48; ++i)
        {
            fb::Voice x = fb::initVoice();
            fb::setName (x, ("OLD" + juce::String (i)).toRawUTF8());
            bank.push_back (x);
        }
        juce::String message;
        setParam (proc, "algorithm", 2);
        proc.setVoiceName ("NewOne");
        const auto edited = proc.currentVoice();
        tick (10);
        sent.clear();
        check (proc.requestStore (0, 5, message), "STORE starts");
        tick (2);
        check (sent.size() == 1 && bytesOf (sent[0]) == fb::sysex::requestVoiceBank (0, 0), "STORE first reads the bank");
        sent.clear();

        const auto copies = proc.getBackupFolder().getChildFile ("Before store");
        copies.deleteRecursively();
        const auto dump = bankDump (bank);
        proc.receiveForTest (juce::MidiMessage (dump.data(), (int) dump.size()));
        proc.applyIncomingForTest();
        tick (80);   // the bank takes about 2 s on the cable
        check (sent.size() == 4, "then protect OFF, the bank, protect ON, and a read to check");
        if (sent.size() == 4)
        {
            check (bytesOf (sent[0]) == fb::sysex::systemParameter (0, fb::sysex::sysMemoryProtect, 0)
                   && bytesOf (sent[2]) == fb::sysex::systemParameter (0, fb::sysex::sysMemoryProtect, 1)
                   && bytesOf (sent[3]) == fb::sysex::requestVoiceBank (0, 0), "protect OFF / ON are both sent, not merged");
            const auto b = bytesOf (sent[1]);
            const auto pb = fb::sysex::parse (b.data(), b.size());
            const auto written = fb::sysex::voicesFromBank (pb);
            bool othersKept = written.size() == 48;
            for (size_t k = 0; othersKept && k < 48; ++k)
                if (k != 5 && written[k] != bank[k]) othersKept = false;
            check (pb.kind == fb::sysex::Kind::voiceBank && pb.checksumOk && b.size() == 6363, "the bank goes out complete (6363 bytes)");
            check (othersKept && written[5] == edited, "only slot 6 changes, the other 47 voices are kept");
            check (pb.packets.size() == 49 && pb.packets[0] == fb::sysex::parse (dump.data(), dump.size()).packets[0], "the bank header (name) is kept");
        }
        check (copies.findChildFiles (juce::File::findFiles, false, "*.syx").size() == 1, "a copy of the bank is saved before writing");
        sent.clear();

        bank[5] = edited;
        const auto back = bankDump (bank);
        proc.receiveForTest (juce::MidiMessage (back.data(), (int) back.size()));
        proc.applyIncomingForTest();
        const auto st = proc.takeStatus();
        check (st.contains ("checked") && ! proc.isStoreBusy(), "the read-back confirms the store");
        check (! proc.requestStore (2, 0, message), "ROM banks cannot be stored to");
    }

    // Library: save a voice, find it in the scan, load it.
    {
        proc.getLibraryFolder().deleteRecursively();
        juce::File written;
        check (proc.saveToLibrary ("Brass bright", written) && written.getFileName() == "Brass bright.syx", "a voice is saved to the library");
        juce::File second;
        proc.saveToLibrary ("Brass bright", second);
        check (second != written && second.existsAsFile(), "saving the same name again does not overwrite");
        const auto groups = proc.scanLibrary();
        bool found = false;
        for (const auto& g : groups)
            if (g.name == "My voices" && g.voices.size() == 2)
                found = true;
        check (found, "the library lists the saved voices");
        sent.clear();
        setParam (proc, "algorithm", 7);
        tick (80);
        sent.clear();
        for (const auto& g : groups)
            if (g.name == "My voices")
                proc.loadPreset (g.voices[0]);
        tick (3);
        check (getParam (proc, "algorithm") == 2 && sent.size() == 1 && sent[0].getRawDataSize() == 139,
               "a preset goes to the panel and to the instrument as one voice dump");
        proc.getLibraryFolder().deleteRecursively();
    }

    std::printf (failures == 0 ? "\nall tests passed\n" : "\n%d test(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
