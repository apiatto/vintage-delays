// MIDI behaviour of the microKORG editor without hardware: packing, the program layout, and the
// processor against a fake output. The main point is the pacing that keeps the unit from freezing:
// one message at a time at MIDI speed, a request waits for its answer, values are coalesced, an NRPN
// is never split, dumps are debounced, the unit's echo is not sent back, and nothing goes out alone.
#include "../Source/PluginProcessor.h"
#include <cstdio>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

struct Sink
{
    std::vector<mk::Bytes> sent;
    void operator() (const juce::MidiMessage& m) { sent.emplace_back (m.getRawData(), m.getRawData() + m.getRawDataSize()); }
};

static int idx (const char* id) { return MkProcessor::paramIndex (id); }

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    // Packing: 7 bytes -> 8, bit 7 of byte j in bit j of the first byte.
    {
        const uint8_t d[] = { 0x80, 0x01, 0xff, 0x7f, 0x00, 0x81, 0x02, 0x90, 0x10 };
        const auto p = mk::pack (d, sizeof (d));
        CHECK (p.size() == 11);
        CHECK (p[0] == 0x25 && p[1] == 0x00 && p[3] == 0x7f && p[6] == 0x01);
        CHECK (p[8] == 0x01 && p[9] == 0x10 && p[10] == 0x10);
        const auto u = mk::unpack (p.data(), p.size());
        CHECK (u.size() == sizeof (d) && std::equal (u.begin(), u.end(), d));
        CHECK (mk::packedSize (254) == 291);
        mk::Program prog = mk::initProgram();
        const auto m = mk::currentProgramDump (2, prog);
        CHECK (m.size() == 297 && m[0] == 0xf0 && m[1] == 0x42 && m[2] == 0x32 && m[3] == 0x58 && m[4] == 0x40 && m[296] == 0xf7);
        auto parsed = mk::parse (m.data(), m.size());
        CHECK (parsed.has_value() && parsed->func == mk::currentDump && parsed->channel == 2);
        CHECK (parsed && std::equal (prog.begin(), prog.end(), parsed->data.begin()));
        // A truncated dump is refused.
        mk::Bytes bad (m.begin(), m.begin() + 200);
        bad.push_back (0xf7);
        CHECK (! mk::parse (bad.data(), bad.size()).has_value());
        CHECK (mk::request (0, mk::currentRequest) == mk::Bytes ({ 0xf0, 0x42, 0x30, 0x58, 0x10, 0xf7 }));
        CHECK (mk::writeProgram (0, 77) == mk::Bytes ({ 0xf0, 0x42, 0x30, 0x58, 0x11, 0x00, 77, 0xf7 }));
        CHECK (mk::slotLabel (0) == "A.11" && mk::slotLabel (63) == "A.88" && mk::slotLabel (64) == "b.11" && mk::slotLabel (127) == "b.88");
    }

    // Program fields.
    {
        mk::Program p = mk::initProgram();
        const auto& ps = mk::params();
        CHECK ((int) ps.size() == mk::numParams);
        for (const auto& prm : ps)
        {
            mk::write (p, prm, prm.def->max);
            CHECK (mk::read (p, prm) == prm.def->max);
            mk::write (p, prm, prm.def->min);
            CHECK (mk::read (p, prm) == prm.def->min);
        }
        p = mk::initProgram();
        mk::write (p, ps[(size_t) idx ("voice")], 2);
        CHECK (((p[16] >> 4) & 3) == 3 && mk::voiceMode (p) == mk::Voice::vocoder);
        CHECK ((p[16] & 0xc0) == 0x40);   // the fixed bits stay
        mk::write (p, ps[(size_t) idx ("arp_tempo")], 300);
        CHECK (p[30] == 1 && p[31] == 44);
        mk::write (p, ps[(size_t) idx ("arp_swing")], -50);
        CHECK (p[36] == 206 && mk::read (p, ps[(size_t) idx ("arp_swing")]) == -50);
        mk::write (p, ps[(size_t) idx ("t2_cutoff")], 33);
        CHECK (p[146 + 20] == 33);
        mk::write (p, ps[(size_t) idx ("t1_osc_mod")], 2);
        mk::write (p, ps[(size_t) idx ("t1_osc2_wave")], 1);
        CHECK (p[38 + 12] == 0x21);
        mk::write (p, ps[(size_t) idx ("t1_p3_dst")], 5);
        mk::write (p, ps[(size_t) idx ("t1_p3_src")], 6);
        CHECK (p[38 + 48] == 0x56);
        mk::setName (p, "Polysix Pad");
        CHECK (mk::getName (p) == "Polysix Pad");
        CHECK (mk::displayName (p) == "Polysix Pad");
        {
            // Unnamed programs (the unit sends 12 spaces): a description instead.
            auto q = mk::initProgram();
            mk::setName (q, "");
            CHECK (mk::getName (q).empty());
            q[38 + 7] = 1;   // OSC1 pulse
            CHECK (mk::displayName (q) == "(Pulse)");
            q[16] = (uint8_t) ((q[16] & 0xcf) | 0x20);   // layer
            CHECK (mk::displayName (q) == "(Layer Pulse)");
            q[16] = (uint8_t) (q[16] | 0x30);            // vocoder
            CHECK (mk::displayName (q) == "(Vocoder)");
        }
        // Live values
        const auto& wave = *ps[(size_t) idx ("t1_osc1_wave")].def;
        for (int v = 0; v < 8; ++v)
            CHECK (mk::fromLive (wave, mk::liveValue (wave, v)) == v);
        const auto& semi = *ps[(size_t) idx ("t1_osc2_semi")].def;
        CHECK (mk::liveValue (semi, 40) == 1 && mk::liveValue (semi, 64) == 64 && mk::liveValue (semi, 88) == 127);
        for (int v = 40; v <= 88; ++v)
            CHECK (mk::fromLive (semi, mk::liveValue (semi, v)) == v);
        const auto& gate = *ps[(size_t) idx ("arp_gate")].def;
        CHECK (mk::liveValue (gate, 100) == 127 && mk::liveValue (gate, 21) == 27);
        const auto& at = *ps[(size_t) idx ("arp_type")].def;
        for (int v = 0; v < 6; ++v)
            CHECK (mk::fromLive (at, mk::liveValue (at, v)) == v);
    }

    const auto tempData = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("microkorg-test-data");
    tempData.deleteRecursively();
    MkProcessor::setDataFolderForTest (tempData);

    MkProcessor proc;
    proc.stopSenderThreadForTest();
    Sink sink;
    double t = 1000.0;
    proc.setNowForTest (t);
    auto tick = [&] (double ms) { for (double e = 0; e < ms; e += 2.0) { t += 2.0; proc.setNowForTest (t); proc.runSenderTick (t); } };

    // Nothing without an output, nothing on its own.
    proc.setValue (idx ("t1_cutoff"), 50);
    tick (500);
    CHECK (sink.sent.empty());
    proc.setMidiOutputForTest ([&sink] (const juce::MidiMessage& m) { sink (m); });
    tick (500);
    CHECK (sink.sent.empty());

    // GET: one request, then waits for the answer before anything else.
    proc.requestGet();
    tick (10);
    CHECK (sink.sent.size() == 1 && sink.sent[0] == mk::request (0, mk::currentRequest));
    tick (300);
    CHECK (sink.sent.size() == 1);   // the global request waits
    mk::Program unit = mk::initProgram();
    mk::setName (unit, "Unit Sound");
    mk::write (unit, mk::params()[(size_t) idx ("voice")], 1);   // layer
    mk::write (unit, mk::params()[(size_t) idx ("t1_cutoff")], 77);
    {
        const auto m = mk::currentProgramDump (0, unit);
        proc.receiveForTest (juce::MidiMessage (m.data(), (int) m.size()));
        proc.applyIncomingForTest();
    }
    CHECK (proc.getProgramName() == "Unit Sound" && proc.isSoundKnown());
    CHECK (proc.getValue (idx ("t1_cutoff")) == 77);
    tick (100);
    CHECK (sink.sent.size() == 2 && sink.sent[1] == mk::request (0, mk::globalRequest));
    tick (2000);   // the global request times out
    tick (100);
    const size_t afterGet = sink.sent.size();
    CHECK (afterGet == 2);   // GET's parameter updates are not echoed to the unit

    // Live edit of a CC parameter: Timbre Select first, then the CC; coalesced while waiting.
    sink.sent.clear();
    proc.setValue (idx ("t1_cutoff"), 60);
    proc.setValue (idx ("t1_cutoff"), 61);
    proc.setValue (idx ("t1_cutoff"), 62);
    tick (40);
    CHECK (sink.sent.size() == 2);
    CHECK (sink.sent.size() >= 2 && sink.sent[0] == mk::Bytes ({ 0xb0, 95, 0 }) && sink.sent[1] == mk::Bytes ({ 0xb0, 74, 62 }));
    // Timbre 2 in layer mode: selects timbre 2 first.
    sink.sent.clear();
    proc.setValue (idx ("t2_resonance"), 99);
    tick (40);
    CHECK (sink.sent.size() == 2 && sink.sent[0] == mk::Bytes ({ 0xb0, 95, 127 }) && sink.sent[1] == mk::Bytes ({ 0xb0, 71, 99 }));
    // Same timbre again: no new select.
    sink.sent.clear();
    proc.setValue (idx ("t2_resonance"), 98);
    tick (40);
    CHECK (sink.sent.size() == 1);

    // An NRPN goes out whole, in one go.
    sink.sent.clear();
    proc.setValue (idx ("arp_on"), 1);
    tick (40);
    CHECK (sink.sent.size() == 3 && sink.sent[0] == mk::Bytes ({ 0xb0, 99, 0 }) && sink.sent[1] == mk::Bytes ({ 0xb0, 98, 2 }) && sink.sent[2] == mk::Bytes ({ 0xb0, 6, 127 }));

    // A parameter without CC: one dump, debounced, at most one every 250 ms while moving.
    sink.sent.clear();
    for (int i = 0; i < 50; ++i)
    {
        proc.setValue (idx ("eq_hi_gain"), 52 + (i % 24));
        tick (20);
    }
    tick (600);
    int dumps = 0;
    for (const auto& m : sink.sent)
        dumps += (m.size() == 297 && m[4] == 0x40) ? 1 : 0;
    CHECK (dumps >= 3 && dumps <= 6);   // 1 s of movement + the final value
    CHECK (! sink.sent.empty() && sink.sent.back().size() == 297);
    {
        auto last = mk::parse (sink.sent.back().data(), sink.sent.back().size());
        CHECK (last && last->data[27] == (uint8_t) (52 + (49 % 24)));
    }

    // Pacing: after a dump, nothing for its transmission time plus the pause.
    sink.sent.clear();
    proc.sendToUnit();
    proc.setValue (idx ("t1_cutoff"), 10);
    tick (4);
    CHECK (sink.sent.size() == 1 && sink.sent[0].size() == 297);
    tick (90);
    CHECK (sink.sent.size() == 1);   // 297 bytes = 95 ms on the wire
    tick (100);
    CHECK (sink.sent.size() >= 2);

    // The unit's echo of what we sent is not applied or sent back; a real knob move is applied.
    sink.sent.clear();
    proc.setValue (idx ("t1_cutoff"), 40);
    tick (40);
    sink.sent.clear();
    proc.receiveForTest (juce::MidiMessage::controllerEvent (1, 74, 40));
    proc.applyIncomingForTest();
    tick (100);
    CHECK (sink.sent.empty());
    proc.receiveForTest (juce::MidiMessage::controllerEvent (1, 74, 90));
    proc.applyIncomingForTest();
    tick (100);
    CHECK (proc.getValue (idx ("t1_cutoff")) == 90 || proc.getValue (idx ("t2_cutoff")) == 90);
    CHECK (sink.sent.empty());   // a value from the unit is not sent back
    // Nothing goes out while the unit is talking.
    sink.sent.clear();
    proc.setValue (idx ("t1_resonance"), 5);
    proc.receiveForTest (juce::MidiMessage::controllerEvent (1, 7, 100));
    tick (10);
    CHECK (sink.sent.empty());
    tick (60);
    CHECK (! sink.sent.empty());

    // Vocoder program: every edit goes as a dump.
    sink.sent.clear();
    proc.setValue (idx ("voice"), 2);
    tick (400);
    sink.sent.clear();
    proc.setValue (idx ("t1_cutoff"), 22);
    tick (400);
    CHECK (sink.sent.size() == 1 && sink.sent[0].size() == 297);
    proc.setValue (idx ("voice"), 1);
    tick (400);

    // WRITE: the program, then the write request, and it waits for 21.
    sink.sent.clear();
    proc.writeProgram (5);
    tick (300);
    CHECK (sink.sent.size() == 2 && sink.sent[0].size() == 297 && sink.sent[1] == mk::writeProgram (0, 5));
    proc.setValue (idx ("t1_cutoff"), 23);
    tick (300);
    CHECK (sink.sent.size() == 2);   // waiting for the confirmation
    {
        const auto m = mk::request (0, mk::writeCompleted);
        proc.receiveForTest (juce::MidiMessage (m.data(), (int) m.size()));
        proc.applyIncomingForTest();
    }
    tick (200);
    CHECK (sink.sent.size() >= 3);

    // BACKUP: all data answer -> library and a file.
    sink.sent.clear();
    proc.requestBackup();
    tick (20);
    CHECK (sink.sent.size() == 1 && sink.sent[0] == mk::request (0, mk::allRequest));
    {
        std::vector<uint8_t> all ((size_t) (mk::programBytes * mk::numPrograms + mk::globalBytes), 0);
        for (int i = 0; i < 128; ++i)
        {
            auto p = mk::initProgram();
            mk::setName (p, "Prog " + std::to_string (i));
            std::memcpy (all.data() + i * mk::programBytes, p.data(), mk::programBytes);
        }
        all[(size_t) (mk::programBytes * mk::numPrograms + 17)] = 0x45;   // CC filter on
        const auto m = mk::dump (0, mk::allDump, all.data(), all.size());
        proc.receiveForTest (juce::MidiMessage (m.data(), (int) m.size()));
        proc.applyIncomingForTest();
    }
    CHECK (proc.getLibrary().valid && mk::getName (proc.getLibrary().programs[17]) == "Prog 17");
    juce::Array<juce::File> files;
    tempData.getChildFile ("Backups").findChildFiles (files, juce::File::findFiles, false, "Backup *.syx");
    CHECK (files.size() == 1);
    if (files.size() == 1)
    {
        MkProcessor other;
        CHECK (other.getLibrary().valid && mk::getName (other.getLibrary().programs[100]) == "Prog 100");
    }

    // Unnamed programs from the unit get the name of the same sound in a bank file.
    {
        const auto refFolder = tempData.getSiblingFile ("mk_names_ref");
        refFolder.deleteRecursively();
        refFolder.createDirectory();
        MkProcessor::addNameSearchFolderForTest (refFolder);
        std::vector<uint8_t> named ((size_t) (mk::programBytes * mk::numPrograms), 0), unnamed = named;
        for (int i = 0; i < 128; ++i)
        {
            auto p = mk::initProgram();
            p[60] = (uint8_t) i;
            p[61] = 0x55;
            p[15] = 0x14;
            mk::setName (p, "Ref " + std::to_string (i));
            std::memcpy (named.data() + i * mk::programBytes, p.data(), mk::programBytes);
            mk::setName (p, "");
            if (i % 3 == 0)
                p[15] = 0x94;              // the unit's bit 7 on byte 15
            if (i == 127)
                p[62] = (uint8_t) (p[62] ^ 1);   // a different sound: stays unnamed
            std::memcpy (unnamed.data() + i * mk::programBytes, p.data(), mk::programBytes);
        }
        const auto ref = mk::dump (0, mk::programsDump, named.data(), named.size());
        refFolder.getChildFile ("Factory.syx").replaceWithData (ref.data(), ref.size());
        const auto unit = mk::dump (0, mk::programsDump, unnamed.data(), unnamed.size());
        const auto unitFile = refFolder.getSiblingFile ("mk_unit_bank.syx");
        unitFile.replaceWithData (unit.data(), unit.size());
        MkProcessor other;
        CHECK (other.loadBank (unitFile));
        const auto& lib = other.getLibrary();
        CHECK (mk::getName (lib.programs[0]) == "Ref 0");
        CHECK (mk::getName (lib.programs[3]) == "Ref 3");
        CHECK (mk::getName (lib.programs[100]) == "Ref 100");
        CHECK (lib.programs[3][15] == 0x94);   // sound bytes untouched
        CHECK (mk::getName (lib.programs[127]).empty());
        CHECK (mk::displayName (lib.programs[127])[0] == '(');
        // Two sides: open on the bottom, copy into the top, save the top as a 4C bank.
        CHECK (other.loadBank (refFolder.getChildFile ("Factory.syx"), 1));
        CHECK (other.getLibrary (1).valid && mk::getName (other.getLibrary (1).programs[5]) == "Ref 5");
        CHECK (! other.getLibrary (0).modified);
        other.copyProgram (other.getLibrary (1).programs[5], 0, 127);
        CHECK (other.getLibrary (0).modified && mk::getName (other.getLibrary (0).programs[127]) == "Ref 5");
        const auto saved = refFolder.getChildFile ("Saved.syx");
        CHECK (other.saveBank (saved, 0) && ! other.getLibrary (0).modified);
        {
            const auto b = other.readBank (saved);
            CHECK (b.has_value() && mk::getName ((*b)[127]) == "Ref 5" && mk::getName ((*b)[100]) == "Ref 100");
            CHECK (saved.getSize() == 37163);
        }
        unitFile.deleteFile();
        refFolder.deleteRecursively();
    }

    // Global: the unit's CC map is used for live edits and for knob moves from the unit.
    {
        mk::Bytes g ((size_t) mk::globalBytes, 0);
        for (int i = 0; i < mk::ccMapSize; ++i)
            g[(size_t) (mk::global::ccMap + i)] = 0xff;   // all off
        g[(size_t) (mk::global::ccMap + 12)] = 20;        // cutoff on CC 20
        g[(size_t) mk::global::timbreCc] = 95;
        g[(size_t) mk::global::sysexFilter] = 0x80;
        g[(size_t) mk::global::filters] = 0x45;
        tick (600);
        sink.sent.clear();
        proc.readGlobal();
        tick (20);
        CHECK (sink.sent.size() == 1 && sink.sent[0] == mk::request (0, mk::globalRequest));
        const auto m = mk::dump (0, mk::globalDump, g.data(), g.size());
        proc.receiveForTest (juce::MidiMessage (m.data(), (int) m.size()));
        proc.applyIncomingForTest();
        CHECK (proc.getGlobal().size() == (size_t) mk::globalBytes);
        CHECK (proc.getLiveCc (*mk::params()[(size_t) idx ("t1_cutoff")].def) == 20);
        CHECK (proc.getLiveCc (*mk::params()[(size_t) idx ("t1_resonance")].def) == -1);
        tick (100);
        sink.sent.clear();
        proc.setValue (idx ("t1_cutoff"), 33);
        tick (40);
        CHECK (! sink.sent.empty() && sink.sent.back() == mk::Bytes ({ 0xb0, 20, 33 }));
        // A parameter whose CC is off goes as a program dump.
        sink.sent.clear();
        proc.setValue (idx ("t1_resonance"), 44);
        tick (600);
        CHECK (sink.sent.size() == 1 && sink.sent[0].size() == 297);
        // CC 20 from the unit moves the cutoff; CC 74 no longer does.
        proc.receiveForTest (juce::MidiMessage::controllerEvent (1, 20, 70));
        proc.applyIncomingForTest();
        CHECK (proc.getValue (idx ("t1_cutoff")) == 70 || proc.getValue (idx ("t2_cutoff")) == 70);
        proc.receiveForTest (juce::MidiMessage::controllerEvent (1, 74, 11));
        proc.applyIncomingForTest();
        CHECK (proc.getValue (idx ("t1_cutoff")) != 11 && proc.getValue (idx ("t2_cutoff")) != 11);
        // Sending the Global: SysEx reception forced on, confirmation awaited, then read back.
        tick (600);
        sink.sent.clear();
        auto edited = proc.getGlobal();
        edited[(size_t) mk::global::sysexFilter] = 0;
        edited[(size_t) mk::global::transpose] = 2;
        CHECK (proc.sendGlobal (edited));
        tick (20);
        CHECK (sink.sent.size() == 1 && sink.sent[0].size() == 235 && sink.sent[0][4] == mk::globalDump);
        if (sink.sent.size() == 1)
        {
            const auto back = mk::parse (sink.sent[0].data(), sink.sent[0].size());
            CHECK (back && (back->data[(size_t) mk::global::sysexFilter] & 0x80) && back->data[(size_t) mk::global::transpose] == 2);
        }
        tick (200);
        CHECK (sink.sent.size() == 1);   // waiting for DATA LOAD COMPLETED
        const auto ok = mk::request (0, mk::loadCompleted);
        proc.receiveForTest (juce::MidiMessage (ok.data(), (int) ok.size()));
        proc.applyIncomingForTest();
        tick (100);
        CHECK (sink.sent.size() == 2 && sink.sent[1] == mk::request (0, mk::globalRequest));
        tick (2000);
    }

    // State round trip, without sending anything.
    {
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        MkProcessor other;
        other.stopSenderThreadForTest();
        Sink s2;
        other.setMidiOutputForTest ([&s2] (const juce::MidiMessage& m) { s2 (m); });
        other.setStateInformation (state.getData(), (int) state.getSize());
        double t2 = 0;
        for (int i = 0; i < 500; ++i) { t2 += 2; other.setNowForTest (t2); other.runSenderTick (t2); }
        CHECK (s2.sent.empty());
        CHECK (other.getProgramName() == proc.getProgramName());
        CHECK (other.getValue (idx ("t1_cutoff")) == proc.getValue (idx ("t1_cutoff")));
    }

    tempData.deleteRecursively();
    std::printf ("%d/%d checks passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
