// Renders the editor to a PNG: s550_snapshot out.png [tone|patch|multi|library|monitor] [scale]
// Fills the memory image with a scene shaped like Ale's MIDI-STACK D-50 disk (names as read from the unit on
// 20/12/2026, values partly made up), fed through the normal MIDI input path. Built only with
// -DVDC_BUILD_DOC_TOOLS=ON; on Linux run it under xvfb-run.
#include "../Source/PluginEditor.h"
#include <cmath>
#include <cstring>

static const s5::Param* findParam (const std::vector<s5::Param>& list, const char* id)
{
    for (auto& p : list)
        if (std::strcmp (p.id, id) == 0)
            return &p;
    return nullptr;
}

static void setP (uint8_t* block, const std::vector<s5::Param>& list, const char* id, int v)
{
    if (auto* p = findParam (list, id))
        s5::writeParam (block, *p, v);
}

static void setName (uint8_t* p, const char* s, int len)
{
    for (int i = 0; i < len; ++i)
        p[i] = (uint8_t) (*s ? *s++ : ' ');
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "s550-panel.png");
    const juce::String page = argc > 2 ? argv[2] : "tone";
    const float scale = argc > 3 ? (float) juce::String (argv[3]).getDoubleValue() : 1.0f;

    const auto tempData = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("s550-snapshot-data");
    tempData.deleteRecursively();
    S5Processor::setDataFolderForTest (tempData);

    S5Processor proc;
    proc.stopSenderThreadForTest();
    std::vector<s5::Bytes> sent;
    proc.setMidiOutputForTest ([&sent] (const juce::MidiMessage& m) { sent.emplace_back (m.getRawData(), m.getRawData() + m.getRawDataSize()); });
    proc.setNowForTest (1.0);   // test clock from the start (incoming data stamps it)
    auto feed = [&proc] (const s5::Bytes& b) { proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); };

    const char* patchNames[] = { "D50 Monster", "ChinaFantom", "D50'esque", "Gritarr(D50)", "PrettiOrgan", "1st Bass!", "Secret EP", "Nite" };
    const char* toneNames[] = { "0R Xpres", "Phantom", "Digiqire", "Fantasia", "Griitarr", "Staccat0", "Rok0rgan", "STUMP!",
                                "Mr. B", "EP Gen.", "FM GTR", "Intruder", "0KCorale" };
    const auto& tp = s5::toneParams();
    const auto& pp = s5::patchParams();

    for (int n = 0; n < s5::numTones; ++n)
    {
        std::vector<uint8_t> t (s5::toneBytes, 0);
        setName (t.data(), n < 13 ? toneNames[n] : "", s5::toneNameLen);
        if (n < 13)
        {
            setP (t.data(), tp, "origKey", n == 0 ? 78 : 60 + n);
            setP (t.data(), tp, "fineTune", n == 0 ? -9 : 0);
            setP (t.data(), tp, "level", 127);
            setP (t.data(), tp, "segLen", 3);
            setP (t.data(), tp, "startPoint", 400);
            setP (t.data(), tp, "endPoint", 29932);
            setP (t.data(), tp, "loopPoint", 22120);
            setP (t.data(), tp, "loopMode", 0);
            setP (t.data(), tp, "tvfSwitch", 1);
            setP (t.data(), tp, "tvfCutoff", 92);
            setP (t.data(), tp, "tvfReso", 18);
            setP (t.data(), tp, "tvfEgDepth", 64);
            setP (t.data(), tp, "lfoRate", 70);
            setP (t.data(), tp, "lfoDelay", 40);
            setP (t.data(), tp, "oscLfoDepth", 6);
            setP (t.data(), tp, "tvaSus", 3);
            setP (t.data(), tp, "tvaEnd", 4);
            setP (t.data(), tp, "tvfSus", 3);
            setP (t.data(), tp, "tvfEnd", 4);
            const int aL[] = { 127, 110, 96, 96, 0, 0, 0, 0 }, aR[] = { 120, 70, 60, 127, 50, 127, 127, 127 };
            const int fL[] = { 127, 80, 64, 64, 0, 0, 0, 0 }, fR[] = { 110, 50, 40, 127, 60, 127, 127, 127 };
            for (int i = 0; i < 8; ++i)
            {
                const auto k = juce::String (i + 1);
                setP (t.data(), tp, ("tvaL" + k).toRawUTF8(), aL[i]);
                setP (t.data(), tp, ("tvaR" + k).toRawUTF8(), aR[i]);
                setP (t.data(), tp, ("tvfL" + k).toRawUTF8(), fL[i]);
                setP (t.data(), tp, ("tvfR" + k).toRawUTF8(), fR[i]);
            }
        }
        for (auto& m : s5::dt1Block (0, s5::toneAddr (n), t.data(), t.size(), 128))
            feed (m);
    }
    for (int n = 0; n < s5::numPatches; ++n)
    {
        std::vector<uint8_t> p (s5::patchBytes, 0);
        setName (p.data(), n < 8 ? patchNames[n] : "", s5::patchNameLen);
        if (n < 8)
        {
            setP (p.data(), pp, "keyMode", n == 0 ? 3 : 0);
            setP (p.data(), pp, "bendRange", 2);
            setP (p.data(), pp, "outLevel", 127);
            setP (p.data(), pp, "velMix", 40);
            for (int k = 0; k < s5::numKeys; ++k)
            {
                p[(size_t) (s5::patchKey1 + k)] = (uint8_t) (k < 48 ? 2 * n : 2 * n + 1);
                p[(size_t) (s5::patchKey2 + k)] = (uint8_t) (n == 0 ? 2 : 31);
            }
        }
        for (auto& m : s5::dt1Block (0, s5::patchAddr (n), p.data(), p.size(), 128))
            feed (m);
    }
    {
        std::vector<uint8_t> f (512, 0);
        f[s5::fnExtCtrl] = 1;
        const uint8_t ch[] = { 0, 16, 13, 14, 15, 1, 16, 16 };   // as on Ale's disk
        for (int i = 0; i < 8; ++i)
        {
            f[(size_t) (s5::fnMultiCh + i)] = ch[i];
            f[(size_t) (s5::fnMultiPatch + i)] = (uint8_t) i;
            f[(size_t) (s5::fnMultiLevel + i)] = 127;
        }
        setName (f.data() + s5::fnLabel1, "MIDI-STACK  D-50 TEXTURES", s5::fnLabelLen);
        for (auto& m : s5::dt1Block (0, s5::functionBase, f.data(), f.size(), 128))
            feed (m);
        std::vector<uint8_t> mi (256, 0);
        mi[s5::miSysex] = 1;
        mi[s5::miRxBendRange] = 2;
        for (auto& m : s5::dt1Block (0, s5::midiBase, mi.data(), mi.size(), 128))
            feed (m);
    }
    proc.applyIncomingForTest();
    proc.selectTone (0);
    proc.selectPatch (0);
    proc.applyIncomingForTest();

    if (page == "wave")
    {
        // A made-up sample for the picture: a decaying, slightly detuned saw-ish tone, then a loop.
        sent.clear();
        proc.readToneWave();
        for (double ms = 1000.0; ms < 300000.0; ms += 2.0)
        {
            const size_t before = sent.size();
            proc.setNowForTest (ms);
            proc.runSenderTick (ms);
            for (size_t i = before; i < sent.size(); ++i)
                if (auto rq = s5::parse (sent[i].data(), sent[i].size()); rq && rq->cmd == s5::RQ1)
                {
                    const auto loc = s5::locate (rq->address);
                    std::vector<uint8_t> data (rq->size);
                    for (uint32_t k = 0; k < rq->size / 2; ++k)
                    {
                        const int n = loc.byteOffset + (int) k;
                        const double env = n < 400 ? 0.0 : std::exp (-(n - 400) / 9000.0) * 0.8 + 0.15;
                        const double v = std::sin (n * 0.071) * 0.7 + std::sin (n * 0.1423) * 0.3;
                        s5::putSample (&data[k * 2], (int) (v * env * 2000.0));
                    }
                    for (size_t at = 0; at < data.size(); at += 128)
                        feed (s5::dataMessage (0, s5::DT1, rq->address + (uint32_t) at, data.data() + at, std::min ((size_t) 128, data.size() - at)));
                }
            if (! proc.isBusy() && ms > 1100.0)
                break;
        }
        proc.applyIncomingForTest();
    }

    if (page == "keymap" || page == "tonekit")
    {
        // A drum-kit style map: single-key zones over a filler tone, Key Mode V-Sw.
        proc.setKeys (0, 0, s5::numKeys - 1, 0);
        const int drums[] = { 1, 2, 3, 2, 4, 5, 4, 6, 7, 7, 8, 9 };
        for (int i = 0; i < 12; ++i)
            proc.setKeys (0, 24 + i, 24 + i, drums[i]);
        proc.setKeys (0, 48, 60, 10);
        proc.setKeys (1, 0, s5::numKeys - 1, 11);
        proc.setValue (S5Processor::paramIndex ("p_keyMode"), 1);
        proc.setValue (S5Processor::paramIndex ("p_velThresh"), 96);
        for (double x = 2000; x < 2100; x += 2) { proc.setNowForTest (x); proc.runSenderTick (x); }
        proc.selectTone (2);
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* editor = dynamic_cast<S5Editor*> (ed.get());
    const juce::StringArray pages { "tone", "patch", "play", "library", "monitor", "wave", "panel", "keymap" };
    editor->showPage (page == "tonekit" ? 0 : juce::jmax (0, pages.indexOf (page)));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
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
