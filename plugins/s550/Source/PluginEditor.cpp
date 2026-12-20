#include "PluginEditor.h"

namespace
{
const juce::Colour phos (0xff6dff9a), phosDim (0xff2f8f52), phosBg (0xff0a1a10), phosLine (0xff1f4d30), phosBright (0xffb8ffd0);
const juce::Colour rackTop (0xff26262a), rackBottom (0xff141416);
constexpr int W = 1180, H = 800;

juce::Font mono (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, bold ? juce::Font::bold : juce::Font::plain));
}

juce::Colour toneColour (int t)
{
    // Distinct greens/teals per tone, cycling: enough to tell neighbouring tones apart.
    static const juce::uint32 c[] = { 0xff2f8f52, 0xff6dff9a, 0xff1f6f40, 0xff9fffc0, 0xff3fbf70, 0xff7fd8b0, 0xff4fa060, 0xffc8ffe0 };
    return juce::Colour (c[t % 8]).withMultipliedBrightness (t >= 32 ? 0.75f : 1.0f);
}

juce::String toneLabel (S5Processor& p, int n)
{
    return juce::String (s5::toneName (n)) + "  " + (p.isToneKnown (n) ? p.toneName (n) : juce::String ("--"));
}
juce::String patchLabel (S5Processor& p, int n)
{
    return juce::String (s5::patchName (n)) + "  " + (p.isPatchKnown (n) ? p.patchName (n) : juce::String ("--"));
}
} // namespace

//==============================================================================
// A parameter shown as "Label ....... value". Drag up/down or use the wheel; lists open a menu on click.

struct S5Editor::Field : public juce::Component
{
    Field (S5Processor& p, int i, juce::String l) : proc (p), idx (i), label (std::move (l)) {}

    void paint (juce::Graphics& g) override
    {
        const int v = proc.getValue (idx);
        g.setFont (mono (13.0f));
        g.setColour (isMouseOverOrDragging() ? phosBright : phos);
        g.drawText (label, getLocalBounds().withTrimmedRight (getWidth() / 3), juce::Justification::centredLeft, true);
        g.setColour (phosBright);
        g.setFont (mono (13.0f, true));
        g.drawText (S5Processor::valueText (idx, v), getLocalBounds(), juce::Justification::centredRight, true);
        const auto& d = *S5Processor::defs()[(size_t) idx].p;
        if (d.kind != s5::Kind::list && d.max - d.min >= 16)
        {
            const float f = (float) (v - d.min) / (float) (d.max - d.min);
            g.setColour (phosLine);
            g.fillRect (0, getHeight() - 3, getWidth(), 2);
            g.setColour (phosDim);
            g.fillRect (0, getHeight() - 3, juce::roundToInt ((float) getWidth() * f), 2);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto& d = *S5Processor::defs()[(size_t) idx].p;
        startValue = proc.getValue (idx);
        if (d.kind == s5::Kind::list && ! e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            for (int v = d.min; v <= d.max; ++v)
                m.addItem (v - d.min + 1, S5Processor::valueText (idx, v), true, v == startValue);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, min = d.min] (int r)
            {
                if (r > 0)
                    proc.setValue (idx, min + r - 1);
            });
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto& d = *S5Processor::defs()[(size_t) idx].p;
        if (d.kind == s5::Kind::list)
            return;
        const float perStep = d.max - d.min > 40 ? 2.0f : 6.0f;
        proc.setValue (idx, startValue + juce::roundToInt ((float) -e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? perStep * 4 : perStep)));
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        const int step = w.deltaY > 0 ? 1 : (w.deltaY < 0 ? -1 : 0);
        proc.setValue (idx, proc.getValue (idx) + step);
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

    S5Processor& proc;
    int idx;
    juce::String label;
    int startValue = 0;
};

//==============================================================================
// 8-point envelope of the TVA or TVF, drawn from the parameters (levels 0-127, rates 1-127: higher = faster).

struct S5Editor::EnvGraph : public juce::Component
{
    EnvGraph (S5Processor& p, juce::String pre) : proc (p), prefix (std::move (pre)) {}

    int val (const juce::String& id) const { return proc.getValue (S5Processor::paramIndex ("t_" + prefix + id)); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (phosLine);
        g.drawRect (r);
        const int sus = val ("Sus"), end = juce::jlimit (1, 7, val ("End"));
        std::vector<juce::Point<float>> pts;
        float x = 0.0f;
        pts.push_back ({ 0.0f, 0.0f });
        for (int i = 1; i <= end + 1 && i <= 8; ++i)
        {
            const int rate = juce::jmax (1, val ("R" + juce::String (i)));
            x += 128.0f - (float) rate + 4.0f;   // time grows as the rate falls
            pts.push_back ({ x, (float) val ("L" + juce::String (i)) });
            if (i - 1 == sus)
                x += 60.0f;                       // the sustain is held
        }
        const float sx = (r.getWidth() - 20.0f) / juce::jmax (1.0f, x), sy = (r.getHeight() - 18.0f) / 127.0f;
        juce::Path path;
        for (size_t i = 0; i < pts.size(); ++i)
        {
            const juce::Point<float> p (r.getX() + 10.0f + pts[i].x * sx, r.getBottom() - 6.0f - pts[i].y * sy);
            if (i == 0) path.startNewSubPath (p); else path.lineTo (p);
            if (i > 0)
            {
                const bool isSus = (int) i - 1 == sus;
                g.setColour (phos);
                if (isSus) g.drawEllipse (p.x - 4, p.y - 4, 8, 8, 1.5f); else g.fillEllipse (p.x - 3, p.y - 3, 6, 6);
                g.setFont (mono (10.0f));
                g.drawText (juce::String ((int) i) + (isSus ? " SUS" : "") + ((int) i - 1 == end ? " END" : ""),
                            (int) p.x - 20, (int) p.y - 16, 60, 12, juce::Justification::centredLeft);
            }
        }
        g.setColour (phos);
        g.strokePath (path, juce::PathStrokeType (2.0f));
    }

    S5Processor& proc;
    juce::String prefix;
};

//==============================================================================
// Tone to key map of the patch: two rows (1st and 2nd tone) over 109 keys, C0-C8 (notes 12-120).
// Click or drag on a row paints the brush tone; the S-550 gets one DT1 per change.

struct S5Editor::KeyMap : public juce::Component
{
    KeyMap (S5Editor& e) : ed (e) {}

    juce::Rectangle<float> keyRect (int row, int k) const
    {
        const float kw = (float) getWidth() / (float) s5::numKeys;
        const float rowH = (float) (getHeight() - 84) / 2.0f;
        return { k * kw, 16.0f + row * (rowH + 18.0f), kw, rowH };
    }

    void paint (juce::Graphics& g) override
    {
        const auto patch = ed.proc.getPatch (ed.proc.getCurrentPatch());
        g.setFont (mono (11.0f));
        g.setColour (phosDim);
        g.drawText ("1st tone", 0, 0, 200, 14, juce::Justification::centredLeft);
        for (int row = 0; row < 2; ++row)
            for (int k = 0; k < s5::numKeys; ++k)
            {
                const int t = patch[(size_t) ((row == 0 ? s5::patchKey1 : s5::patchKey2) + k)];
                g.setColour (toneColour (t));
                g.fillRect (keyRect (row, k).reduced (0.5f, 0.0f));
            }
        // Names on runs of the same tone.
        for (int row = 0; row < 2; ++row)
        {
            int start = 0;
            for (int k = 1; k <= s5::numKeys; ++k)
            {
                const int base = row == 0 ? s5::patchKey1 : s5::patchKey2;
                if (k == s5::numKeys || patch[(size_t) (base + k)] != patch[(size_t) (base + start)])
                {
                    const int t = patch[(size_t) (base + start)];
                    auto r = keyRect (row, start).withRight (keyRect (row, k - 1).getRight());
                    if (r.getWidth() > 40)
                    {
                        g.setColour (phosBg);
                        g.drawText (juce::String (s5::toneName (t)) + " " + ed.proc.toneName (t), r.toNearestInt().reduced (3, 0),
                                    juce::Justification::centredLeft, true);
                    }
                    start = k;
                }
            }
        }
        g.setColour (phosDim);
        g.drawText ("2nd tone", 0, (int) keyRect (1, 0).getY() - 14, 200, 14, juce::Justification::centredLeft);

        // Keyboard strip with octave labels.
        const float ky = keyRect (1, 0).getBottom() + 8.0f, kh = 26.0f;
        for (int k = 0; k < s5::numKeys; ++k)
        {
            const int note = s5::firstKey + k, pc = note % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            auto r = keyRect (0, k).withY (ky).withHeight (black ? kh * 0.6f : kh);
            g.setColour (black ? phosDim : phos.withAlpha (0.8f));
            g.fillRect (r.reduced (0.5f, 0.0f));
            if (pc == 0)
            {
                g.setColour (phos);
                g.drawText ("C" + juce::String (note / 12 - 1), r.withY (ky + kh + 2).withWidth (30).toNearestInt(), juce::Justification::centredLeft);
            }
        }
        if (hoverKey >= 0)
        {
            g.setColour (phosBright);
            const int note = s5::firstKey + hoverKey;
            static const char* nn[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            g.drawText (juce::String (nn[note % 12]) + juce::String (note / 12 - 1) + "  1st " + s5::toneName (patch[(size_t) (s5::patchKey1 + hoverKey)])
                            + "  2nd " + s5::toneName (patch[(size_t) (s5::patchKey2 + hoverKey)]),
                        getWidth() - 360, 0, 360, 14, juce::Justification::centredRight);
        }
    }

    int keyAt (juce::Point<int> p) const { return juce::jlimit (0, s5::numKeys - 1, (int) ((float) p.x * s5::numKeys / (float) getWidth())); }
    int rowAt (juce::Point<int> p) const { return (float) p.y < keyRect (1, 0).getY() ? 0 : 1; }

    void mouseMove (const juce::MouseEvent& e) override { hoverKey = keyAt (e.getPosition()); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hoverKey = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if ((float) e.y > keyRect (1, 0).getBottom())
            return;
        dragRow = rowAt (e.getPosition());
        lastKey = keyAt (e.getPosition());
        ed.proc.setKey (dragRow, lastKey, ed.brushTone);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragRow < 0)
            return;
        const int k = keyAt (e.getPosition());
        if (k != lastKey)
            ed.proc.setKeys (dragRow, juce::jmin (k, lastKey + (k > lastKey ? 1 : -1)), k, ed.brushTone);
        lastKey = k;
        hoverKey = k;
    }
    void mouseUp (const juce::MouseEvent&) override { dragRow = -1; }

    S5Editor& ed;
    int hoverKey = -1, dragRow = -1, lastKey = -1;
};

//==============================================================================
// Library: the 32 patches and 64 tones in memory, click to edit.

struct S5Editor::Library : public juce::Component
{
    Library (S5Editor& e) : ed (e) {}

    juce::Rectangle<int> cell (bool tone, int n) const
    {
        const int top = 22;
        if (! tone)
            return { (n / 8) * (getWidth() / 4), top + (n % 8) * 22, getWidth() / 4 - 6, 20 };
        const int t0 = top + 8 * 22 + 40;
        return { (n / 8) * (getWidth() / 8), t0 + (n % 8) * 22, getWidth() / 8 - 4, 20 };
    }

    void paint (juce::Graphics& g) override
    {
        g.setFont (mono (12.0f, true));
        g.setColour (phosDim);
        g.drawText ("PATCHES (block I: I-11..I-28, block II: II-11..II-28)", 0, 0, getWidth(), 18, juce::Justification::centredLeft);
        g.drawText ("TONES (block I: wave A/B, block II: wave C/D)", 0, cell (true, 0).getY() - 22, getWidth(), 18, juce::Justification::centredLeft);
        g.setFont (mono (12.0f));
        for (int n = 0; n < s5::numPatches; ++n)
        {
            auto r = cell (false, n);
            const bool sel = n == ed.proc.getCurrentPatch();
            g.setColour (sel ? phos : phosLine);
            if (sel) g.fillRect (r); else g.drawRect (r);
            g.setColour (sel ? phosBg : phos);
            g.drawText (patchLabel (ed.proc, n), r.reduced (4, 0), juce::Justification::centredLeft, true);
        }
        for (int n = 0; n < s5::numTones; ++n)
        {
            auto r = cell (true, n);
            const bool sel = n == ed.proc.getCurrentTone();
            g.setColour (sel ? phos : phosLine);
            if (sel) g.fillRect (r); else g.drawRect (r);
            g.setColour (sel ? phosBg : phos);
            g.drawText (toneLabel (ed.proc, n), r.reduced (3, 0), juce::Justification::centredLeft, true);
        }
        g.setColour (phosDim);
        g.drawText ("Click a patch or a tone to edit it. \"--\" = not read yet: GET ALL reads the whole memory.",
                    0, getHeight() - 18, getWidth(), 16, juce::Justification::centredLeft);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int n = 0; n < s5::numPatches; ++n)
            if (cell (false, n).contains (e.getPosition()))
            {
                ed.proc.selectPatch (n);
                ed.showPage (patchPage);
                return;
            }
        for (int n = 0; n < s5::numTones; ++n)
            if (cell (true, n).contains (e.getPosition()))
            {
                ed.proc.selectTone (n);
                ed.showPage (tonePage);
                return;
            }
    }

    S5Editor& ed;
};

//==============================================================================
// Multi / MIDI: what the unit has in its function and MIDI areas (read only).

struct S5Editor::MultiView : public juce::Component
{
    MultiView (S5Editor& e) : ed (e) {}

    void paint (juce::Graphics& g) override
    {
        auto& p = ed.proc;
        g.setFont (mono (13.0f));
        if (! p.isFunctionKnown() || ! p.isMidiKnown())
        {
            g.setColour (phos);
            g.drawText ("Not read yet: GET ALL reads function and MIDI settings.", getLocalBounds(), juce::Justification::centred);
            return;
        }
        const auto fn = p.getFunction(), mi = p.getMidi();
        const int colW = 100, x0 = 170;
        int y = 0;
        auto row = [&] (const juce::String& label, std::function<juce::String (int)> val)
        {
            g.setColour (phos);
            g.drawText (label, 0, y, x0, 20, juce::Justification::centredLeft);
            g.setColour (phosBright);
            for (int i = 0; i < 8; ++i)
                g.drawText (val (i), x0 + i * colW, y, colW, 20, juce::Justification::centred);
            y += 22;
        };
        row ("Part", [] (int i) { return juce::String::charToString ((juce::juce_wchar) ('A' + i)); });
        g.setColour (phosLine);
        g.drawHorizontalLine (y - 2, 0.0f, (float) getWidth());
        auto onOff = [] (int v) { return juce::String (v ? "On" : "Off"); };
        row ("RX channel", [&] (int i) { const int c = mi[(size_t) (s5::miRxCh + i)]; return c >= 16 ? juce::String ("Off") : juce::String (c + 1); });
        row ("Patch", [&] (int i) { const int n = fn[(size_t) (s5::fnMultiPatch + i)]; return n < 32 ? juce::String (s5::patchName (n)) : juce::String (n); });
        row ("Level", [&] (int i) { return juce::String (fn[(size_t) (s5::fnMultiLevel + i)]); });
        row ("Prog change", [&] (int i) { return onOff (mi[(size_t) (s5::miRxPc + i)]); });
        row ("Bender", [&] (int i) { return onOff (mi[(size_t) (s5::miRxBend + i)]); });
        row ("Bend range", [&] (int i) { return onOff (mi[(size_t) (s5::miRxBendRange + i)]); });
        row ("Modulation", [&] (int i) { return onOff (mi[(size_t) (s5::miRxMod + i)]); });
        row ("Hold", [&] (int i) { return onOff (mi[(size_t) (s5::miRxHold + i)]); });
        row ("Aftertouch", [&] (int i) { return onOff (mi[(size_t) (s5::miRxAt + i)]); });
        row ("Volume", [&] (int i) { return onOff (mi[(size_t) (s5::miRxVol + i)]); });
        y += 14;
        static const char* ext[] = { "Off", "Mouse", "RC-100" };
        const int vm = fn[(size_t) s5::fnVoiceMode];
        const juce::String lines[] = {
            "Master tune      " + juce::String ((int) (int8_t) fn[(size_t) s5::fnMasterTune]),
            "Voice mode       " + (vm == 0 ? juce::String ("Auto (last note priority)") : vm == 1 ? juce::String ("Auto (first note priority)") : "Fix mode " + juce::String (vm - 1)),
            "Ext controller   " + juce::String (fn[(size_t) s5::fnExtCtrl] < 3 ? ext[fn[(size_t) s5::fnExtCtrl]] : "?"),
            "System exclusive " + juce::String (mi[(size_t) s5::miSysex] ? "On" : "Off") + "    Device ID " + juce::String (mi[(size_t) s5::miDeviceId] + 1),
            "Disk label       " + juce::String (s5::readText (fn.data(), s5::fnLabel1, 12)).trim(),
        };
        for (auto& l : lines)
        {
            g.setColour (phos);
            g.drawText (l, 0, y, getWidth(), 20, juce::Justification::centredLeft);
            y += 22;
        }
        g.setColour (phosDim);
        g.drawText ("Read only: these settings are changed on the S-550 (MIDI and FUNC modes), so the editor can never lock itself out.",
                    0, getHeight() - 18, getWidth(), 16, juce::Justification::centredLeft);
    }

    S5Editor& ed;
};

//==============================================================================

struct S5Editor::MonitorView : public juce::Component
{
    MonitorView (S5Editor& e) : ed (e) {}
    void paint (juce::Graphics& g) override
    {
        const auto lines = ed.proc.getMonitor();
        g.setFont (mono (12.0f));
        g.setColour (phos);
        const int rows = getHeight() / 15;
        const int first = juce::jmax (0, lines.size() - rows);
        for (int i = first; i < lines.size(); ++i)
            g.drawText (lines[i], 0, (i - first) * 15, getWidth(), 15, juce::Justification::centredLeft, true);
    }
    S5Editor& ed;
};

//==============================================================================

S5Editor::S5Editor (S5Processor& p) : AudioProcessorEditor (p), proc (p)
{
    lnf.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2c2c30));
    lnf.setColour (juce::TextButton::textColourOffId, juce::Colours::white.withAlpha (0.9f));
    lnf.setColour (juce::PopupMenu::backgroundColourId, phosBg);
    lnf.setColour (juce::PopupMenu::textColourId, phos);
    lnf.setColour (juce::PopupMenu::highlightedBackgroundColourId, phosDim);
    lnf.setColour (juce::PopupMenu::highlightedTextColourId, phosBg);
    lnf.setColour (juce::TextEditor::backgroundColourId, phosBg);
    lnf.setColour (juce::TextEditor::textColourId, phosBright);
    lnf.setColour (juce::TextEditor::outlineColourId, phosLine);
    lnf.setColour (juce::TextEditor::focusedOutlineColourId, phos);
    setLookAndFeel (&lnf);

    for (auto* b : { &getBtn, &getAllBtn, &sendToneBtn, &sendPatchBtn, &loadBtn, &saveBtn, &setupBtn })
        addAndMakeVisible (b);
    getBtn.onClick = [this] { proc.requestCurrent(); };
    getAllBtn.onClick = [this] { proc.requestAll(); };
    sendToneBtn.onClick = [this] { proc.sendTone(); };
    sendPatchBtn.onClick = [this] { proc.sendPatch(); };
    loadBtn.onClick = [this] { loadFile(); };
    saveBtn.onClick = [this]
    {
        juce::PopupMenu m;
        m.addItem (1, "Scene: everything read from the unit (.syx)");
        m.addItem (2, "This tone only");
        m.addItem (3, "This patch only");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&saveBtn), [this] (int r) { if (r > 0) saveFile (r - 1); });
    };
    setupBtn.onClick = [this] { showSetup(); };

    for (auto* b : { &toneSel, &patchSel, &brushSel })
    {
        b->setColour (juce::TextButton::buttonColourId, phosBg);
        b->setColour (juce::TextButton::textColourOffId, phosBright);
        addChildComponent (b);
    }
    toneSel.onClick = [this] { chooseTone(); };
    patchSel.onClick = [this] { choosePatch(); };
    brushSel.onClick = [this] { chooseBrush(); };
    for (auto* t : { &toneNameEd, &patchNameEd })
    {
        t->setFont (mono (14.0f, true));
        addChildComponent (t);
    }
    toneNameEd.setInputRestrictions (s5::toneNameLen);
    patchNameEd.setInputRestrictions (s5::patchNameLen);
    toneNameEd.onReturnKey = [this] { proc.setToneName (toneNameEd.getText()); };
    toneNameEd.onFocusLost = [this] { if (toneNameEd.getText() != proc.toneName (proc.getCurrentTone())) proc.setToneName (toneNameEd.getText()); };
    patchNameEd.onReturnKey = [this] { proc.setPatchName (patchNameEd.getText()); };
    patchNameEd.onFocusLost = [this] { if (patchNameEd.getText() != proc.patchName (proc.getCurrentPatch())) proc.setPatchName (patchNameEd.getText()); };
    pointsLabel.setFont (mono (13.0f));
    pointsLabel.setColour (juce::Label::textColourId, phos);
    pointsLabel.setJustificationType (juce::Justification::topLeft);
    addChildComponent (pointsLabel);
    patchTonesLabel.setFont (mono (12.0f));
    patchTonesLabel.setColour (juce::Label::textColourId, phosDim);
    patchTonesLabel.setText ("TONES OF THE PATCH (middle C first)", juce::dontSendNotification);
    addChildComponent (patchTonesLabel);
    for (int i = 0; i < 4; ++i)
    {
        auto& b = patchToneBtn[i];
        b.setColour (juce::TextButton::buttonColourId, phosBg);
        b.setColour (juce::TextButton::buttonOnColourId, phos.withAlpha (0.35f));
        b.setColour (juce::TextButton::textColourOffId, phos);
        b.setColour (juce::TextButton::textColourOnId, phosBright);
        b.onClick = [this, i] { if (i < (int) shownPatchTones.size()) proc.selectTone (shownPatchTones[(size_t) i]); };
        addChildComponent (b);
    }

    // Tone page
    for (auto& [id, l] : std::vector<std::pair<const char*, const char*>> {
             { "origSub", "Type" }, { "sourceTone", "Source tone" }, { "sampFreq", "Frequency" }, { "waveBank", "Wave bank" },
             { "segTop", "Segment top" }, { "segLen", "Segment length" }, { "origKey", "Orig key" }, { "outAssign", "Output" },
             { "level", "Level" } })
        addField (juce::String ("t_") + id, l, tonePage);
    for (auto& [id, l] : std::vector<std::pair<const char*, const char*>> {
             { "loopMode", "Loop mode" }, { "loopTune", "Loop tune" }, { "pitchFollow", "Pitch follow" } })
        addField (juce::String ("t_") + id, l, tonePage);
    for (auto& [id, l] : std::vector<std::pair<const char*, const char*>> {
             { "transpose", "Transpose" }, { "fineTune", "Fine tune" }, { "benderSw", "Bender" }, { "atSwitch", "After touch" },
             { "lfoRate", "LFO rate" }, { "lfoDelay", "LFO delay" }, { "lfoSync", "LFO sync" }, { "lfoMode", "LFO mode" },
             { "lfoPolarity", "LFO polarity" }, { "lfoOffset", "LFO offset" }, { "oscLfoDepth", "Pitch LFO depth" },
             { "tvfLfoDepth", "TVF LFO depth" }, { "tvaLfoDepth", "TVA LFO depth" } })
        addField (juce::String ("t_") + id, l, tonePage);
    for (auto& [id, l] : std::vector<std::pair<const char*, const char*>> {
             { "tvfSwitch", "Switch" }, { "tvfCutoff", "Cutoff" }, { "tvfReso", "Resonance" }, { "tvfKeyFollow", "Key follow" },
             { "tvfEgDepth", "EG depth" }, { "tvfEgPol", "EG polarity" }, { "tvfLevelCurve", "Level curve" },
             { "tvfKeyRate", "Key rate" }, { "tvfVelRate", "Vel rate" }, { "tvfSus", "Sustain pt" }, { "tvfEnd", "End pt" } })
        addField (juce::String ("t_") + id, l, tonePage);
    for (int i = 1; i <= 8; ++i)
        addField ("t_tvfL" + juce::String (i), "L" + juce::String (i), tonePage);
    for (int i = 1; i <= 8; ++i)
        addField ("t_tvfR" + juce::String (i), "R" + juce::String (i), tonePage);
    for (auto& [id, l] : std::vector<std::pair<const char*, const char*>> {
             { "tvaLevelCurve", "Level curve" }, { "tvaKeyRate", "Key rate" }, { "envVelRate", "Vel rate" },
             { "tvaSus", "Sustain pt" }, { "tvaEnd", "End pt" } })
        addField (juce::String ("t_") + id, l, tonePage);
    for (int i = 1; i <= 8; ++i)
        addField ("t_tvaL" + juce::String (i), "L" + juce::String (i), tonePage);
    for (int i = 1; i <= 8; ++i)
        addField ("t_tvaR" + juce::String (i), "R" + juce::String (i), tonePage);
    tvfGraph = std::make_unique<EnvGraph> (proc, "tvf");
    tvaGraph = std::make_unique<EnvGraph> (proc, "tva");
    addChildComponent (*tvfGraph);
    addChildComponent (*tvaGraph);

    // Patch page
    for (auto& [id, l] : std::vector<std::pair<const char*, const char*>> {
             { "keyMode", "Key mode" }, { "velThresh", "V-Sw threshold" }, { "velMix", "V-Mix ratio" }, { "bendRange", "Bend range" },
             { "atSense", "A.T. sense" }, { "atAssign", "A.T. assign" }, { "octShift", "Octave shift" }, { "detune", "Detune" },
             { "keyAssign", "Key assign" }, { "outAssign", "Output" }, { "outLevel", "Level" } })
        addField (juce::String ("p_") + id, l, patchPage);
    keyMap = std::make_unique<KeyMap> (*this);
    addChildComponent (*keyMap);

    library = std::make_unique<Library> (*this);
    multiView = std::make_unique<MultiView> (*this);
    monitorView = std::make_unique<MonitorView> (*this);
    addChildComponent (*library);
    addChildComponent (*multiView);
    addChildComponent (*monitorView);

    setSize (W, H);
    proc.addChangeListener (this);
    showPage (tonePage);
    refresh();
    startTimerHz (15);
}

S5Editor::~S5Editor()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

S5Editor::Field* S5Editor::addField (const juce::String& id, const juce::String& label, int pg)
{
    const int idx = S5Processor::paramIndex (id);
    jassert (idx >= 0);
    auto* f = fields.add (new Field (proc, idx, label));
    addChildComponent (f);
    pageFields[pg].push_back (f);
    return f;
}

void S5Editor::layoutGrid (const std::vector<Field*>& fs, juce::Rectangle<int> area, int cols, int rowH)
{
    const int colW = area.getWidth() / cols;
    for (size_t i = 0; i < fs.size(); ++i)
        fs[i]->setBounds (area.getX() + (int) (i % (size_t) cols) * colW + 2, area.getY() + (int) (i / (size_t) cols) * rowH,
                          colW - 14, rowH - 2);
}

void S5Editor::showPage (int pg)
{
    page = pg;
    for (int i = 0; i < numPages; ++i)
        for (auto* f : pageFields[i])
            f->setVisible (i == pg);
    toneSel.setVisible (pg == tonePage);
    toneNameEd.setVisible (pg == tonePage);
    pointsLabel.setVisible (pg == tonePage);
    patchTonesLabel.setVisible (pg == tonePage);
    for (int i = 0; i < 4; ++i)
        patchToneBtn[i].setVisible (pg == tonePage && i < (int) shownPatchTones.size());
    tvfGraph->setVisible (pg == tonePage);
    tvaGraph->setVisible (pg == tonePage);
    patchSel.setVisible (pg == patchPage);
    patchNameEd.setVisible (pg == patchPage);
    brushSel.setVisible (pg == patchPage);
    keyMap->setVisible (pg == patchPage);
    library->setVisible (pg == libraryPage);
    multiView->setVisible (pg == multiPage);
    monitorView->setVisible (pg == monitorPage);
    resized();
    repaint();
}

void S5Editor::resized()
{
    int x = 14;
    for (auto* b : { &getBtn, &getAllBtn, &sendToneBtn, &sendPatchBtn, &loadBtn, &saveBtn, &setupBtn })
    {
        const int w = b == &setupBtn ? 70 : 100;
        b->setBounds (x, 86, w, 28);
        x += w + 8;
    }
    monitorArea = { 14, 124, W - 28, H - 124 - 34 };
    tabArea = monitorArea.reduced (16, 12).removeFromTop (22);
    auto inner = monitorArea.reduced (16, 12).withTrimmedTop (32);

    for (auto& b : boxes)
        for (auto& r : b)
            r = {};
    if (page == tonePage)
    {
        auto top = inner.removeFromTop (272);
        boxes[tonePage][0] = top.removeFromLeft (300);
        top.removeFromLeft (10);
        boxes[tonePage][1] = top.removeFromLeft (360);
        top.removeFromLeft (10);
        boxes[tonePage][2] = top;
        inner.removeFromTop (10);
        boxes[tonePage][3] = inner;
        boxTitles[tonePage][0] = "TONE";
        boxTitles[tonePage][1] = "WAVE / LOOP";
        boxTitles[tonePage][2] = "PITCH / LFO";
        boxTitles[tonePage][3] = "TVF  (left)        TVA  (right)";

        auto b0 = boxes[tonePage][0].reduced (10).withTrimmedTop (18);
        toneSel.setBounds (b0.removeFromTop (24));
        b0.removeFromTop (4);
        toneNameEd.setBounds (b0.removeFromTop (24));
        b0.removeFromTop (6);
        const auto& f = pageFields[tonePage];
        layoutGrid ({ f.begin(), f.begin() + 9 }, b0, 1, 19);

        auto b1 = boxes[tonePage][1].reduced (10).withTrimmedTop (18);
        pointsLabel.setBounds (b1.removeFromTop (84));
        patchTonesLabel.setBounds (b1.removeFromTop (16));
        {
            auto row = b1.removeFromTop (24);
            const int w = (row.getWidth() - 3 * 4) / 4;
            for (int i = 0; i < 4; ++i)
            {
                patchToneBtn[i].setBounds (row.removeFromLeft (w));
                row.removeFromLeft (4);
            }
        }
        b1.removeFromTop (6);
        layoutGrid ({ f.begin() + 9, f.begin() + 12 }, b1, 1, 20);

        auto b2 = boxes[tonePage][2].reduced (10).withTrimmedTop (18);
        layoutGrid ({ f.begin() + 12, f.begin() + 25 }, b2, 2, 30);

        auto b3 = boxes[tonePage][3].reduced (10).withTrimmedTop (18);
        auto tvf = b3.removeFromLeft (b3.getWidth() / 2 - 8);
        b3.removeFromLeft (16);
        auto tva = b3;
        layoutGrid ({ f.begin() + 25, f.begin() + 36 }, tvf.removeFromTop (19 * 4), 3, 19);
        tvfGraph->setBounds (tvf.removeFromTop (tvf.getHeight() - 19 * 2 - 4));
        tvf.removeFromTop (4);
        layoutGrid ({ f.begin() + 36, f.begin() + 52 }, tvf, 8, 19);
        layoutGrid ({ f.begin() + 52, f.begin() + 57 }, tva.removeFromTop (19 * 4), 3, 19);
        tvaGraph->setBounds (tva.removeFromTop (tva.getHeight() - 19 * 2 - 4));
        tva.removeFromTop (4);
        layoutGrid ({ f.begin() + 57, f.begin() + 73 }, tva, 8, 19);
    }
    else if (page == patchPage)
    {
        auto top = inner.removeFromTop (190);
        boxes[patchPage][0] = top.removeFromLeft (330);
        top.removeFromLeft (10);
        boxes[patchPage][1] = top;
        inner.removeFromTop (10);
        boxes[patchPage][2] = inner;
        boxTitles[patchPage][0] = "PATCH";
        boxTitles[patchPage][1] = "PARAMETERS";
        boxTitles[patchPage][2] = "TONE TO KEY  (click or drag on a row to paint the brush tone)";
        auto b0 = boxes[patchPage][0].reduced (10).withTrimmedTop (18);
        patchSel.setBounds (b0.removeFromTop (24));
        b0.removeFromTop (4);
        patchNameEd.setBounds (b0.removeFromTop (24));
        b0.removeFromTop (10);
        brushSel.setBounds (b0.removeFromTop (24));
        layoutGrid (pageFields[patchPage], boxes[patchPage][1].reduced (10).withTrimmedTop (18), 3, 30);
        keyMap->setBounds (boxes[patchPage][2].reduced (10).withTrimmedTop (18));
    }
    library->setBounds (inner);
    multiView->setBounds (inner);
    monitorView->setBounds (inner);
}

void S5Editor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1b1b1d));

    // Rack strip
    auto rack = juce::Rectangle<int> (14, 10, W - 28, 66);
    g.setGradientFill (juce::ColourGradient (rackTop, 0, (float) rack.getY(), rackBottom, 0, (float) rack.getBottom(), false));
    g.fillRoundedRectangle (rack.toFloat(), 4.0f);
    g.setColour (juce::Colour (0xff333333));
    g.drawRoundedRectangle (rack.toFloat(), 4.0f, 1.0f);
    for (int ex : { rack.getX() + 14, rack.getRight() - 28 })
    {
        g.setColour (juce::Colour (0xff0b0b0b));
        g.fillEllipse ((float) ex, (float) rack.getCentreY() - 7.0f, 14.0f, 14.0f);
    }
    g.setColour (juce::Colours::white.withAlpha (0.92f));
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText ("SAMPLER EDITOR", rack.getX() + 40, rack.getY() + 10, 200, 16, juce::Justification::centredLeft);
    g.setFont (juce::Font (juce::FontOptions (30.0f, juce::Font::bold)));
    g.drawText ("S-550", rack.getX() + 40, rack.getY() + 24, 200, 34, juce::Justification::centredLeft);

    // VFD with the current status
    auto vfd = juce::Rectangle<int> (rack.getX() + 200, rack.getY() + 9, 640, 48);
    g.setColour (juce::Colour (0xff06140e));
    g.fillRect (vfd);
    g.setColour (juce::Colours::black);
    g.drawRect (vfd, 2);
    g.setColour (juce::Colour (0xff5cf0c0));
    g.setFont (mono (14.0f));
    const auto pageName = juce::StringArray { "Tone PRM", "Patch PRM", "Multi / MIDI", "Library", "MIDI monitor" }[page];
    g.drawText ("EDIT  " + pageName + "   T " + toneLabel (proc, proc.getCurrentTone()) + "   P " + patchLabel (proc, proc.getCurrentPatch()),
                vfd.reduced (10, 4).removeFromTop (20), juce::Justification::centredLeft, true);
    g.setFont (mono (12.0f));
    g.drawText (statusText, vfd.reduced (10, 4).removeFromBottom (18), juce::Justification::centredLeft, true);

    // Ports and LEDs
    auto io = juce::Rectangle<int> (vfd.getRight() + 16, rack.getY() + 8, rack.getRight() - vfd.getRight() - 110, 50);
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    g.setColour (juce::Colours::white.withAlpha (0.7f));
    g.drawText ("OUT " + (proc.isOutputOpen() ? proc.getOutputPortName() : juce::String ("(none)")), io.removeFromTop (16), juce::Justification::centredLeft, true);
    g.drawText ("IN  " + (proc.isInputOpen() ? proc.getInputPortName() : juce::String ("(none)")), io.removeFromTop (16), juce::Justification::centredLeft, true);
    g.drawText ("Device ID " + juce::String (proc.getDeviceId() + 1), io.removeFromTop (16), juce::Justification::centredLeft, true);
    for (int i = 0; i < 2; ++i)
    {
        const bool on = i == 0 ? inLed : outLed;
        g.setColour (on ? juce::Colour (0xff33ff00) : juce::Colour (0xff103010));
        g.fillEllipse ((float) rack.getRight() - 84.0f, (float) rack.getY() + 16.0f + (float) i * 22.0f, 8.0f, 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.drawText (i == 0 ? "IN" : "OUT", rack.getRight() - 72, rack.getY() + 12 + i * 22, 30, 16, juce::Justification::centredLeft);
    }

    // Monitor
    g.setColour (juce::Colour (0xff2a2a2c));
    g.fillRoundedRectangle (monitorArea.toFloat().expanded (6.0f), 12.0f);
    g.setColour (phosBg);
    g.fillRect (monitorArea);
    const juce::StringArray tabs { "TONE", "PATCH", "MULTI / MIDI", "LIBRARY", "MIDI MONITOR" };
    int tx = tabArea.getX();
    g.setFont (mono (13.0f, true));
    for (int i = 0; i < tabs.size(); ++i)
    {
        const int w = 30 + tabs[i].length() * 9;
        juce::Rectangle<int> r (tx, tabArea.getY(), w, tabArea.getHeight());
        if (i == page)
        {
            g.setColour (phos);
            g.fillRect (r);
            g.setColour (phosBg);
        }
        else
        {
            g.setColour (phosDim);
            g.drawRect (r);
        }
        g.drawText (tabs[i], r, juce::Justification::centred);
        tx += w + 6;
    }
    for (int i = 0; i < 4; ++i)
    {
        const auto& b = boxes[page][i];
        if (b.isEmpty())
            continue;
        g.setColour (phosLine);
        g.drawRect (b);
        g.setColour (phosDim);
        g.fillRect (b.getX() + 8, b.getY() + 6, 12 + boxTitles[page][i].length() * 8, 16);
        g.setColour (phosBg);
        g.setFont (mono (12.0f, true));
        g.drawText (boxTitles[page][i], b.getX() + 14, b.getY() + 6, 400, 16, juce::Justification::centredLeft);
    }
    if (page == tonePage)
    {
        auto b = boxes[tonePage][3];
        g.setColour (phosLine);
        g.drawVerticalLine (b.getCentreX(), (float) b.getY() + 24.0f, (float) b.getBottom() - 6.0f);
    }

    // Footer
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    g.drawText ("Every change is a DT1 into the S-550 RAM: the floppy does not change. Save on disk from the unit (DISK mode) or keep a .syx here.",
                14, H - 26, W - 28, 16, juce::Justification::centredLeft);
}

void S5Editor::mouseDown (const juce::MouseEvent& e)
{
    if (! tabArea.contains (e.getPosition()))
        return;
    const juce::StringArray tabs { "TONE", "PATCH", "MULTI / MIDI", "LIBRARY", "MIDI MONITOR" };
    int tx = tabArea.getX();
    for (int i = 0; i < tabs.size(); ++i)
    {
        const int w = 30 + tabs[i].length() * 9;
        if (e.x >= tx && e.x < tx + w)
        {
            showPage (i);
            return;
        }
        tx += w + 6;
    }
}

void S5Editor::refresh()
{
    const int t = proc.getCurrentTone(), p = proc.getCurrentPatch();
    toneSel.setButtonText (toneLabel (proc, t) + "   v");
    patchSel.setButtonText (patchLabel (proc, p) + "   v");
    brushSel.setButtonText ("Brush: " + toneLabel (proc, brushTone) + "   v");
    if (! toneNameEd.hasKeyboardFocus (true))
        toneNameEd.setText (proc.toneName (t), false);
    if (! patchNameEd.hasKeyboardFocus (true))
        patchNameEd.setText (proc.patchName (p), false);

    const auto tone = proc.getTone (t);
    auto point = [&] (int off) { return (tone[(size_t) off] << 16) | (tone[(size_t) off + 1] << 8) | tone[(size_t) off + 2]; };
    const bool fast = tone[0x0b] == 0;
    const double rate = fast ? 30000.0 : 15000.0;
    auto secs = [&] (int smp) { return juce::String ((double) smp / rate, 3) + " s"; };
    juce::String txt;
    txt << "Start  " << point (0x10) << "  (" << secs (point (0x10)) << ")\n"
        << "End    " << point (0x13) << "  (" << secs (point (0x13)) << ")\n"
        << "Loop   " << point (0x16) << "  (" << secs (point (0x16)) << ")\n"
        << "Length " << point (0x66) << "\n"
        << "Samples counted inside the wave bank.";
    pointsLabel.setText (txt, juce::dontSendNotification);
    shownPatchTones = proc.patchTones (p);
    patchTonesLabel.setText ("TONES OF PATCH " + juce::String (s5::patchName (p)) + " (middle C first)", juce::dontSendNotification);
    for (int i = 0; i < 4; ++i)
    {
        auto& b = patchToneBtn[i];
        const bool has = i < (int) shownPatchTones.size();
        b.setVisible (page == tonePage && has);
        if (has)
        {
            const int tt = shownPatchTones[(size_t) i];
            b.setButtonText (juce::String (s5::toneName (tt)) + " " + proc.toneName (tt));
            b.setToggleState (tt == t, juce::dontSendNotification);
        }
    }
    repaint();
    for (auto* f : fields)
        if (f->isVisible())
            f->repaint();
    tvfGraph->repaint();
    tvaGraph->repaint();
    keyMap->repaint();
    library->repaint();
    multiView->repaint();
}

void S5Editor::changeListenerCallback (juce::ChangeBroadcaster*) { refresh(); }

void S5Editor::timerCallback()
{
    for (auto s = proc.takeStatus(); s.isNotEmpty(); s = proc.takeStatus())
        statusText = s;
    const bool i = proc.midiInActivity.exchange (false), o = proc.midiOutActivity.exchange (false);
    if (i != inLed || o != outLed || page == monitorPage)
    {
        inLed = i;
        outLed = o;
        if (page == monitorPage)
            monitorView->repaint();
    }
    if (proc.getRevision() != lastRevision)
    {
        lastRevision = proc.getRevision();
        refresh();
    }
    else
        repaint (0, 0, W, 80);
}

void S5Editor::chooseTone()
{
    juce::PopupMenu m, b1, b2;
    for (int n = 0; n < s5::numTones; ++n)
        (n < 32 ? b1 : b2).addItem (n + 1, toneLabel (proc, n), true, n == proc.getCurrentTone());
    m.addSubMenu ("Block I", b1);
    m.addSubMenu ("Block II", b2);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&toneSel), [this] (int r) { if (r > 0) proc.selectTone (r - 1); });
}

void S5Editor::choosePatch()
{
    juce::PopupMenu m;
    for (int n = 0; n < s5::numPatches; ++n)
        m.addItem (n + 1, patchLabel (proc, n), true, n == proc.getCurrentPatch());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&patchSel), [this] (int r) { if (r > 0) proc.selectPatch (r - 1); });
}

void S5Editor::chooseBrush()
{
    juce::PopupMenu m, b1, b2;
    for (int n = 0; n < s5::numTones; ++n)
        (n < 32 ? b1 : b2).addItem (n + 1, toneLabel (proc, n), true, n == brushTone);
    m.addSubMenu ("Block I", b1);
    m.addSubMenu ("Block II", b2);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&brushSel), [this] (int r)
    {
        if (r > 0)
        {
            brushTone = r - 1;
            refresh();
        }
    });
}

void S5Editor::showSetup()
{
    juce::PopupMenu m, outs, ins, ids;
    const auto outDevs = juce::MidiOutput::getAvailableDevices();
    const auto inDevs = juce::MidiInput::getAvailableDevices();
    outs.addItem (1000, "(none)", true, ! proc.isOutputOpen());
    for (int i = 0; i < outDevs.size(); ++i)
        outs.addItem (1001 + i, outDevs[i].name, true, outDevs[i].name == proc.getOutputPortName());
    ins.addItem (2000, "(none)", true, ! proc.isInputOpen());
    for (int i = 0; i < inDevs.size(); ++i)
        ins.addItem (2001 + i, inDevs[i].name, true, inDevs[i].name == proc.getInputPortName());
    for (int d = 0; d < 16; ++d)
        ids.addItem (3000 + d, juce::String (d + 1), true, d == proc.getDeviceId());
    m.addSubMenu ("MIDI output (to the S-550 MIDI IN)", outs);
    m.addSubMenu ("MIDI input (from the S-550 MIDI OUT)", ins);
    m.addSubMenu ("Device ID (as on the S-550 display)", ids);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&setupBtn), [this, outDevs, inDevs] (int r)
    {
        if (r == 1000) proc.setOutputPort ({});
        else if (r > 1000 && r < 2000) proc.setOutputPort (outDevs[r - 1001].identifier);
        else if (r == 2000) proc.setInputPort ({});
        else if (r > 2000 && r < 3000) proc.setInputPort (inDevs[r - 2001].identifier);
        else if (r >= 3000) proc.setDeviceId (r - 3000);
        repaint();
    });
}

void S5Editor::loadFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Load S-550 .syx (scene, backup, tone or patch)", proc.getDataFolder(), "*.syx");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
    {
        const auto f = c.getResult();
        if (f == juce::File())
            return;
        // Into the editor and the unit (the editor saves what the unit had first).
        proc.loadFile (f, proc.isOutputOpen());
    });
}

void S5Editor::saveFile (int what)
{
    const juce::String name = what == 0 ? "Scene" : what == 1 ? "Tone " + proc.toneName (proc.getCurrentTone()) : "Patch " + proc.patchName (proc.getCurrentPatch());
    chooser = std::make_unique<juce::FileChooser> ("Save .syx", proc.getDataFolder().getChildFile (name.trim() + ".syx"), "*.syx");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this, what] (const juce::FileChooser& c)
    {
        auto f = c.getResult();
        if (f == juce::File())
            return;
        f = f.withFileExtension ("syx");
        const bool ok = what == 0 ? proc.saveSceneFile (f) : what == 1 ? proc.saveToneFile (f) : proc.savePatchFile (f);
        statusText = ok ? "Saved " + f.getFileName() : "Nothing to save (read the unit first)";
        repaint();
    });
}
