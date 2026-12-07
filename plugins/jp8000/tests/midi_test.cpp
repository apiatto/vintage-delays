// MIDI behaviour of the JP-8000 editor without hardware: the SysEx builders and address map, then
// the GET / live edit / backup / write flow of the processor against a fake output. The main point
// is the pacing: one request at a time, a pause after every message, nothing echoed back.
#include "../Source/PluginProcessor.h"
#include <cstdio>
#include <set>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static jp::Bytes hexBytes (const char* s)
{
    juce::MemoryBlock mb;
    mb.loadFromHexString (s);
    return jp::Bytes (static_cast<const uint8_t*> (mb.getData()), static_cast<const uint8_t*> (mb.getData()) + mb.getSize());
}

static jp::Bytes dt (jp::Address a, std::initializer_list<uint8_t> d)
{
    const jp::Bytes b (d);
    return jp::dt1 (0x10, a, b.data(), b.size());
}

static jp::Patch makePatch (const char* name, int cutoff)
{
    jp::Patch p {};
    jp::setName (p.data(), name);
    p[0x29] = (uint8_t) cutoff;
    p[0x1e] = 0;   // super saw
    p[0x43] = 2; p[0x44] = 2;
    return p;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    // Messages and checksum (Roland: 128 - (sum & 7F)).
    CHECK (jp::rq1 (0x10, jp::patchInPerfAddr (jp::tempPerf, 0), jp::patchBytes8000) == hexBytes ("F0 41 10 00 06 11 01 00 40 00 00 00 01 6F 4F F7"));
    CHECK (dt (jp::addOffset (jp::patchInPerfAddr (jp::tempPerf, 0), 0x29), { 0x40 })
           == hexBytes ("F0 41 10 00 06 12 01 00 40 29 40 56 F7"));
    // Address map
    CHECK (jp::userPatchAddr (1) == jp::addr (0x02, 0x00, 0x02, 0x00));
    CHECK (jp::userPatchAddr (64) == jp::addr (0x02, 0x01, 0x00, 0x00));
    CHECK (jp::userPerfAddr (63) == jp::addr (0x03, 0x3f, 0x00, 0x00));
    CHECK (jp::addOffset (jp::patchInPerfAddr (jp::tempPerf, 1), 0x98) == jp::addr (0x01, 0x00, 0x43, 0x18));
    {
        // Offsets are linear (address 01 05 inside a patch = byte 0x85).
        CHECK (jp::addOffset (jp::userPatchAddr (127), 0x85) == jp::addr (0x02, 0x01, 0x7f, 0x05));
        auto l = jp::locate (jp::addr (0x02, 0x01, 0x7f, 0x05));   // B88, byte 0x85
        CHECK (l.kind == jp::Location::userPatch && l.index == 127 && l.offset == 0x85);
        l = jp::locate (jp::addr (0x03, 0x05, 0x43, 0x10));
        CHECK (l.kind == jp::Location::perfPatch && l.perf == 5 && l.index == 1 && l.offset == 0x90);
        l = jp::locate (jp::addr (0x01, 0x00, 0x11, 0x02));
        CHECK (l.kind == jp::Location::perfPart && l.perf == -1 && l.index == 1 && l.offset == 2);
    }
    CHECK (jp::patchLabel (0) == "A11" && jp::patchLabel (63) == "A88" && jp::patchLabel (64) == "B11" && jp::perfLabel (63) == "88");
    {
        auto m = dt (jp::tempPerf, { 1, 2, 3 });
        CHECK (jp::parse (m.data(), m.size()).has_value());
        m[m.size() - 3] ^= 1;
        CHECK (! jp::parse (m.data(), m.size()).has_value());   // bad checksum
    }

    // Processor: its files go to a temporary folder, not to the user's Documents.
    const auto tempFolder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("jp8000_midi_test", "");
    tempFolder.createDirectory();
    JpProcessor::setDataFolderForTest (tempFolder);
    JpProcessor proc;
    proc.stopSenderThreadForTest();
    proc.setDeviceId (17);
    proc.setModel (jp::Model::jp8000);
    std::vector<jp::Bytes> sent;
    std::vector<double> sentAt;
    double t = 1000.0;
    proc.setMidiOutputForTest ([&sent, &sentAt, &t] (const juce::MidiMessage& m)
                               { sent.emplace_back (m.getRawData(), m.getRawData() + m.getRawDataSize()); sentAt.push_back (t); });
    proc.setNowForTest (t);
    auto tick = [&] (double ms) { const double end = t + ms; while (t < end) { t += 1.0; proc.setNowForTest (t); proc.runSenderTick (t); } };
    auto feed = [&] (const jp::Bytes& b) { proc.setNowForTest (t); proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); proc.applyIncomingForTest(); };
    auto set = [&proc] (const char* id, int v) { proc.setValue (JpProcessor::paramIndex (id), v); };
    auto get = [&proc] (const char* id) { return proc.getValue (JpProcessor::paramIndex (id)); };

    // A new instance sends nothing, even when a parameter moves.
    set ("CutoffFrequency", 40);
    tick (500);
    CHECK (sent.empty());

    // GET: five requests, and each waits for its answer.
    proc.requestGet();
    tick (300);
    CHECK (sent.size() == 1 && sent[0] == jp::rq1 (0x10, jp::tempPerf, 0x24));
    jp::Performance unit {};
    jp::setName (unit.common.data(), "Chariot Dual");
    unit.common[0x10] = 1;   // dual
    jp::set2 (unit.common.data() + 0x22, 136);   // tempo
    unit.part[0] = { 1, 10, 0, 24, 0, 0, 0, 0 };   // U:A13, channel 1
    unit.part[1] = { 1, 11, 1, 24, 0, 0, 0, 0 };   // channel 2
    unit.patch[0] = makePatch ("SuperSaw Ld", 90);
    unit.patch[1] = makePatch ("Warm Pad", 30);
    feed (jp::dt1 (0x10, jp::tempPerf, unit.common.data(), 0x24));
    tick (140);
    CHECK (sent.size() == 1);   // the JP-8000 needs a long pause after its answer
    tick (20);
    CHECK (sent.size() == 2 && sent[1] == jp::rq1 (0x10, jp::partAddr (jp::tempPerf, 0), 7));
    feed (jp::dt1 (0x10, jp::partAddr (jp::tempPerf, 0), unit.part[0].data(), 7));
    tick (200);
    feed (jp::dt1 (0x10, jp::partAddr (jp::tempPerf, 1), unit.part[1].data(), 7));
    tick (200);
    CHECK (sent.size() == 4 && sent[3] == jp::rq1 (0x10, jp::patchInPerfAddr (jp::tempPerf, 0), 239));
    CHECK (! proc.isSoundKnown());
    // The Upper patch request gets no answer: it is sent once more.
    tick (1700);
    CHECK (sent.size() == 5 && sent[4] == sent[3]);
    feed (jp::dt1 (0x10, jp::patchInPerfAddr (jp::tempPerf, 0), unit.patch[0].data(), 239));
    tick (200);
    feed (jp::dt1 (0x10, jp::patchInPerfAddr (jp::tempPerf, 1), unit.patch[1].data(), 239));
    tick (200);
    CHECK (sent.size() == 6);
    CHECK (proc.isSoundKnown());
    CHECK (proc.getPerformanceName() == "Chariot Dual" && proc.getPatchName (0) == "SuperSaw Ld" && proc.getPatchName (1) == "Warm Pad");
    CHECK (get ("CutoffFrequency") == 90 && get ("Tempo") == 136 && get ("KeyMode") == 1);

    // Reading must not echo anything back.
    sent.clear();
    tick (500);
    CHECK (sent.empty());

    // Live edit: one DT1 at the parameter's address; a fast drag sends the newest value.
    for (int v = 60; v <= 70; v += 5)
        set ("CutoffFrequency", v);
    tick (100);
    CHECK (sent.size() == 1 && sent[0] == dt (jp::addOffset (jp::patchInPerfAddr (jp::tempPerf, 0), 0x29), { 70 }));
    // Two values: the second waits for the pause.
    sent.clear(); sentAt.clear();
    set ("Resonance", 10);
    set ("AmpLevel", 100);
    tick (100);
    CHECK (sent.size() == 2 && sentAt.size() == 2 && sentAt[1] - sentAt[0] >= 20.0);
    // Two-byte value: both bytes go together.
    sent.clear();
    set ("Tempo", 140);
    tick (100);
    CHECK (sent.size() == 1 && sent[0] == dt (jp::addOffset (jp::tempPerf, 0x22), { 1, 12 }));

    // An edit made on the unit (SysEx from its panel) lands in the editor and is not sent back.
    sent.clear();
    feed (dt (jp::addOffset (jp::patchInPerfAddr (jp::tempPerf, 0), 0x2a), { 99 }));
    CHECK (get ("Resonance") == 99);
    tick (200);
    CHECK (sent.empty());
    // ...and a knob turned on the unit in MODE1 (CC 74 on the Upper channel).
    proc.receiveForTest (juce::MidiMessage::controllerEvent (1, 74, 33));
    proc.applyIncomingForTest();
    CHECK (get ("CutoffFrequency") == 33);
    tick (200);
    CHECK (sent.empty());
    // CC on the Lower channel changes the Lower patch, not the one on show.
    proc.receiveForTest (juce::MidiMessage::controllerEvent (2, 74, 12));
    proc.applyIncomingForTest();
    CHECK (get ("CutoffFrequency") == 33 && proc.getPerformance().patch[1][0x29] == 12);

    // Nothing goes out while the unit is talking.
    sent.clear();
    set ("AmpLevel", 50);
    proc.receiveForTest (juce::MidiMessage::controllerEvent (16, 1, 0));   // any input
    tick (5);
    CHECK (sent.empty());
    tick (50);
    CHECK (sent.size() == 1);

    // Part in edit: Lower. Panel Select goes to the unit, the parameters show the Lower patch.
    sent.clear();
    proc.setEditPart (1);
    CHECK (get ("CutoffFrequency") == 12);
    tick (100);
    CHECK (sent.size() == 1 && sent[0] == dt (jp::addOffset (jp::tempPerf, 0x12), { 1 }));
    sent.clear();
    set ("CutoffFrequency", 20);
    tick (100);
    CHECK (sent.size() == 1 && sent[0] == dt (jp::addOffset (jp::patchInPerfAddr (jp::tempPerf, 1), 0x29), { 20 }));

    // Name: one DT1 for the changed characters.
    sent.clear();
    proc.setPatchName ("Warm Pad 2");
    tick (100);
    CHECK (sent.size() == 1 && sent[0] == dt (jp::addOffset (jp::patchInPerfAddr (jp::tempPerf, 1), 9), { '2' }));

    // UNDO: the editor's changes go back to the values read.
    sent.clear();
    proc.undoEdits();
    tick (1000);
    CHECK (proc.getPatchName (1) == "Warm Pad" && get ("CutoffFrequency") == 30);
    CHECK (! sent.empty());
    const auto afterUndo = proc.getPerformance();
    CHECK (afterUndo.patch[0][0x29] == 90 && jp::get2 (afterUndo.common.data() + 0x22) == 136);
    proc.setEditPart (0);
    tick (100);

    // A request without an answer: the queue goes on after the timeout and GET reports it.
    sent.clear();
    proc.requestGet();
    tick (1000);
    CHECK (sent.size() == 1);
    tick (700);
    CHECK (sent.size() == 2 && sent[1] == sent[0]);   // asked once more
    tick (20000);
    proc.applyIncomingForTest();
    CHECK (sent.size() == 10 && ! proc.isBusy());
    CHECK (proc.getPatchName (0) == "SuperSaw Ld");   // the image was kept

    // WRITE a patch: the slot is read first, kept, then written and read back.
    sent.clear();
    proc.writePatch (2);   // A13
    tick (100);
    CHECK (sent.size() == 1 && sent[0] == jp::rq1 (0x10, jp::userPatchAddr (2), 239));
    const auto old = makePatch ("Old Patch", 5);
    feed (jp::dt1 (0x10, jp::userPatchAddr (2), old.data(), 239));
    tick (500);
    CHECK (tempFolder.getChildFile ("Before write").getNumberOfChildFiles (juce::File::findFiles) == 1);
    CHECK (sent.size() == 3 && sent[1] == jp::dt1 (0x10, jp::userPatchAddr (2), proc.getPerformance().patch[0].data(), 239)
           && sent[2] == jp::rq1 (0x10, jp::userPatchAddr (2), 239));
    feed (jp::dt1 (0x10, jp::userPatchAddr (2), proc.getPerformance().patch[0].data(), 239));
    tick (200);
    CHECK (! proc.isBusy() && proc.takeStatus().startsWith ("Written and verified"));
    CHECK (proc.getLibrary().hasPatch (2) && jp::nameOf (proc.getLibrary().patches[2].data()) == "SuperSaw Ld");
    // A slot that does not answer is not written.
    sent.clear();
    proc.writePatch (3);
    tick (4000);
    proc.applyIncomingForTest();
    CHECK (sent.size() == 2 && ! proc.isBusy());

    // BACKUP: system, 128 patches, 64 performances, one request at a time.
    sent.clear();
    proc.requestBackup();
    int answered = 0, requests = 0;
    std::set<int> lostOnce;   // patches 5 and 6 get no answer, patch 7 a damaged one, the first time
    int lost8 = 0;            // patch 8: no answer twice, asked again at the end of the backup
    int whole9 = 0, halves9 = 0;   // patch 9: never answers a whole-patch request, only the halves
    for (int guard = 0; guard < 4000 && proc.isBusy(); ++guard)
    {
        const auto before = sent.size();
        tick (40);
        proc.applyIncomingForTest();
        if (sent.size() == before)
            continue;
        CHECK (sent.size() == before + 1);
        auto p = jp::parse (sent.back().data(), sent.back().size());
        if (! p || p->command != 0x11)
            continue;
        ++requests;
        const int size = (p->data[1] << 14) | (p->data[2] << 7) | p->data[3];
        std::vector<uint8_t> data ((size_t) size, 0);
        const auto l = jp::locate (p->address);
        if (l.kind == jp::Location::userPatch)
        {
            auto pt = makePatch (("Bank " + juce::String (l.index)).toRawUTF8(), l.index);
            std::copy (pt.begin() + l.offset, pt.begin() + l.offset + size, data.begin());
        }
        if (l.kind == jp::Location::perfCommon)
            jp::setName (data.data(), ("Perf " + juce::String (l.perf)).toStdString());
        auto answer = jp::dt1 (0x10, p->address, data.data(), data.size());
        if (l.kind == jp::Location::userPatch && l.index == 8 && lost8++ < 2)
            continue;
        if (l.kind == jp::Location::userPatch && l.index == 9)
        {
            if (size > 128)
            {
                ++whole9;
                continue;
            }
            ++halves9;
        }
        if (l.kind == jp::Location::userPatch && l.index >= 5 && l.index <= 7 && lostOnce.insert (l.index).second)
        {
            if (l.index == 7)
            {
                answer.erase (answer.begin() + 100, answer.begin() + 164);   // 64 bytes lost on the cable
                feed (answer);
            }
            continue;
        }
        feed (answer);
        ++answered;
    }
    proc.applyIncomingForTest();
    CHECK (answered == 1 + 128 + 64 * 5 + 1 && requests == answered + 5 + whole9 && lost8 == 3);
    CHECK (whole9 == 4 && halves9 == 2);
    CHECK (proc.getLibrary().countPatches() == 128 && proc.getLibrary().countPerfs() == 64);
    CHECK (jp::nameOf (proc.getLibrary().patches[127].data()) == "Bank 127");
    CHECK (tempFolder.getChildFile ("Backups").getNumberOfChildFiles (juce::File::findFiles) == 1);

    // Bank and preset files
    const auto bankFile = tempFolder.getChildFile ("bank.syx");
    CHECK (proc.saveBank (bankFile));
    CHECK (proc.loadBank (bankFile) && proc.getLibrary().countPatches() == 128 && proc.getLibrary().countPerfs() == 64);
    CHECK (jp::nameOf (proc.getLibrary().perfs[63].common.data()) == "Perf 63");
    const auto presetFile = tempFolder.getChildFile ("preset.syx");
    CHECK (proc.savePreset (presetFile));
    sent.clear();
    proc.loadLibraryPatch (5);   // into the part in edit, one DT1 of the whole patch
    tick (300);
    CHECK (proc.getPatchName (0) == "Bank 5" && sent.size() == 1 && sent[0].size() == 239 + 12);
    CHECK (proc.loadPreset (presetFile) && proc.getPatchName (0) == "SuperSaw Ld");
    tick (300);

    // Two banks on show: copy a patch from the right one into the JP bank, save it, reload it.
    CHECK (proc.loadBank (bankFile, 1) && proc.getLibrary (1).countPatches() == 128 && ! proc.isLibraryModified (1));
    {
        const int rev = proc.getLibraryRevision();
        proc.copyPatch (proc.getLibrary (1), 127, 0, 3);
        CHECK (proc.isLibraryModified (0) && proc.getLibraryRevision() != rev);
        CHECK (jp::nameOf (proc.getLibrary (0).patches[3].data()) == "Bank 127");
        proc.copyPerformance (proc.getLibrary (1), 63, 0, 0);
        CHECK (jp::nameOf (proc.getLibrary (0).perfs[0].common.data()) == "Perf 63");
        const auto copyFile = tempFolder.getChildFile ("copy.syx");
        CHECK (proc.saveBank (copyFile, 0) && ! proc.isLibraryModified (0));
        auto back = JpProcessor::readBank (copyFile);
        CHECK (back != nullptr && jp::nameOf (back->patches[3].data()) == "Bank 127" && back->countPatches() == 128);
        sent.clear();
        proc.loadLibraryPatch (10, 1);
        tick (300);
        CHECK (proc.getPatchName (0) == "Bank 10" && sent.size() == 1);
        CHECK (proc.loadBank (bankFile) && proc.loadPreset (presetFile));
        tick (300);
    }
    // AURA half banks: 64 patches each saved at A11-A88; "... B" goes to B11-B88, the pair opens as 128.
    {
        auto writeHalf = [] (const juce::File& f, const char* prefix, int count)
        {
            juce::MemoryBlock mb;
            for (int i = 0; i < count; ++i)
            {
                auto pt = makePatch ((juce::String (prefix) + juce::String (i)).toRawUTF8(), i);
                auto m = jp::dt1 (0x10, jp::userPatchAddr (i), pt.data(), 239);
                mb.append (m.data(), m.size());
            }
            f.replaceWithData (mb.getData(), mb.getSize());
        };
        const auto onlyB = tempFolder.getChildFile ("Solo Patch B.syx");
        writeHalf (onlyB, "SB", 64);
        auto b = JpProcessor::readBank (onlyB);
        CHECK (b != nullptr && b->countPatches() == 64 && ! b->hasPatch (0) && b->hasPatch (64)
               && jp::nameOf (b->patches[64].data()) == "SB0" && jp::nameOf (b->patches[127].data()) == "SB63");
        const auto pairA = tempFolder.getChildFile ("Pair Patch A.syx"), pairB = tempFolder.getChildFile ("Pair Patch B.syx");
        writeHalf (pairA, "PA", 63);
        writeHalf (pairB, "PB", 64);
        auto fromB = JpProcessor::readBank (pairB), fromA = JpProcessor::readBank (pairA);
        CHECK (fromB != nullptr && fromB->countPatches() == 127 && jp::nameOf (fromB->patches[0].data()) == "PA0"
               && jp::nameOf (fromB->patches[64].data()) == "PB0" && ! fromB->hasPatch (63));
        CHECK (fromA != nullptr && fromA->countPatches() == 127 && jp::nameOf (fromA->patches[127].data()) == "PB63");
        auto plain = JpProcessor::readBank (bankFile);
        CHECK (plain != nullptr && plain->countPatches() == 128);
    }
    // DEC / INC on the part: bank USER and number via DT1, then the new patch is read.
    sent.clear();
    proc.stepProgram (1, false);
    tick (100);
    CHECK (sent.size() == 1 && sent[0] == dt (jp::partAddr (jp::tempPerf, 0), { 1, 11 }));

    // Project state: restored without sending anything.
    juce::MemoryBlock state;
    proc.getStateInformation (state);
    JpProcessor other;
    other.stopSenderThreadForTest();
    std::vector<jp::Bytes> otherSent;
    other.setMidiOutputForTest ([&otherSent] (const juce::MidiMessage& m) { otherSent.emplace_back (m.getRawData(), m.getRawData() + m.getRawDataSize()); });
    other.setTotalRecall (false);
    other.setStateInformation (state.getData(), (int) state.getSize());
    for (int i = 0; i < 200; ++i) other.runSenderTick (5000.0 + i * 25.0);
    other.applyIncomingForTest();
    CHECK (otherSent.empty() && other.getPatchName (0) == "SuperSaw Ld" && ! other.isSoundKnown());

    tempFolder.deleteRecursively();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
