#include "PluginEditor.h"

namespace
{
const juce::Colour phos (0xff6dff9a), phosDim (0xff2f8f52), phosBg (0xff0a1a10), phosLine (0xff1f4d30), phosBright (0xffb8ffd0);
const juce::Colour rackTop (0xff26262a), rackBottom (0xff141416);
constexpr int W = S5Panel::W, H = S5Panel::H;

const juce::StringArray tabNames { "TONE", "PATCH", "PLAY", "LIBRARY", "MIDI MONITOR", "WAVE", "PANEL", "KEYMAP" };
const int tabOrder[] = { 6, 2, 0, 5, 7, 1, 3, 4 };   // PANEL, PLAY, TONE, WAVE, KEYMAP, PATCH, LIBRARY, MIDI MONITOR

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

struct S5Panel::Field : public juce::Component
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

struct S5Panel::EnvGraph : public juce::Component
{
    EnvGraph (S5Processor& p, juce::String pre) : proc (p), prefix (std::move (pre)) {}

    int idx (const juce::String& id) const { return S5Processor::paramIndex ("t_" + prefix + id); }
    int val (const juce::String& id) const { return proc.getValue (idx (id)); }

    // Points 1..end+1 of the envelope in screen coordinates. Time of a segment grows as its rate falls.
    struct Geo { std::vector<juce::Point<float>> pts; float sx, sy; int sus, end; };
    Geo geo() const
    {
        Geo G;
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        G.sus = val ("Sus");
        G.end = juce::jlimit (1, 7, val ("End"));
        std::vector<juce::Point<float>> raw { { 0.0f, 0.0f } };
        float x = 0.0f;
        for (int i = 1; i <= G.end + 1 && i <= 8; ++i)
        {
            x += segLen (val ("R" + juce::String (i)));
            raw.push_back ({ x, (float) val ("L" + juce::String (i)) });
            if (i - 1 == G.sus)
                x += 60.0f;   // the sustain is held
        }
        // While a point is dragged the time scale stays as it was at the click, so the point follows the
        // mouse (points may then run past the right edge); it fits the width again on release.
        G.sx = dragPoint > 0 ? startSx : (r.getWidth() - 20.0f) / juce::jmax (1.0f, x);
        G.sy = (r.getHeight() - 18.0f) / 127.0f;
        for (auto& q : raw)
            G.pts.push_back ({ r.getX() + 10.0f + q.x * G.sx, r.getBottom() - 6.0f - q.y * G.sy });
        return G;
    }
    static float segLen (int rate) { return s5::envSegLen (rate); }
    static int rateForLength (float len) { return s5::envRateForLength (len); }

    // Nearest point within 10 px; on a tie (fast rates put points on top of each other) the later one.
    int pointAt (juce::Point<float> m) const
    {
        const auto G = geo();
        int best = -1;
        float bestD = 10.0f;
        for (size_t i = 1; i < G.pts.size(); ++i)
        {
            const float d = G.pts[i].getDistanceFrom (m);
            if (d <= bestD) { bestD = d; best = (int) i; }
        }
        return best;
    }
    bool toneKnown() const { return proc.isToneKnown (proc.getCurrentTone()); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (phosLine);
        g.drawRect (r);
        g.reduceClipRegion (r.toNearestInt());
        g.setColour (phosDim);
        g.setFont (mono (10.0f));
        g.drawText ("drag points (Shift: level only, Alt: fine)  right click: SUS/END", r.reduced (6, 3), juce::Justification::topRight);
        const auto G = geo();
        juce::Path path;
        for (size_t i = 0; i < G.pts.size(); ++i)
        {
            const auto p = G.pts[i];
            if (i == 0) path.startNewSubPath (p); else path.lineTo (p);
        }
        g.setColour (phos);
        g.strokePath (path, juce::PathStrokeType (2.0f));
        for (size_t i = 1; i < G.pts.size(); ++i)
        {
            const auto p = G.pts[i];
            const bool isSus = (int) i - 1 == G.sus, active = (int) i == dragPoint || (int) i == hoverPoint;
            g.setColour (active ? juce::Colour (0xffe0b040) : phos);
            const float rad = active ? 5.0f : 3.0f;
            if (isSus) g.drawEllipse (p.x - rad - 1, p.y - rad - 1, 2 * rad + 2, 2 * rad + 2, 1.5f);
            else g.fillEllipse (p.x - rad, p.y - rad, 2 * rad, 2 * rad);
            g.setFont (mono (10.0f));
            juce::String t = juce::String ((int) i) + (isSus ? " SUS" : "") + ((int) i - 1 == G.end ? " END" : "");
            if (active)
                t << "  L" << val ("L" + juce::String ((int) i)) << " R" << val ("R" + juce::String ((int) i));
            const float tx = juce::jmin (p.x - 20.0f, (float) getWidth() - 110.0f);
            g.drawText (t, (int) tx, (int) juce::jmax (2.0f, p.y - 16), 110, 12, juce::Justification::centredLeft);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = pointAt (e.position);
        if (h != hoverPoint) { hoverPoint = h; repaint(); }
        setMouseCursor (h > 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { hoverPoint = -1; repaint(); }

    // Drag a point: up/down = its level, left/right = the time of the segment before it (its rate).
    // Shift locks the time and changes only the level.
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragPoint = pointAt (e.position);
        if (dragPoint < 0)
            return;
        if (! toneKnown())
        {
            dragPoint = -1;
            return;
        }
        if (e.mods.isPopupMenu())
        {
            // Sustain and end points (stored 0-based: point n = value n-1). Sustain never after the end.
            const int n = dragPoint, G_end = juce::jlimit (1, 7, val ("End"));
            dragPoint = -1;
            juce::PopupMenu m;
            m.addItem (1, "Sustain at point " + juce::String (n), n - 1 <= G_end && n <= 8, val ("Sus") == n - 1);
            m.addItem (2, "End at point " + juce::String (n), n >= 2 && n - 1 >= val ("Sus"), G_end == n - 1);
            const int tone = proc.getCurrentTone();
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                             [this, n, tone] (int r)
                             {
                                 if (proc.getCurrentTone() != tone || ! toneKnown())
                                     return;
                                 if (r == 1) proc.setValue (idx ("Sus"), n - 1);
                                 if (r == 2) proc.setValue (idx ("End"), n - 1);
                                 repaint();
                             });
            return;
        }
        dragTone = proc.getCurrentTone();
        const int grabbed = dragPoint;
        dragPoint = -1;
        const auto G = geo();   // the scale as drawn now
        dragPoint = grabbed;
        startL = val ("L" + juce::String (dragPoint));
        startR = val ("R" + juce::String (dragPoint));
        startSx = G.sx;
        startSy = G.sy;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragPoint < 0 || proc.getCurrentTone() != dragTone)
        {
            dragPoint = -1;
            return;
        }
        const auto d = e.position - e.mouseDownPosition;
        // Alt: fine moves (a quarter of the mouse travel).
        const float fine = e.mods.isAltDown() ? 0.25f : 1.0f;
        const int L = juce::jlimit (0, 127, juce::roundToInt ((float) startL - fine * d.y / startSy));
        const juce::String li = "L" + juce::String (dragPoint), ri = "R" + juce::String (dragPoint);
        if (L != val (li))
            proc.setValue (idx (li), L);
        if (! e.mods.isShiftDown())
        {
            const int R = rateForLength (segLen (startR) + fine * d.x / startSx);
            if (R != val (ri))
                proc.setValue (idx (ri), R);
        }
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { dragPoint = -1; repaint(); }

    S5Processor& proc;
    juce::String prefix;
    int dragPoint = -1, hoverPoint = -1, startL = 0, startR = 1, dragTone = -1;
    float startSx = 1.0f, startSy = 1.0f;
};

//==============================================================================
// Tone to key map of the patch: two rows (1st and 2nd tone) over 109 keys, C0-C8 (notes 12-120).
// Click or drag on a row paints the brush tone; the S-550 gets one DT1 per change.

struct S5Panel::KeyMap : public juce::Component
{
    KeyMap (S5Panel& e) : ed (e) {}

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

    S5Panel& ed;
    int hoverKey = -1, dragRow = -1, lastKey = -1;
};

//==============================================================================
// Library: the 32 patches and 64 tones in memory, click to edit.

struct S5Panel::Library : public juce::Component
{
    Library (S5Panel& e) : ed (e) {}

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

    S5Panel& ed;
};

//==============================================================================
// PLAY: the parts of the multi (function area, editable) and the MIDI receive switches (read only).

struct S5Panel::MultiView : public juce::Component
{
    MultiView (S5Panel& e) : ed (e) {}

    // Like the PLAY page of the S-550: 8 parts with channel, patch, output (of the patch) and level.
    // Click the part letter to edit that patch; click CH, Patch or Out for a list; drag Level up and down.
    static constexpr int rowH = 26, top = 56, xPart = 0, xCh = 90, xPatch = 170, xOut = 560, xLevel = 640, wLevel = 90;

    juce::Rectangle<int> cell (int part, int x, int w) const { return { x, top + part * rowH, w, rowH - 2 }; }

    void paint (juce::Graphics& g) override
    {
        auto& p = ed.proc;
        if (! p.isFunctionKnown() || ! p.isMidiKnown())
        {
            g.setFont (mono (13.0f));
            g.setColour (phos);
            g.drawText ("Not read yet: GET ALL reads the PLAY settings.", getLocalBounds(), juce::Justification::centred);
            return;
        }
        const auto fn = p.getFunction(), mi = p.getMidi();
        const int vm = fn[(size_t) s5::fnVoiceMode];
        g.setFont (mono (15.0f, true));
        g.setColour (phosBright);
        g.drawText (voiceModeText (vm), 0, 0, 420, 22, juce::Justification::centredLeft);
        g.setColour (phosDim);
        g.setFont (mono (12.0f));
        g.drawText ("(click to change)", 300, 0, 200, 22, juce::Justification::centredLeft);
        g.setFont (mono (15.0f, true));
        g.setColour (phos);
        g.drawText ("PART", xPart, top - 26, 80, 22, juce::Justification::centredLeft);
        g.drawText ("CH", xCh, top - 26, 60, 22, juce::Justification::centred);
        g.drawText ("Patch", xPatch, top - 26, 200, 22, juce::Justification::centredLeft);
        g.drawText ("Out", xOut, top - 26, 60, 22, juce::Justification::centred);
        g.drawText ("Level", xLevel, top - 26, wLevel, 22, juce::Justification::centred);
        for (int i = 0; i < 8; ++i)
        {
            const int ch = fn[(size_t) (s5::fnMultiCh + i)], pn = fn[(size_t) (s5::fnMultiPatch + i)] & 31,
                      lv = fn[(size_t) (s5::fnMultiLevel + i)];
            const bool on = ch < 16, editing = pn == p.getCurrentPatch();
            const auto patch = p.getPatch (pn);
            if (editing)
            {
                g.setColour (phosLine);
                g.fillRect (0, top + i * rowH, getWidth(), rowH - 2);
            }
            g.setColour (on ? phosBright : phosDim);
            g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + i)) + (editing ? "  <" : ""), cell (i, xPart, 80), juce::Justification::centredLeft);
            g.drawText (on ? juce::String (ch + 1) : juce::String ("Off"), cell (i, xCh, 60), juce::Justification::centred);
            g.drawText (juce::String (s5::patchName (pn)) + "  " + p.patchName (pn), cell (i, xPatch, 360), juce::Justification::centredLeft);
            const int out = patch[0xf3];
            g.drawText (out < 8 ? juce::String (out + 1) : juce::String ("Tone"), cell (i, xOut, 60), juce::Justification::centred);
            auto lr = cell (i, xLevel, wLevel);
            g.setColour (phosDim);
            g.fillRect (lr.withHeight (2).withY (lr.getBottom() - 2).withWidth (lv * wLevel / 127));
            g.setColour (on ? phosBright : phosDim);
            g.drawText (juce::String (lv), lr, juce::Justification::centred);
        }
        // MIDI receive switches and the rest: read only.
        int y = top + 8 * rowH + 20;
        g.setFont (mono (12.0f));
        g.setColour (phosDim);
        g.drawText ("MIDI receive (read only, change on the S-550)", 0, y, 600, 18, juce::Justification::centredLeft);
        y += 20;
        auto onOff = [] (int v) { return juce::String (v ? "On" : "-"); };
        auto row = [&] (const juce::String& label, int base)
        {
            g.setColour (phos);
            g.drawText (label, 0, y, 140, 18, juce::Justification::centredLeft);
            for (int i = 0; i < 8; ++i)
                g.drawText (onOff (mi[(size_t) (base + i)]), 150 + i * 70, y, 70, 18, juce::Justification::centred);
            y += 18;
        };
        g.setColour (phos);
        for (int i = 0; i < 8; ++i)
            g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + i)), 150 + i * 70, y, 70, 18, juce::Justification::centred);
        y += 18;
        row ("Prog change", s5::miRxPc);
        row ("Bender", s5::miRxBend);
        row ("Modulation", s5::miRxMod);
        row ("Hold", s5::miRxHold);
        row ("Aftertouch", s5::miRxAt);
        row ("Volume", s5::miRxVol);
        y += 10;
        static const char* ext[] = { "Off", "Mouse", "RC-100" };
        g.setColour (phos);
        g.drawText ("Master tune " + juce::String ((int) (int8_t) fn[(size_t) s5::fnMasterTune])
                        + "   Ext controller " + juce::String (fn[(size_t) s5::fnExtCtrl] < 3 ? ext[fn[(size_t) s5::fnExtCtrl]] : "?")
                        + "   System exclusive " + juce::String (mi[(size_t) s5::miSysex] ? "On" : "Off")
                        + "   Device ID " + juce::String (mi[(size_t) s5::miDeviceId] + 1)
                        + "   Disk " + juce::String (s5::readText (fn.data(), s5::fnLabel1, 12)).trim(),
                    0, y, getWidth(), 18, juce::Justification::centredLeft);
        g.setColour (phosDim);
        g.drawText ("Changes go to the S-550 RAM at once (the floppy does not change). The part you click is edited in TONE and PATCH.",
                    0, getHeight() - 18, getWidth(), 16, juce::Justification::centredLeft);
    }

    static juce::String voiceModeText (int vm)
    {
        return vm == 0 ? juce::String ("Last Note Priority") : vm == 1 ? juce::String ("First Note Priority") : "Fix mode " + juce::String (vm - 1);
    }

    int partAt (juce::Point<int> pt) const
    {
        const int i = (pt.y - top) / rowH;
        return pt.y >= top && i >= 0 && i < 8 ? i : -1;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto& p = ed.proc;
        if (! p.isFunctionKnown())
            return;
        const auto fn = p.getFunction();
        if (e.y < 22)
        {
            juce::PopupMenu m;
            for (int v = 0; v < 24; ++v)
                m.addItem (v + 1, voiceModeText (v), true, v == fn[(size_t) s5::fnVoiceMode]);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> (e.x, e.y, 1, 1))),
                             [this] (int r) { if (r > 0) ed.proc.setVoiceMode (r - 1); });
            return;
        }
        const int part = partAt (e.getPosition());
        if (part < 0)
            return;
        const int pn = fn[(size_t) (s5::fnMultiPatch + part)] & 31;
        const auto at = juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (juce::Rectangle<int> (e.x, e.y, 1, 1)));
        if (e.x < xCh)
        {
            p.selectPatch (pn);
        }
        else if (e.x < xPatch)
        {
            juce::PopupMenu m;
            for (int c = 0; c < 16; ++c)
                m.addItem (c + 1, "Channel " + juce::String (c + 1), true, fn[(size_t) (s5::fnMultiCh + part)] == c);
            m.addItem (17, "Off", true, fn[(size_t) (s5::fnMultiCh + part)] >= 16);
            m.showMenuAsync (at, [this, part] (int r) { if (r > 0) ed.proc.setPartValue (S5Processor::partChannel, part, r - 1); });
        }
        else if (e.x < xOut)
        {
            juce::PopupMenu m;
            for (int n = 0; n < s5::numPatches; ++n)
                m.addItem (n + 1, juce::String (s5::patchName (n)) + "  " + p.patchName (n), true, n == pn);
            m.showMenuAsync (at, [this, part] (int r) { if (r > 0) ed.proc.setPartValue (S5Processor::partPatch, part, r - 1); });
        }
        else if (e.x < xLevel)
        {
            juce::PopupMenu m;
            const int out = p.getPatch (pn)[0xf3];
            for (int o = 0; o < 8; ++o)
                m.addItem (o + 1, "Output " + juce::String (o + 1), true, out == o);
            m.addItem (9, "Tone (each tone's own output)", true, out == 8);
            m.showMenuAsync (at, [this, pn] (int r) { if (r > 0) ed.proc.setPatchOutput (pn, r - 1); });
        }
        else
        {
            dragPart = part;
            dragStart = fn[(size_t) (s5::fnMultiLevel + part)];
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragPart < 0)
            return;
        ed.proc.setPartValue (S5Processor::partLevel, dragPart, juce::jlimit (0, 127, dragStart - e.getDistanceFromDragStartY() / 2));
    }

    void mouseUp (const juce::MouseEvent&) override { dragPart = -1; }

    S5Panel& ed;
    int dragPart = -1, dragStart = 0;
};

//==============================================================================

struct S5Panel::MonitorView : public juce::Component
{
    MonitorView (S5Panel& e) : ed (e) {}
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
    S5Panel& ed;
};

// The samples of the tone being edited (its wave segments), with Start, Loop and End. READ WAVE asks the
// S-550 for the segments with RQ1 (read only). Drag a marker to move it (DT1 of the tone's points, RAM);
// the nudge buttons move the selected marker by 1 or 10 samples. Points count from the tone's first segment.
struct S5Panel::WaveView : public juce::Component
{
    WaveView (S5Panel& e) : ed (e) {}
    bool zoomLoop = false;
    int selected = 2;   // 0 start, 1 loop, 2 end
    int dragging = -1;
    int savedTone = -1, saved[3] {};

    struct Geo { int bank, base, len, from, count, pts[3]; juce::Rectangle<float> r; };

    Geo geo() const
    {
        Geo g;
        const int n = ed.proc.getCurrentTone();
        const auto t = ed.proc.getTone (n);
        g.bank = S5Processor::waveBankOfTone (n, t[0x0d]);
        const int top = juce::jlimit (0, s5::segmentsPerBank - 1, (int) t[0x0e]);
        g.len = juce::jlimit (1, s5::segmentsPerBank - top, (int) t[0x0f]) * s5::samplesPerSegment;
        g.base = top * s5::samplesPerSegment;
        auto point = [&] (int off) { return (t[(size_t) off] << 16) | (t[(size_t) off + 1] << 8) | t[(size_t) off + 2]; };
        g.pts[0] = point (0x10);
        g.pts[1] = point (0x16);
        g.pts[2] = point (0x13);
        g.from = 0;
        g.count = g.len;
        if (zoomLoop && g.pts[2] > g.pts[1])
        {
            const int span = g.pts[2] - g.pts[1];
            g.from = juce::jmax (0, g.pts[1] - span / 4);
            g.count = juce::jmax (64, juce::jmin (g.len - g.from, span + span / 2));
        }
        g.r = getLocalBounds().reduced (0, 18).toFloat();
        return g;
    }

    static float xOf (const Geo& g, int smp) { return g.r.getX() + (float) (smp - g.from) * g.r.getWidth() / (float) g.count; }
    static int smpOf (const Geo& g, float x) { return g.from + juce::roundToInt ((x - g.r.getX()) * (float) g.count / g.r.getWidth()); }

    void remember()
    {
        const auto g = geo();
        if (savedTone != ed.proc.getCurrentTone())
        {
            savedTone = ed.proc.getCurrentTone();
            std::copy (g.pts, g.pts + 3, saved);
        }
    }

    void movePoint (int which, int value)
    {
        remember();
        const auto g = geo();
        int p[3] = { g.pts[0], g.pts[1], g.pts[2] };
        p[which] = value;
        ed.proc.setPoints (p[0], p[1], p[2]);
    }

    void nudge (int delta) { const auto g = geo(); movePoint (selected, g.pts[selected] + delta); }

    void restore()
    {
        if (savedTone == ed.proc.getCurrentTone())
            ed.proc.setPoints (saved[0], saved[1], saved[2]);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto g = geo();
        float best = 1.0e9f;
        for (int i = 0; i < 3; ++i)
        {
            const float d = std::abs (xOf (g, g.pts[i]) - (float) e.x);
            if (d < best) { best = d; selected = i; }
        }
        dragging = best < 10.0f ? selected : -1;
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging >= 0)
            movePoint (dragging, smpOf (geo(), (float) e.x));
    }

    void mouseUp (const juce::MouseEvent&) override { dragging = -1; }

    void paint (juce::Graphics& g) override
    {
        const auto G = geo();
        const auto& r = G.r;
        g.setColour (phosLine);
        g.drawRect (r);
        g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());

        const auto samples = ed.proc.getWave (G.bank, G.base + G.from, G.count);
        const int w = (int) r.getWidth();
        g.setColour (phos);
        for (int x = 0; x < w; ++x)
        {
            const int a = (int) ((int64_t) x * G.count / w), b = juce::jmax (a + 1, (int) ((int64_t) (x + 1) * G.count / w));
            const int seg = (G.base + G.from + a) / s5::samplesPerSegment;
            if (! ed.proc.isSegmentKnown (G.bank, juce::jmin (seg, s5::segmentsPerBank - 1)))
                continue;
            int lo = 2047, hi = -2048;
            for (int i = a; i < b && i < G.count; ++i)
            {
                lo = juce::jmin (lo, (int) samples[(size_t) i]);
                hi = juce::jmax (hi, (int) samples[(size_t) i]);
            }
            const float y1 = r.getCentreY() - (float) hi / 2048.0f * r.getHeight() / 2.0f;
            const float y2 = r.getCentreY() - (float) lo / 2048.0f * r.getHeight() / 2.0f;
            g.drawVerticalLine ((int) r.getX() + x, y1, juce::jmax (y1 + 1.0f, y2));
        }
        g.setFont (mono (11.0f));
        const int firstSeg = (G.base + G.from) / s5::samplesPerSegment;
        for (int s = firstSeg; s * s5::samplesPerSegment < G.base + G.from + G.count && s < s5::segmentsPerBank; ++s)
        {
            const float x0 = juce::jmax (r.getX(), xOf (G, s * s5::samplesPerSegment - G.base));
            const float x1 = juce::jmin (r.getRight(), xOf (G, (s + 1) * s5::samplesPerSegment - G.base));
            g.setColour (phosLine);
            g.drawVerticalLine ((int) x0, r.getY(), r.getBottom());
            if (! ed.proc.isSegmentKnown (G.bank, s))
            {
                g.setColour (phosDim);
                g.drawText ("seg " + juce::String (s + 1) + " not read", juce::Rectangle<float> (x0, r.getCentreY() - 20, x1 - x0, 16),
                            juce::Justification::centred, true);
            }
        }
        static const char* names[] = { "START", "LOOP", "END" };
        const juce::Colour cols[] = { phosBright, juce::Colour (0xffffd060), phosBright };
        for (int i = 0; i < 3; ++i)
        {
            const int smp = G.pts[i];
            if (smp < G.from || smp > G.from + G.count)
                continue;
            const float x = xOf (G, smp);
            g.setColour (cols[i]);
            g.fillRect (x - (i == selected ? 1.0f : 0.5f), r.getY() - 14, i == selected ? 3.0f : 1.0f, r.getHeight() + 14);
            g.drawText (juce::String (names[i]) + (i == selected ? " *" : ""), juce::Rectangle<float> (x + 4, r.getY() - 16, 90, 14),
                        juce::Justification::centredLeft);
        }
        g.setColour (phosDim);
        g.drawText ("Wave " + juce::String::charToString ((juce::juce_wchar) ('A' + G.bank)) + "  segments " + juce::String (G.base / s5::samplesPerSegment + 1)
                        + "-" + juce::String ((G.base + G.len) / s5::samplesPerSegment) + "    start " + juce::String (G.pts[0]) + "   loop "
                        + juce::String (G.pts[1]) + "   end " + juce::String (G.pts[2]) + "   (samples from the tone's first segment)",
                    getLocalBounds().removeFromBottom (16), juce::Justification::centredLeft, true);
    }
    S5Panel& ed;
};

//==============================================================================
// KEYMAP page, after the MAPPING view of Logic's Sampler: on the left the tones the current patch plays,
// on the right one column per zone (a run of keys with the same tone) above a keyboard, and a strip with
// the selected zone. Height follows the patch Key Mode: Normal/Unison only the 1st tone; V-Sw the 1st tone
// below the velocity threshold and the 2nd above it (threshold line draggable); V-Mix/X-Fade two lanes.
// Zone edges between two zones can be dragged: the keys passed over take the tone of the zone that grows,
// so no key is ever left without a tone (there is no "none" on the S-550).
struct S5Panel::KeymapView : public juce::Component
{
    explicit KeymapView (S5Panel& e) : ed (e) {}

    struct Run { int row, from, to, tone; };
    static constexpr float listW = 230.0f, kbH = 56.0f, stripH = 46.0f, headH = 22.0f;
    const juce::Colour gold { 0xffe0b040 };

    std::vector<uint8_t> patch() const { return ed.proc.getPatch (ed.proc.getCurrentPatch()); }
    int keyMode (const std::vector<uint8_t>& p) const { return juce::jlimit (0, 4, (int) p[0x0f]); }
    bool twoRows (int km) const { return km >= 1 && km <= 3; }

    static std::vector<Run> runs (const std::vector<uint8_t>& p, int row)
    {
        std::vector<Run> out;
        const int base = row == 0 ? s5::patchKey1 : s5::patchKey2;
        int start = 0;
        for (int k = 1; k <= s5::numKeys; ++k)
            if (k == s5::numKeys || p[(size_t) (base + k)] != p[(size_t) (base + start)])
            {
                out.push_back ({ row, start, k - 1, (int) p[(size_t) (base + start)] });
                start = k;
            }
        return out;
    }

    juce::Rectangle<float> mapArea() const
    {
        return getLocalBounds().toFloat().withTrimmedLeft (listW + 10).withTrimmedTop (headH).withTrimmedBottom (kbH + stripH + 6);
    }
    // Zoom: how many keys fill the width (109 = all); scroll: the first key shown.
    int visibleKeys = s5::numKeys;
    float firstKey = 0.0f;
    float keyW() const { return mapArea().getWidth() / (float) visibleKeys; }
    float keyX (int k) const { return mapArea().getX() + ((float) k - firstKey) * keyW(); }
    int keyAtX (float x) const { return juce::jlimit (0, s5::numKeys - 1, (int) std::floor ((x - mapArea().getX()) / keyW() + firstKey)); }
    void setZoom (int keysShown, float centreKey)
    {
        visibleKeys = juce::jlimit (12, s5::numKeys, keysShown);
        scrollTo (centreKey - visibleKeys * 0.5f);
    }
    void scrollTo (float k)
    {
        firstKey = juce::jlimit (0.0f, (float) (s5::numKeys - visibleKeys), k);
        repaint();
    }
    juce::Rectangle<float> zoomButton (int i) const   // 0 "-", 1 "+", 2 "ALL"
    {
        const auto a = mapArea();
        return { a.getRight() - 150.0f + i * 40.0f + (i == 2 ? 0.0f : 0.0f), 0.0f, i == 2 ? 60.0f : 34.0f, headH - 5.0f };
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (! mapArea().withBottom (mapArea().getBottom() + kbH).contains (e.position))
            return;
        if (e.mods.isCommandDown() || e.mods.isCtrlDown())
            setZoom (juce::roundToInt (visibleKeys * (w.deltaY > 0 ? 0.8f : 1.25f)), (float) keyAtX (e.position.x));
        else
            scrollTo (firstKey - (std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * 20.0f);
    }

    // Lane of a row: whole height when only the 1st tone plays, else the 2nd tone above the 1st.
    juce::Rectangle<float> lane (int row, int km, const std::vector<uint8_t>& p) const
    {
        auto a = mapArea();
        if (! twoRows (km))
            return row == 0 ? a : juce::Rectangle<float>();
        float split = 0.5f;
        if (km == 1)   // V-Sw: velocity upwards, 2nd tone above the threshold
            split = 1.0f - juce::jlimit (1, 127, (int) p[0x10]) / 127.0f;
        const float y = a.getY() + a.getHeight() * split;
        return row == 1 ? a.withBottom (y) : a.withTop (y);
    }

    // The tone that covers most keys of a busy patch is drawn quieter: on drum disks it fills the unused keys.
    int fillerTone (const std::vector<uint8_t>& p) const
    {
        int count[s5::numTones] {};
        for (int k = 0; k < s5::numKeys; ++k)
            ++count[juce::jlimit (0, s5::numTones - 1, (int) p[(size_t) (s5::patchKey1 + k)])];
        int best = 0, distinct = 0;
        for (int t = 0; t < s5::numTones; ++t)
        {
            distinct += count[t] > 0 ? 1 : 0;
            if (count[t] > count[best]) best = t;
        }
        return distinct >= 3 && count[best] >= 24 ? best : -1;
    }

    std::vector<int> listedTones (const std::vector<uint8_t>& p) const
    {
        std::vector<int> out;
        const int km = keyMode (p);
        for (int row = 0; row < (twoRows (km) ? 2 : 1); ++row)
            for (auto& r : runs (p, row))
                if (std::find (out.begin(), out.end(), r.tone) == out.end())
                    out.push_back (r.tone);
        std::sort (out.begin(), out.end());
        return out;
    }

    static juce::String noteName (int note)
    {
        static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (n[note % 12]) + juce::String (note / 12 - 1);
    }

    void paint (juce::Graphics& g) override
    {
        if (! ed.proc.isPatchKnown (ed.proc.getCurrentPatch()))
        {
            g.setColour (phos);
            g.setFont (mono (14.0f));
            g.drawText ("This patch has not been read yet: press GET or GET ALL.", getLocalBounds(), juce::Justification::centred);
            return;
        }
        const auto p = patch();
        const int km = keyMode (p), filler = fillerTone (p), sel = ed.proc.getCurrentTone();

        // Header
        g.setFont (mono (12.0f, true));
        g.setColour (phosBright);
        juce::String head = patchLabel (ed.proc, ed.proc.getCurrentPatch()) + "    Key Mode " + s5::lists::keyMode[km];
        if (km == 1) head << "    velocity threshold " << (int) p[0x10] << " (drag the line)";
        if (km == 2 || km == 3) head << "    both tones sound: upper lane 2nd tone, lower lane 1st tone";
        g.drawText (head, getLocalBounds().withTrimmedLeft ((int) listW + 10).withTrimmedRight (200).removeFromTop ((int) headH - 4), juce::Justification::centredLeft, true);

        // Tone list
        auto list = getLocalBounds().toFloat().withWidth (listW);
        g.setColour (phosBg);
        g.fillRect (list);
        g.setColour (phosLine);
        g.drawRect (list, 1.0f);
        g.setColour (phosDim);
        g.setFont (mono (11.0f));
        g.drawText ("TONES OF THE PATCH", list.removeFromTop (20).reduced (8, 0), juce::Justification::centredLeft);
        rows.clear();
        for (int t : listedTones (p))
        {
            auto r = list.removeFromTop (20);
            rows.push_back ({ r, t });
            if (t == sel)
            {
                g.setColour (gold.withAlpha (0.25f));
                g.fillRect (r);
            }
            g.setColour (t == filler ? phosDim : toneColour (t));
            g.fillRect (r.withWidth (6).reduced (0, 3).translated (6, 0));
            g.setColour (t == sel ? gold : phos);
            g.setFont (mono (12.0f, t == sel));
            g.drawText (toneLabel (ed.proc, t), r.withTrimmedLeft (18), juce::Justification::centredLeft, true);
        }

        // Zoom buttons
        {
            const char* zl[] = { "-", "+", "ALL" };
            g.setFont (mono (12.0f, true));
            for (int i = 0; i < 3; ++i)
            {
                const auto r = zoomButton (i);
                g.setColour (phosBg);
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (phosDim);
                g.drawRoundedRectangle (r, 3.0f, 1.0f);
                g.setColour (phosBright);
                g.drawText (zl[i], r, juce::Justification::centred);
            }
            g.setColour (phosDim);
            g.setFont (mono (11.0f));
            g.drawText ("zoom", zoomButton (0).translated (-44, 0).withWidth (40), juce::Justification::centredRight);
        }
        // Map background: a faint column per key, darker on black keys.
        const auto a = mapArea();
        g.saveState();
        g.reduceClipRegion (a.withBottom (a.getBottom() + kbH).toNearestInt());
        g.setColour (juce::Colour (0xff06120b));
        g.fillRect (a);
        for (int k = 0; k < s5::numKeys; ++k)
        {
            const int pc = (s5::firstKey + k) % 12;
            if (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10)
            {
                g.setColour (juce::Colour (0xff030a06));
                g.fillRect (juce::Rectangle<float> (keyX (k), a.getY(), keyW(), a.getHeight()));
            }
            if (pc == 0)
            {
                g.setColour (phosLine.withAlpha (0.6f));
                g.fillRect (juce::Rectangle<float> (keyX (k), a.getY(), 1.0f, a.getHeight()));
            }
        }

        // Zones
        for (int row = 0; row < 2; ++row)
        {
            const auto ln = lane (row, km, p);
            if (ln.isEmpty())
                continue;
            for (auto& r : runs (p, row))
            {
                auto z = juce::Rectangle<float> (keyX (r.from), ln.getY(), keyX (r.to + 1) - keyX (r.from), ln.getHeight()).reduced (1.0f, 2.0f);
                const bool isSel = r.tone == sel, isFiller = r.tone == filler;
                const bool isClicked = isSel && clicked.row == row && clicked.from == r.from;
                juce::Colour c = isSel ? gold : isFiller ? phosLine : toneColour (r.tone).withMultipliedBrightness (0.75f);
                g.setColour (c.withAlpha (isFiller && ! isSel ? 0.55f : 0.9f));
                g.fillRoundedRectangle (z, 2.0f);
                if (isClicked)
                {
                    g.setColour (juce::Colours::white);
                    g.drawRoundedRectangle (z, 2.0f, 1.5f);
                }
                // Name: horizontal when the zone is wide enough, else vertical, letter by letter.
                const juce::String name = ed.proc.isToneKnown (r.tone) ? ed.proc.toneName (r.tone).trim() : juce::String (s5::toneName (r.tone));
                g.setColour (isSel ? juce::Colour (0xff1a1200) : isFiller ? phosDim : juce::Colour (0xff04140a));
                const auto zv = z.getIntersection (a);
                if (zv.getWidth() >= 60)
                {
                    g.setFont (mono (12.0f, true));
                    g.drawText (juce::String (s5::toneName (r.tone)) + " " + name, zv.reduced (4, 2).removeFromTop (16), juce::Justification::centredLeft, true);
                }
                else
                {
                    g.setFont (mono (juce::jmin (11.0f, z.getWidth() + 2.0f), true));
                    float y = z.getY() + 3;
                    for (auto ch : (juce::String (s5::toneName (r.tone)).replace ("-", "") + " " + name))
                    {
                        if (y + 11 > z.getBottom()) break;
                        g.drawText (juce::String::charToString (ch), juce::Rectangle<float> (z.getX(), y, z.getWidth(), 11), juce::Justification::centred);
                        y += 11;
                    }
                }
            }
        }
        if (twoRows (km))
        {
            const float y = lane (0, km, p).getY();
            g.setColour (km == 1 ? gold : phosDim);
            g.fillRect (juce::Rectangle<float> (a.getX(), y - (km == 1 ? 1.5f : 0.5f), a.getWidth(), km == 1 ? 3.0f : 1.0f));
            g.setFont (mono (10.0f));
            g.drawText (km == 1 ? "2nd tone (velocity >= " + juce::String ((int) p[0x10]) + ")" : "2nd tone", juce::Rectangle<float> (a.getRight() - 220, a.getY() + 2, 216, 12), juce::Justification::centredRight);
            g.drawText ("1st tone", juce::Rectangle<float> (a.getRight() - 220, a.getBottom() - 14, 216, 12), juce::Justification::centredRight);
        }

        // Keyboard, one column per key like the zones: white under every key, black keys on top, the
        // original key of the selected tone in gold.
        const int orig = ed.proc.isToneKnown (sel) ? (int) ed.proc.getTone (sel)[0x0c] : -1;
        const float ky = a.getBottom() + 4, wh = kbH - 14;
        g.setColour (juce::Colour (0xffd8e8dc));
        g.fillRect (juce::Rectangle<float> (a.getX(), ky, a.getWidth(), wh));
        for (int k = 0; k < s5::numKeys; ++k)
        {
            const int note = s5::firstKey + k, pc = note % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            const auto col = juce::Rectangle<float> (keyX (k), ky, keyW(), wh);
            if (note == orig)
            {
                g.setColour (gold);
                g.fillRect (black ? col.withHeight (wh * 0.6f) : col);
            }
            else if (black)
            {
                g.setColour (juce::Colour (0xff101814));
                g.fillRect (col.withHeight (wh * 0.6f));
            }
            if (pc == 0 || pc == 5)   // B|C and E|F: white keys side by side
            {
                g.setColour (juce::Colour (0xff6a7a70));
                g.fillRect (juce::Rectangle<float> (col.getX(), ky, 1.0f, wh));
            }
            if (pc == 0)
            {
                g.setColour (phos);
                g.setFont (mono (10.0f));
                g.drawText (noteName (note), juce::Rectangle<float> (keyX (k), ky + wh + 1, 40, 12), juce::Justification::centredLeft);
            }
        }

        g.restoreState();
        if (visibleKeys < s5::numKeys)   // scroll bar
        {
            const float sb = a.getBottom() + kbH + 1;
            g.setColour (phosLine);
            g.fillRect (juce::Rectangle<float> (a.getX(), sb, a.getWidth(), 4));
            g.setColour (phosDim);
            g.fillRect (juce::Rectangle<float> (a.getX() + a.getWidth() * firstKey / s5::numKeys, sb, a.getWidth() * visibleKeys / s5::numKeys, 4));
        }
        // Strip of the selected zone
        auto s = getLocalBounds().toFloat().withTrimmedLeft (listW + 10).removeFromBottom (stripH);
        g.setColour (phosBg);
        g.fillRect (s);
        g.setColour (phosLine);
        g.drawRect (s, 1.0f);
        g.setFont (mono (12.0f));
        g.setColour (phosBright);
        juce::String info = "Zone  " + toneLabel (ed.proc, sel);
        if (ed.proc.isToneKnown (sel))
        {
            const auto t = ed.proc.getTone (sel);
            info << "    Orig key " << noteName (t[0x0c]) << " (" << (int) t[0x0c] << ")"
                 << "    Fine " << ((int) (int8_t) t[0x25]) << "    Level " << (int) t[0x47];
        }
        if (clicked.tone == sel && clicked.from >= 0)
            info << "    Keys " << noteName (s5::firstKey + clicked.from) << " to " << noteName (s5::firstKey + clicked.to)
                 << " (" << (s5::firstKey + clicked.from) << "-" << (s5::firstKey + clicked.to) << ")  " << (clicked.row == 0 ? "1st" : "2nd") << " tone";
        g.drawText (info, s.reduced (10, 0).removeFromTop (24), juce::Justification::centredLeft, true);
        g.setColour (phosDim);
        g.setFont (mono (11.0f));
        g.drawText ("Click a zone to edit its tone (double click: TONE page). Drag the border between two zones to move it. "
                    "Note names: C4 = MIDI 60 (Logic calls it C3).",
                    s.reduced (10, 0).removeFromBottom (20), juce::Justification::centredLeft, true);
    }

    // Border between two adjacent zones of a row near x, or -1. Returns the first key right of the border.
    int borderAt (const std::vector<uint8_t>& p, int row, float x) const
    {
        const auto rs = runs (p, row);
        for (size_t i = 1; i < rs.size(); ++i)
            if (std::abs (keyX (rs[i].from) - x) <= juce::jmax (3.0f, keyW() * 0.35f))
                return rs[i].from;
        return -1;
    }

    int rowAt (juce::Point<float> pt, const std::vector<uint8_t>& p) const
    {
        const int km = keyMode (p);
        for (int row = 0; row < 2; ++row)
            if (lane (row, km, p).contains (pt))
                return row;
        return -1;
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        if (! ed.proc.isPatchKnown (ed.proc.getCurrentPatch()))
            return;
        const auto p = patch();
        const int km = keyMode (p), row = rowAt (e.position, p);
        const bool onThresh = km == 1 && std::abs (e.position.y - lane (0, km, p).getY()) <= 4.0f;
        const bool onBorder = row >= 0 && borderAt (p, row, e.position.x) >= 0;
        setMouseCursor (onThresh ? juce::MouseCursor::UpDownResizeCursor : onBorder ? juce::MouseCursor::LeftRightResizeCursor
                                                                                    : juce::MouseCursor::NormalCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        drag = {};
        for (int i = 0; i < 3; ++i)
            if (zoomButton (i).contains (e.position))
            {
                const float centre = firstKey + visibleKeys * 0.5f;
                if (i == 2) setZoom (s5::numKeys, 0);
                else setZoom (juce::roundToInt (visibleKeys * (i == 1 ? 0.6f : 1.6f)), centre);
                return;
            }
        if (! ed.proc.isPatchKnown (ed.proc.getCurrentPatch()))
            return;
        const auto p = patch();
        for (auto& r : rows)
            if (r.first.contains (e.position))
            {
                clicked = { -1, -1, -1, r.second };
                ed.proc.selectTone (r.second);
                repaint();
                return;
            }
        const int km = keyMode (p);
        if (km == 1 && std::abs (e.position.y - lane (0, km, p).getY()) <= 4.0f)
        {
            drag.thresh = true;
            return;
        }
        const int row = rowAt (e.position, p);
        if (row < 0)
            return;
        const int b = borderAt (p, row, e.position.x);
        if (b >= 0)
        {
            const int base = row == 0 ? s5::patchKey1 : s5::patchKey2;
            drag = { false, row, b, (int) p[(size_t) (base + b - 1)], (int) p[(size_t) (base + b)] };
            return;
        }
        const int k = keyAtX (e.position.x);
        for (auto& r : runs (p, row))
            if (k >= r.from && k <= r.to)
            {
                clicked = r;
                ed.proc.selectTone (r.tone);
                if (e.getNumberOfClicks() > 1)
                    ed.showPage (tonePage);
            }
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! ed.proc.isPatchKnown (ed.proc.getCurrentPatch()))
            return;
        const auto p = patch();
        if (drag.thresh)
        {
            const auto a = mapArea();
            const int v = juce::jlimit (1, 127, juce::roundToInt ((a.getBottom() - e.position.y) / a.getHeight() * 127.0f));
            if (v != (int) p[0x10])
                ed.proc.setValue (S5Processor::paramIndex ("p_velThresh"), v);
            repaint();
            return;
        }
        if (drag.row < 0)
            return;
        // New border: the first key of the right zone. It can not swallow a whole zone beyond the next border.
        const int base = drag.row == 0 ? s5::patchKey1 : s5::patchKey2;
        int lo = drag.border, hi = drag.border;
        while (lo > 1 && p[(size_t) (base + lo - 2)] == (uint8_t) drag.left) --lo;
        while (hi < s5::numKeys - 1 && p[(size_t) (base + hi)] == (uint8_t) drag.right) ++hi;
        // lo: leftmost allowed border (left zone keeps one key), hi: rightmost (right zone keeps one key).
        const int nb = juce::jlimit (lo, hi, juce::roundToInt ((e.position.x - mapArea().getX()) / keyW() + firstKey));
        if (nb == drag.border)
            return;
        if (nb > drag.border)
            ed.proc.setKeys (drag.row, drag.border, nb - 1, drag.left);
        else
            ed.proc.setKeys (drag.row, nb, drag.border - 1, drag.right);
        drag.border = nb;
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { drag = {}; }

    struct Drag { bool thresh = false; int row = -1, border = -1, left = -1, right = -1; };
    S5Panel& ed;
    Drag drag;
    Run clicked { -1, -1, -1, -1 };
    std::vector<std::pair<juce::Rectangle<float>, int>> rows;
};

//==============================================================================
// PANEL page: a drawing of the RC-100 remote controller (redrawn, no photo or logo), in the coordinates of a
// 1152 x 639 front view, scaled to fit. Only keys with a known remote code are active; the others are drawn
// dimmed and send nothing. MODE (not on the RC-100) and ARM EXECUTE are editor keys, marked as such.
struct S5Panel::RemoteView : public juce::Component, public juce::TooltipClient
{
    static constexpr float MW = 1152.0f, MH = 639.0f;
    enum { inactive = -1, modeKey = -2, armKey = -3 };
    struct Key { const char* label; const char* sub; float cx, cy, w; int action; bool redLabel; const char* tip; };

    explicit RemoteView (S5Panel& e) : ed (e)
    {
        using P = S5Processor;
        const char* none = "No known remote code for this key on the S-550: drawn only, it sends nothing.";
        keys = {
            { "MODE", "", 113, 62, 66, modeKey, false, "Editor key (not on the RC-100): opens the S-550 mode menu." },
            { "PLAY", "", 113, 130, 66, inactive, false, none }, { "EDIT", "", 197, 130, 66, inactive, false, none },
            { "DISK", "", 280, 130, 66, inactive, false, none }, { "MIDI", "", 364, 130, 66, inactive, false, none },
            { "FUNC", "", 448, 130, 66, inactive, false, none }, { "UTILITY", "", 531, 130, 66, inactive, false, none },
            { "F.1", "", 614, 130, 66, inactive, true, none }, { "F.2", "", 697, 130, 66, inactive, true, none },
            { "F.3", "", 780, 130, 66, inactive, true, none },
            { "MENU", "", 112, 241, 66, P::keyMenu, false, "MENU" }, { "COMMAND", "", 195, 241, 66, P::keyCom, false, "COMMAND" },
            { "SUB MENU", "", 112, 315, 66, P::keySub, false, "SUB MENU" },
            { "EXECUTE", "", 195, 315, 66, P::keyExecute, false, "EXECUTE: confirms what the S-550 screen asks, disk operations included. Press ARM first." },
            { "ARM", "", 195, 389, 66, armKey, true, "Editor key: arms EXECUTE for 5 s, for one press." },
            { "REC", "", 111, 389, 66, inactive, true, none }, { "START/STOP", "", 152, 462, 150, inactive, true, none },
            { "INS", "", 361, 241, 66, inactive, false, none }, { "DEL", "", 444, 241, 66, inactive, false, none },
            { "", "", 403, 315, 150, P::keyUp, false, "Cursor up" },
            { "", "", 360, 389, 66, P::keyLeft, false, "Cursor left" }, { "", "", 443, 389, 66, P::keyRight, false, "Cursor right" },
            { "", "", 401, 462, 150, P::keyDown, false, "Cursor down" },
            { "7", "STU", 611, 241, 66, inactive, false, none }, { "8", "VWX", 694, 241, 66, inactive, false, none },
            { "9", "YZ/", 777, 241, 66, inactive, false, none }, { "4", "JKL", 611, 315, 66, inactive, false, none },
            { "5", "MNO", 694, 315, 66, inactive, false, none }, { "6", "PQR", 777, 315, 66, inactive, false, none },
            { "1", "ABC", 611, 389, 66, inactive, false, none }, { "2", "DEF", 694, 389, 66, inactive, false, none },
            { "3", "GHI", 777, 389, 66, inactive, false, none }, { "0", "-+*", 607, 462, 66, inactive, false, none },
            { "ENTER", "SPACE", 734, 462, 152, inactive, false, none },
            { "DEC", "NO", 944, 463, 66, P::keyDec, false, "DEC / NO" }, { "INC", "YES", 1029, 463, 66, P::keyInc, false, "INC / YES" },
        };
        setRepaintsOnMouseActivity (true);
    }

    juce::AffineTransform toView() const
    {
        const float s = juce::jmin (getWidth() / MW, getHeight() / MH);
        return juce::AffineTransform::scale (s).translated ((getWidth() - MW * s) * 0.5f, (getHeight() - MH * s) * 0.5f);
    }
    juce::Point<float> toModel (juce::Point<float> p) const { return p.transformedBy (toView().inverted()); }
    static juce::Rectangle<float> keyRect (const Key& k) { return { k.cx - k.w * 0.5f, k.cy - 12.0f, k.w, 24.0f }; }
    static constexpr float dialX = 990, dialY = 315, dialR = 90;

    int keyAt (juce::Point<float> m) const
    {
        for (size_t i = 0; i < keys.size(); ++i)
            if (keyRect (keys[i]).expanded (3).contains (m))
                return (int) i;
        return -1;
    }
    bool onDial (juce::Point<float> m) const { return m.getDistanceFrom ({ dialX, dialY }) <= dialR; }

    juce::String getTooltip() override
    {
        const auto m = toModel (getMouseXYRelative().toFloat());
        if (onDial (m))
            return "Alpha dial: drag around it or use the mouse wheel over it (clockwise = INC). At most "
                   + juce::String (S5Processor::maxQueuedPanelSteps) + " steps wait at a time.";
        const int k = keyAt (m);
        return k >= 0 ? juce::String (keys[(size_t) k].tip) : juce::String();
    }

    void paint (juce::Graphics& g) override
    {
        g.addTransform (toView());
        const juce::Colour body (0xff101820), white (0xffe8ecef), red (0xffe06050), blue (0xff3a9fe0);
        g.setColour (body);
        g.fillRoundedRectangle (0, 0, MW, MH, 18.0f);
        g.setColour (juce::Colour (0xff2a333d));
        g.drawRoundedRectangle (1, 1, MW - 2, MH - 2, 18.0f, 2.0f);
        g.fillRect (30.0f, 177.0f, MW - 60.0f, 1.5f);
        for (float x = 40; x < MW - 40; x += 9)   // ribbed strip
        {
            g.setColour (juce::Colour (0xff1c2630));
            g.fillRect (x, 550.0f, 4.0f, 65.0f);
        }
        g.setColour (blue);
        g.setFont (juce::Font (juce::FontOptions (30.0f, juce::Font::bold)));
        g.drawText ("S-550", juce::Rectangle<float> (900, 45, 188, 40), juce::Justification::centredLeft);
        g.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
        g.drawText ("REMOTE", juce::Rectangle<float> (900, 88, 188, 22), juce::Justification::centredLeft);
        g.drawText ("CONTROLLER", juce::Rectangle<float> (900, 110, 188, 22), juce::Justification::centredLeft);

        // MODE: an editor key, in a dashed frame.
        {
            const float dash[] = { 5.0f, 4.0f };
            juce::Path frame;
            frame.addRoundedRectangle (juce::Rectangle<float> (64, 22, 230, 62), 6.0f);
            juce::Path dashed;
            juce::PathStrokeType (1.2f).createDashedStroke (dashed, frame, dash, 2);
            g.setColour (juce::Colour (0xffd0a040));
            g.fillPath (dashed);
            g.setFont (juce::Font (juce::FontOptions (12.0f)));
            g.drawText ("editor key", juce::Rectangle<float> (152, 50, 130, 24), juce::Justification::centredLeft);
        }

        const bool armed = ed.proc.isExecuteArmed();
        for (size_t i = 0; i < keys.size(); ++i)
        {
            const auto& k = keys[i];
            const bool active = k.action != inactive;
            const auto r = keyRect (k);
            const float a = active ? 1.0f : 0.35f;
            const bool down = (int) i == pressedKey, lit = (k.action == armKey && armed);
            juce::Colour face = lit ? juce::Colour (0xffc03030) : juce::Colour (down ? 0xff5a646e : 0xff3a424b);
            if (k.action == S5Processor::keyExecute)
                face = down ? juce::Colour (0xff7a2a2a) : juce::Colour (0xff5a2020);
            g.setColour (juce::Colour (0xff05080b).withAlpha (a));
            g.fillRoundedRectangle (r.translated (0, 2.5f), 3.0f);
            g.setColour (face.withMultipliedAlpha (a));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (juce::Colours::white.withAlpha (0.18f * a));
            g.fillRect (r.reduced (3, 0).withHeight (1.5f).translated (0, 1.5f));
            if (active && isMouseOver() && (int) i == hoverKey)
            {
                g.setColour (white.withAlpha (0.6f));
                g.drawRoundedRectangle (r.expanded (1.5f), 4.0f, 1.0f);
            }
            // Arrows on the cursor keys
            if (k.label[0] == 0)
            {
                juce::Path arrow;
                const float cx = k.cx, cy = k.cy;
                if (k.action == S5Processor::keyUp)    arrow.addTriangle (cx - 8, cy + 5, cx + 8, cy + 5, cx, cy - 6);
                if (k.action == S5Processor::keyDown)  arrow.addTriangle (cx - 8, cy - 5, cx + 8, cy - 5, cx, cy + 6);
                if (k.action == S5Processor::keyLeft)  arrow.addTriangle (cx + 5, cy - 8, cx + 5, cy + 8, cx - 6, cy);
                if (k.action == S5Processor::keyRight) arrow.addTriangle (cx - 5, cy - 8, cx - 5, cy + 8, cx + 6, cy);
                g.setColour (white);
                g.fillPath (arrow);
            }
            const auto lab = juce::Rectangle<float> (r.getX() - 10, r.getY() - 22, r.getWidth() + 20, 18);
            g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
            if (k.sub[0] != 0)
            {
                g.setColour (white.withAlpha (a));
                g.drawText (k.label, lab.withTrimmedLeft (10), juce::Justification::centredLeft);
                g.setColour (red.withAlpha (a));
                g.drawText (k.sub, lab.withTrimmedRight (10), juce::Justification::centredRight);
            }
            else
            {
                g.setColour ((k.redLabel ? red : white).withAlpha (a));
                g.drawText (k.label, lab, juce::Justification::centred);
            }
        }

        // Alpha dial
        g.setColour (white);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText (juce::String::fromUTF8 ("\xce\xb1-DIAL"), juce::Rectangle<float> (dialX - 60, dialY - dialR - 30, 120, 18), juce::Justification::centred);
        g.setColour (juce::Colour (0xff05080b));
        g.fillEllipse (dialX - dialR - 4, dialY - dialR - 1, 2 * dialR + 8, 2 * dialR + 8);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a535c), dialX - 40, dialY - 60, juce::Colour (0xff1d242b), dialX + 60, dialY + 80, true));
        g.fillEllipse (dialX - dialR, dialY - dialR, 2 * dialR, 2 * dialR);
        g.setColour (juce::Colour (0xff6a747e));
        g.drawEllipse (dialX - dialR, dialY - dialR, 2 * dialR, 2 * dialR, 1.5f);
        const float base = std::atan2 (268.0f - dialY, 1010.0f - dialX), dist = std::hypot (1010.0f - dialX, 268.0f - dialY);
        const float da = base + dialAngle;
        const float px = dialX + dist * std::cos (da), py = dialY + dist * std::sin (da);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff181e24), px - 15, py - 15, juce::Colour (0xff3d464f), px + 15, py + 15, false));
        g.fillEllipse (px - 27, py - 27, 54, 54);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int k = keyAt (toModel (e.position));
        const int h = k >= 0 && keys[(size_t) k].action != inactive ? k : -1;
        if (h != hoverKey) { hoverKey = h; repaint(); }
        setMouseCursor (h >= 0 || onDial (toModel (e.position)) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { hoverKey = -1; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        ed.grabKeyboardFocus();
        const auto m = toModel (e.position);
        if (onDial (m))
        {
            draggingDial = true;
            lastDragAngle = std::atan2 (m.y - dialY, m.x - dialX);
            accum = 0.0f;
            return;
        }
        const int k = keyAt (m);
        if (k < 0 || keys[(size_t) k].action == inactive)
            return;
        pressedKey = k;
        repaint();
        const int act = keys[(size_t) k].action;
        if (act == armKey)
            ed.proc.armExecute (! ed.proc.isExecuteArmed());
        else if (act == modeKey)
            ed.proc.pressPanelKey (S5Processor::keyMode);
        else
            ed.proc.pressPanelKey ((S5Processor::PanelKey) act);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! draggingDial)
            return;
        const auto m = toModel (e.position);
        if (m.getDistanceFrom ({ dialX, dialY }) < 12.0f)
            return;   // too near the centre to tell the direction
        const float ang = std::atan2 (m.y - dialY, m.x - dialX);
        float d = ang - lastDragAngle;
        if (d > juce::MathConstants<float>::pi)  d -= juce::MathConstants<float>::twoPi;
        if (d < -juce::MathConstants<float>::pi) d += juce::MathConstants<float>::twoPi;
        lastDragAngle = ang;
        dialAngle += d;
        accum += d;
        const float step = juce::degreesToRadians (24.0f);
        while (std::abs (accum) >= step)
        {
            turn (accum > 0 ? 1 : -1);
            accum -= accum > 0 ? step : -step;
        }
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        draggingDial = false;
        pressedKey = -1;
        repaint();
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        // Trackpad momentum is ignored, so the dial stops when the fingers stop; small deltas add up to a step.
        if (w.isInertial || ! onDial (toModel (e.position)))
            return;
        wheelAccum += w.deltaY;
        const float step = 0.1f;
        while (std::abs (wheelAccum) >= step)
        {
            const int dir = wheelAccum > 0 ? 1 : -1;
            wheelAccum -= dir * step;
            dialAngle += dir * juce::degreesToRadians (24.0f);
            turn (dir);
        }
        repaint();
    }

    // One dial step: clockwise (screen y down, so a positive angle) = INC. Steps beyond the queue cap are dropped.
    void turn (int dir) { ed.proc.pressPanelKey (dir > 0 ? S5Processor::keyInc : S5Processor::keyDec); }

    S5Panel& ed;
    std::vector<Key> keys;
    int pressedKey = -1, hoverKey = -1;
    bool draggingDial = false;
    float dialAngle = 0.0f, lastDragAngle = 0.0f, accum = 0.0f, wheelAccum = 0.0f;
};

//==============================================================================

S5Panel::S5Panel (S5Processor& p) : proc (p)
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
    setWantsKeyboardFocus (true);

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
    for (int i = 0; i < toneButtons; ++i)
    {
        auto& b = patchToneBtn[i];
        b.setColour (juce::TextButton::buttonColourId, phosBg);
        b.setColour (juce::TextButton::buttonOnColourId, phos.withAlpha (0.35f));
        b.setColour (juce::TextButton::textColourOffId, phos);
        b.setColour (juce::TextButton::textColourOnId, phosBright);
        b.onClick = [this, i]
        {
            const int n = (int) shownPatchTones.size();
            if (i == toneButtons - 1 && n > toneButtons)
            {
                juce::PopupMenu m;
                for (int k = toneButtons - 1; k < n; ++k)
                {
                    const int tt = shownPatchTones[(size_t) k];
                    m.addItem (tt + 1, toneLabel (proc, tt), true, tt == proc.getCurrentTone());
                }
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&patchToneBtn[i]),
                                 [this] (int r) { if (r > 0) proc.selectTone (r - 1); });
                return;
            }
            if (i < n)
                proc.selectTone (shownPatchTones[(size_t) i]);
        };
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
    waveView = std::make_unique<WaveView> (*this);
    addChildComponent (*waveView);
    for (auto* b : { &readWaveBtn, &waveZoomBtn })
    {
        b->setColour (juce::TextButton::buttonColourId, phosBg);
        b->setColour (juce::TextButton::textColourOffId, phosBright);
        addChildComponent (b);
    }
    readWaveBtn.onClick = [this] { proc.readToneWave(); };
    const int steps[] = { -10, -1, 1, 10 };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = nudgeBtn[i];
        b.setButtonText (steps[i] < 0 ? juce::String (steps[i]) : "+" + juce::String (steps[i]));
        b.setColour (juce::TextButton::buttonColourId, phosBg);
        b.setColour (juce::TextButton::textColourOffId, phosBright);
        b.onClick = [this, d = steps[i]] { waveView->nudge (d); };
        addChildComponent (b);
    }
    restorePointsBtn.setColour (juce::TextButton::buttonColourId, phosBg);
    restorePointsBtn.setColour (juce::TextButton::textColourOffId, phosBright);
    restorePointsBtn.onClick = [this] { waveView->restore(); };
    {
        remoteView = std::make_unique<RemoteView> (*this);
        keymapView = std::make_unique<KeymapView> (*this);
        addChildComponent (*keymapView);
        addChildComponent (*remoteView);
        panelHint.setFont (mono (13.0f));
        panelHint.setColour (juce::Label::textColourId, phos);
        panelHint.setJustificationType (juce::Justification::topLeft);
        panelHint.setText ("Keys sent over MIDI: watch the S-550 monitor. Dimmed keys have no known remote code. Keyboard: arrows, + and -. "
                           "EXECUTE needs ARM first (5 s, one press). Changes stay on the unit: press GET to bring them in.",
                           juce::dontSendNotification);
        addChildComponent (panelHint);
    }
    addChildComponent (restorePointsBtn);
    waveZoomBtn.onClick = [this]
    {
        waveView->zoomLoop = ! waveView->zoomLoop;
        waveZoomBtn.setButtonText (waveView->zoomLoop ? "ZOOM: ALL" : "ZOOM: LOOP");
        waveView->repaint();
    };

    setSize (W, H);
    proc.addChangeListener (this);
    showPage (tonePage);
    refresh();
    startTimerHz (15);
}

S5Panel::~S5Panel()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

S5Panel::Field* S5Panel::addField (const juce::String& id, const juce::String& label, int pg)
{
    const int idx = S5Processor::paramIndex (id);
    jassert (idx >= 0);
    auto* f = fields.add (new Field (proc, idx, label));
    addChildComponent (f);
    pageFields[pg].push_back (f);
    return f;
}

void S5Panel::layoutGrid (const std::vector<Field*>& fs, juce::Rectangle<int> area, int cols, int rowH)
{
    const int colW = area.getWidth() / cols;
    for (size_t i = 0; i < fs.size(); ++i)
        fs[i]->setBounds (area.getX() + (int) (i % (size_t) cols) * colW + 2, area.getY() + (int) (i / (size_t) cols) * rowH,
                          colW - 14, rowH - 2);
}

void S5Panel::showPage (int pg)
{
    page = pg;
    for (int i = 0; i < numPages; ++i)
        for (auto* f : pageFields[i])
            f->setVisible (i == pg);
    toneSel.setVisible (pg == tonePage);
    toneNameEd.setVisible (pg == tonePage);
    pointsLabel.setVisible (pg == tonePage);
    patchTonesLabel.setVisible (pg == tonePage);
    for (int i = 0; i < toneButtons; ++i)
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
    waveView->setVisible (pg == wavePage);
    readWaveBtn.setVisible (pg == wavePage);
    for (auto& b : nudgeBtn)
        b.setVisible (pg == wavePage);
    restorePointsBtn.setVisible (pg == wavePage);
    remoteView->setVisible (pg == panelPage);
    keymapView->setVisible (pg == keymapPage);
    panelHint.setVisible (pg == panelPage);
    if (pg == panelPage)
        grabKeyboardFocus();
    waveZoomBtn.setVisible (pg == wavePage);
    resized();
    repaint();
}

void S5Panel::resized()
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
        pointsLabel.setBounds (b1.removeFromTop (80));
        patchTonesLabel.setBounds (b1.removeFromTop (16));
        {
            // Up to 12 tones, 4 per row; rows only as many as needed.
            const int n = juce::jmax (1, (int) shownPatchTones.size()), rowsNeeded = juce::jmin (3, (n + 3) / 4);
            for (int rr = 0; rr < 3; ++rr)
            {
                auto row = rr < rowsNeeded ? b1.removeFromTop (22) : juce::Rectangle<int>();
                if (rr < rowsNeeded) b1.removeFromTop (2);
                const int w = (row.getWidth() - 3 * 4) / 4;
                for (int c = 0; c < 4; ++c)
                {
                    patchToneBtn[rr * 4 + c].setBounds (row.removeFromLeft (w));
                    row.removeFromLeft (4);
                }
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
    {
        auto w = inner;
        auto bar = w.removeFromTop (28);
        readWaveBtn.setBounds (bar.removeFromLeft (130));
        bar.removeFromLeft (8);
        waveZoomBtn.setBounds (bar.removeFromLeft (130));
        bar.removeFromLeft (30);
        for (auto& b : nudgeBtn)
        {
            b.setBounds (bar.removeFromLeft (50));
            bar.removeFromLeft (4);
        }
        bar.removeFromLeft (20);
        restorePointsBtn.setBounds (bar.removeFromLeft (170));
        w.removeFromTop (8);
        waveView->setBounds (w);
    }
    {
        // PANEL page: the RC-100 drawing, keeping its proportions; one line of help below.
        auto a = inner;
        panelHint.setBounds (a.removeFromBottom (34));
        remoteView->setBounds (a);
    }
    keymapView->setBounds (inner);
}

void S5Panel::paint (juce::Graphics& g)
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
    const auto pageName = juce::StringArray { "Tone PRM", "Patch PRM", "PLAY", "Library", "MIDI monitor", "Wave", "Panel", "Keymap" }[page];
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
    int tx = tabArea.getX();
    g.setFont (mono (13.0f, true));
    for (int i : tabOrder)
    {
        const int w = 30 + tabNames[i].length() * 9;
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
        g.drawText (tabNames[i], r, juce::Justification::centred);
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

void S5Panel::mouseDown (const juce::MouseEvent& e)
{
    if (! tabArea.contains (e.getPosition()))
        return;
    int tx = tabArea.getX();
    for (int i : tabOrder)
    {
        const int w = 30 + tabNames[i].length() * 9;
        if (e.x >= tx && e.x < tx + w)
        {
            showPage (i);
            return;
        }
        tx += w + 6;
    }
}

void S5Panel::refresh()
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
        << "Samples counted inside the wave bank.\nWAVE page: READ WAVE shows the samples.";
    pointsLabel.setText (txt, juce::dontSendNotification);
    const auto oldCount = shownPatchTones.size();
    shownPatchTones = proc.patchTones (p);
    patchTonesLabel.setText ("TONES OF PATCH " + juce::String (s5::patchName (p)) + " (" + juce::String ((int) shownPatchTones.size()) + ")",
                             juce::dontSendNotification);
    if (shownPatchTones.size() != oldCount)
        resized();
    for (int i = 0; i < toneButtons; ++i)
    {
        auto& b = patchToneBtn[i];
        const int n = (int) shownPatchTones.size();
        const bool has = i < n;
        b.setVisible (page == tonePage && has);
        if (i == toneButtons - 1 && n > toneButtons)
        {
            bool curInMore = false;
            for (int k = toneButtons - 1; k < n; ++k)
                curInMore = curInMore || shownPatchTones[(size_t) k] == t;
            b.setButtonText ("+" + juce::String (n - toneButtons + 1) + " more  v");
            b.setToggleState (curInMore, juce::dontSendNotification);
        }
        else if (has)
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
    keymapView->repaint();
    library->repaint();
    multiView->repaint();
}

bool S5Panel::keyPressed (const juce::KeyPress& k)
{
    if (page != panelPage)
        return false;
    if (k == juce::KeyPress::leftKey)  { proc.pressPanelKey (S5Processor::keyLeft);  return true; }
    if (k == juce::KeyPress::rightKey) { proc.pressPanelKey (S5Processor::keyRight); return true; }
    if (k == juce::KeyPress::upKey)    { proc.pressPanelKey (S5Processor::keyUp);    return true; }
    if (k == juce::KeyPress::downKey)  { proc.pressPanelKey (S5Processor::keyDown);  return true; }
    if (k.getTextCharacter() == '+' || k.getTextCharacter() == '=') { proc.pressPanelKey (S5Processor::keyInc); return true; }
    if (k.getTextCharacter() == '-') { proc.pressPanelKey (S5Processor::keyDec); return true; }
    return false;
}

void S5Panel::changeListenerCallback (juce::ChangeBroadcaster*) { refresh(); }

void S5Panel::timerCallback()
{
    if (page == panelPage && remoteArmed != proc.isExecuteArmed())
    {
        remoteArmed = proc.isExecuteArmed();
        remoteView->repaint();
    }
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
    if (page == wavePage && proc.getWaveRevision() != lastWaveRevision)
    {
        lastWaveRevision = proc.getWaveRevision();
        waveView->repaint();
    }
    if (proc.getRevision() != lastRevision)
    {
        lastRevision = proc.getRevision();
        refresh();
    }
    else
        repaint (0, 0, W, 80);
}

void S5Panel::chooseTone()
{
    juce::PopupMenu m, b1, b2;
    for (int n = 0; n < s5::numTones; ++n)
        (n < 32 ? b1 : b2).addItem (n + 1, toneLabel (proc, n), true, n == proc.getCurrentTone());
    m.addSubMenu ("Block I", b1);
    m.addSubMenu ("Block II", b2);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&toneSel), [this] (int r) { if (r > 0) proc.selectTone (r - 1); });
}

void S5Panel::choosePatch()
{
    juce::PopupMenu m;
    for (int n = 0; n < s5::numPatches; ++n)
        m.addItem (n + 1, patchLabel (proc, n), true, n == proc.getCurrentPatch());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&patchSel), [this] (int r) { if (r > 0) proc.selectPatch (r - 1); });
}

void S5Panel::chooseBrush()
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

void S5Panel::showSetup()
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

void S5Panel::loadFile()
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

void S5Panel::saveFile (int what)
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

//==============================================================================

S5Editor::S5Editor (S5Processor& p) : AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio ((double) W / (double) H);
        c->setSizeLimits (W / 2, H / 2, W * 2, H * 2);
    }
    const int w = juce::jlimit (W / 2, W * 2, proc.getEditorWidth());
    setSize (w, juce::roundToInt ((double) w * H / W));
}

void S5Editor::resized()
{
    const float k = (float) getWidth() / (float) W;
    panel.setTransform (juce::AffineTransform::scale (k));
    proc.setEditorWidth (getWidth());
}
