#include "PluginEditor.h"

namespace
{
namespace col
{
const juce::Colour bg { 0xff1d1e21 }, sec { 0xff25262a }, line { 0xff43454b }, text { 0xffecece8 }, dim { 0xff9a9ca3 },
    lcdBg { 0xff16200a }, lcd { 0xffc7e85a }, lcdDim { 0xff55652a }, pri { 0xffe8a23a }, secL { 0xff57a8e0 }, mod { 0xffb98be6 },
    front1 { 0xff34353a }, front2 { 0xff232427 }, orange { 0xffe8a23a }, red { 0xffff3b22 }, green { 0xff3cff5a };
}

juce::String sansName()
{
   #if JUCE_MAC
    return "Helvetica Neue";
   #else
    return juce::Font::getDefaultSansSerifFontName();
   #endif
}
juce::Font font (float h, bool bold = true) { return juce::Font (juce::FontOptions (sansName(), h, bold ? juce::Font::bold : juce::Font::plain)); }
juce::Font mono (float h, bool bold = true)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, bold ? juce::Font::bold : juce::Font::plain));
}

void drawLcdBox (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& s, bool dimmed, juce::Justification j = juce::Justification::centred)
{
    g.setColour (col::lcdBg);
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r, 2.0f, 1.0f);
    g.setColour (dimmed ? col::lcdDim : col::lcd);
    g.setFont (mono (13.5f));
    g.drawText (s, r.reduced (5, 0), j, true);
}

//==============================================================================
// A value of the preset: an LCD box with its label. Drag or wheel to change it, click a list for
// its menu, double click for the default.
class ValueBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    ValueBox (PrProcessor& p, const juce::String& id, juce::String l, juce::Colour c = col::lcd)
        : proc (p), idx (PrProcessor::paramIndex (id)), label (std::move (l)), accent (c)
    {
        jassert (idx >= 0);
        if (idx >= 0)
            setTooltip (pr::params()[(size_t) idx].label);
    }

    void refresh()
    {
        const int v = proc.getValue (idx);
        if (v != last) { last = v; repaint(); }
    }
    void setDimmedWhenZero (bool b) { dimZero = b; }
    void setDimmedBy (ValueBox* other) { dimWith = other; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        if (label.isNotEmpty())
        {
            g.setColour (col::dim);
            g.setFont (font (9.5f));
            g.drawText (label.toUpperCase(), r.removeFromTop (13), juce::Justification::centred);
        }
        const int v = proc.getValue (idx);
        const bool dimmed = (dimZero && v == 0) || (dimWith != nullptr && proc.getValue (dimWith->idx) == 0);
        drawLcdBox (g, r.withSizeKeepingCentre (r.getWidth(), juce::jmin (24.0f, r.getHeight())), proc.valueText (idx, v), dimmed,
                    isList() ? juce::Justification::centredLeft : juce::Justification::centred);
    }

    bool isList() const
    {
        const auto f = pr::params()[(size_t) idx].fmt;
        return f == pr::Fmt::list || f == pr::Fmt::instrument;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto& d = pr::params()[(size_t) idx];
        dragStart = proc.getValue (idx);
        dragY = e.position.y;
        if (d.fmt == pr::Fmt::onoff)
            proc.setValue (idx, dragStart != 0 ? 0 : 1);
        else if (isList())
            showMenu();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto& d = pr::params()[(size_t) idx];
        if (isList() || d.fmt == pr::Fmt::onoff)
            return;
        const float range = (float) (d.max - d.min);
        const float px = e.mods.isShiftDown() ? 800.0f : 220.0f;
        proc.setValue (idx, dragStart + juce::roundToInt ((dragY - e.position.y) / px * juce::jmax (range, 24.0f)));
    }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (! isList())
            proc.setValue (idx, pr::params()[(size_t) idx].def);
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        if (std::abs (w.deltaY) > 0.0f)
            proc.setValue (idx, proc.getValue (idx) + (w.deltaY > 0 ? 1 : -1));
    }

private:
    void showMenu()
    {
        const auto& d = pr::params()[(size_t) idx];
        juce::PopupMenu m;
        const int cur = proc.getValue (idx);
        if (d.fmt == pr::Fmt::instrument)
        {
            // The 125 instruments in groups, as in the manual.
            struct Group { const char* name; int from, to; };
            const Group groups[] = { { "Pianos, strings, voices", 1, 11 }, { "Winds and brass", 12, 29 }, { "Guitars and basses", 30, 43 },
                                     { "Synths, organ, mallets", 44, 50 }, { "Percussion", 51, 69 }, { "Harmonic waveforms", 70, 91 },
                                     { "Single cycle", 92, 112 }, { "Multi cycle", 113, 125 } };
            m.addItem (1, "None", true, cur == 0);
            for (const auto& gr : groups)
            {
                juce::PopupMenu sub;
                for (int v = gr.from; v <= gr.to; ++v)
                    sub.addItem (v + 1, pr::text (d, v), true, v == cur);
                m.addSubMenu (gr.name, sub, true, nullptr, cur >= gr.from && cur <= gr.to);
            }
        }
        else
            for (int v = d.min; v <= d.max; ++v)
                m.addItem (v - d.min + 1, pr::text (d, v), true, v == cur);
        juce::Component::SafePointer<ValueBox> safe (this);
        const int base = d.fmt == pr::Fmt::instrument ? 0 : d.min;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, base] (int r)
        {
            if (safe != nullptr && r > 0)
                safe->proc.setValue (safe->idx, base + r - 1);
        });
    }

    PrProcessor& proc;
    int idx;
    juce::String label;
    juce::Colour accent;
    int last = -99999, dragStart = 0;
    float dragY = 0;
    bool dimZero = false;
    ValueBox* dimWith = nullptr;
};

// An on/off switch drawn as a lit tag.
class Toggle : public juce::Component
{
public:
    Toggle (PrProcessor& p, const juce::String& id, juce::String l) : proc (p), idx (PrProcessor::paramIndex (id)), label (std::move (l)) {}
    void refresh() { const int v = proc.getValue (idx); if (v != last) { last = v; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        const bool on = proc.getValue (idx) != 0;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (on ? col::lcd : juce::Colour (0xff151618));
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (on ? col::lcd : juce::Colour (0xff3a3b40));
        g.drawRoundedRectangle (r, 2.0f, 1.0f);
        g.setColour (on ? col::lcdBg : juce::Colour (0xff888888));
        g.setFont (font (10.0f));
        g.drawText (label, r, juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent&) override { proc.setValue (idx, proc.getValue (idx) != 0 ? 0 : 1); }

private:
    PrProcessor& proc;
    int idx;
    juce::String label;
    int last = -1;
};

// An envelope drawn from its values (attack, hold, decay, sustain, release; delay optional).
class EnvGraph : public juce::Component
{
public:
    EnvGraph (PrProcessor& p, juce::String prefix, juce::Colour c, bool withDelay) : proc (p), pre (std::move (prefix)), colour (c), delay (withDelay) {}
    void refresh()
    {
        int h = 0;
        for (auto* s : { "attack", "hold", "decay", "sustain", "release" })
            h = h * 131 + get (s);
        if (delay) h = h * 131 + proc.getValue (PrProcessor::paramIndex (pre + "delay"));
        if (h != last) { last = h; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff111508));
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r, 2.0f, 1.0f);
        const float W = r.getWidth(), H = r.getHeight(), base = H - 6, top = 6;
        const float dl = delay ? proc.getValue (PrProcessor::paramIndex (pre + "delay")) / 127.0f * W * 0.12f : 0.0f;
        const float a = get ("attack") / 99.0f * W * 0.22f, h = get ("hold") / 99.0f * W * 0.12f, d = get ("decay") / 99.0f * W * 0.22f;
        const float rl = get ("release") / 99.0f * W * 0.2f;
        const float s = base - (base - top) * get ("sustain") / 99.0f;
        float x = 6;
        juce::Path p;
        p.startNewSubPath (x, base);
        x += dl; p.lineTo (x, base);
        x += a; p.lineTo (x, top);
        x += h; p.lineTo (x, top);
        x += d; p.lineTo (x, s);
        const float sx = W - 10 - rl;
        p.lineTo (juce::jmax (x, sx), s);
        p.lineTo (juce::jmax (x, sx) + rl, base);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }

private:
    int get (const char* s) const { return proc.getValue (PrProcessor::paramIndex (pre + s)); }
    PrProcessor& proc;
    juce::String pre;
    juce::Colour colour;
    bool delay;
    int last = -1;
};

// The key ranges of the preset and of the two layers over a keyboard, with the crossfade zone.
class KeyRanges : public juce::Component
{
public:
    explicit KeyRanges (PrProcessor& p) : proc (p) {}
    void refresh()
    {
        int h = 0;
        for (auto* s : { "key_lo", "key_hi", "pri_key_lo", "pri_key_hi", "sec_key_lo", "sec_key_hi" })
            h = h * 131 + proc.getValue (PrProcessor::paramIndex (s));
        if (h != last) { last = h; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const auto bar = [&] (const char* lo, const char* hi, float y, juce::Colour c, const juce::String& name)
        {
            const int l = proc.getValue (PrProcessor::paramIndex (lo)), h = proc.getValue (PrProcessor::paramIndex (hi));
            const float x0 = r.getX() + r.getWidth() * l / 128.0f, x1 = r.getX() + r.getWidth() * (h + 1) / 128.0f;
            g.setColour (c);
            g.fillRoundedRectangle (x0, y, juce::jmax (4.0f, x1 - x0), 14.0f, 2.0f);
            g.setColour (juce::Colour (0xff111111));
            g.setFont (font (9.5f));
            g.drawText (name + "  " + pr::noteName (l) + " > " + pr::noteName (h), juce::Rectangle<float> (x0 + 5, y, 300, 14), juce::Justification::centredLeft);
        };
        bar ("key_lo", "key_hi", 0, juce::Colour (0xffcfcfca), "PRESET");
        bar ("pri_key_lo", "pri_key_hi", 18, col::pri, "PRI");
        bar ("sec_key_lo", "sec_key_hi", 36, col::secL, "SEC");
        // keyboard C-2..G8
        const float ky = 56, kh = r.getHeight() - ky;
        g.setColour (juce::Colour (0xffdddddd));
        g.fillRect (r.getX(), ky, r.getWidth(), kh);
        const float kw = r.getWidth() / 128.0f;
        for (int k = 0; k < 128; ++k)
        {
            const int n = k % 12;
            const bool black = n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
            if (black)
            {
                g.setColour (juce::Colour (0xff222222));
                g.fillRect (r.getX() + k * kw, ky, kw, kh * 0.6f);
            }
            else if (n == 0)
            {
                g.setColour (juce::Colour (0xff777777));
                g.fillRect (r.getX() + k * kw, ky, 1.0f, kh);
                g.setFont (font (8.0f, false));
                g.drawText ("C" + juce::String (k / 12 - 2), juce::Rectangle<float> (r.getX() + k * kw + 2, ky + kh - 11, 30, 10), juce::Justification::left);
            }
        }
    }

private:
    PrProcessor& proc;
    int last = -1;
};

//==============================================================================

class ActionButton : public juce::Component
{
public:
    enum Style { normal, go, warn };
    ActionButton (juce::String t, Style s, std::function<void()> f) : text (std::move (t)), style (s), action (std::move (f)) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const juce::Colour fill = style == go ? juce::Colour (0xff2c3a14) : style == warn ? juce::Colour (0xff3e2a10) : juce::Colour (0xff2c2d31);
        const juce::Colour edge = style == go ? juce::Colour (0xff6d8f25) : style == warn ? juce::Colour (0xffa3701f) : juce::Colour (0xff45474d);
        const juce::Colour txt = style == go ? juce::Colour (0xffd6f07a) : style == warn ? juce::Colour (0xffffcb73) : juce::Colour (0xffe8e8e4);
        g.setColour (down ? fill.brighter (0.3f) : fill);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        g.setColour (txt);
        g.setFont (font (11.0f));
        g.drawText (text, r, juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        down = false;
        repaint();
        if (getLocalBounds().contains (e.getPosition()) && action)
            action();
    }

private:
    juce::String text;
    Style style;
    std::function<void()> action;
    bool down = false;
};

struct Section { juce::Rectangle<int> r; juce::String title; juce::Colour accent; };

//==============================================================================
// The library: the 384 locations of the unit (RAM from the last backup, ROM once read) and the
// presets of a file. Double click: on the unit it selects the preset and reads it; from a file it
// loads it into the editor and sends it.
class Library : public juce::Component, private juce::ListBoxModel
{
public:
    explicit Library (PrProcessor& p) : proc (p)
    {
        list.setModel (this);
        list.setRowHeight (19);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff1a1b1e));
        list.setColour (juce::ListBox::outlineColourId, col::line);
        list.setOutlineThickness (1);
        addAndMakeVisible (list);
    }
    void setTab (int t) { tab = t; list.updateContent(); list.repaint(); repaint(); }
    void refresh()
    {
        if (proc.getLibraryRevision() != rev || proc.getPresetNumber() != shown)
        {
            rev = proc.getLibraryRevision();
            shown = proc.getPresetNumber();
            list.updateContent();
            list.repaint();
            repaint();
        }
    }
    void resized() override { list.setBounds (getLocalBounds().withTrimmedTop (28).withTrimmedBottom (30)); }
    void paint (juce::Graphics& g) override
    {
        const char* names[] = { "RAM 000-255", "ROM 256-383", "FILE" };
        for (int i = 0; i < 3; ++i)
        {
            auto r = tabRect (i).toFloat();
            g.setColour (i == tab ? juce::Colour (0xff2c3a14) : juce::Colour (0xff151618));
            g.fillRoundedRectangle (r, 2.0f);
            g.setColour (i == tab ? juce::Colour (0xff6d8f25) : juce::Colour (0xff3a3b40));
            g.drawRoundedRectangle (r, 2.0f, 1.0f);
            g.setColour (i == tab ? juce::Colour (0xffd6f07a) : juce::Colour (0xff999999));
            g.setFont (font (9.5f));
            g.drawText (names[i], r, juce::Justification::centred);
        }
        g.setColour (col::dim);
        g.setFont (font (10.0f, false));
        juce::String note = tab == 2 ? (proc.getFileLibrarySource().isEmpty() ? "LOAD a bank .syx to see it here" : proc.getFileLibrarySource())
                                     : (proc.getUnitLibrarySource().isEmpty() ? "BACKUP RAM / READ ROM fill this list" : "From " + proc.getUnitLibrarySource());
        g.drawFittedText (note + "\nDouble click: select and read (unit) / load and send (file)", getLocalBounds().removeFromBottom (28), juce::Justification::centredLeft, 2);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 3; ++i)
            if (tabRect (i).contains (e.getPosition()))
                setTab (i);
    }

private:
    juce::Rectangle<int> tabRect (int i) const { return { i * 88, 0, 84, 22 }; }
    int getNumRows() override
    {
        if (tab == 2) return (int) proc.getFileLibrary().size();
        return tab == 0 ? pr::numRam : pr::numPresets - pr::numRam;
    }
    int number (int row) const { return tab == 1 ? row + pr::numRam : row; }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        juce::String num, name;
        bool cur = false;
        if (tab == 2)
        {
            if (row >= (int) proc.getFileLibrary().size()) return;
            num = pr::presetLabel (row);
            name = pr::trimmed (pr::presetName (proc.getFileLibrary()[(size_t) row]));
        }
        else
        {
            const int n = number (row);
            const auto& e = proc.getUnitLibrary()[(size_t) n];
            num = pr::presetLabel (n);
            name = e.valid ? juce::String (pr::trimmed (pr::presetName (e.preset))) : juce::String ("-");
            cur = n == proc.getPresetNumber();
        }
        if (selected || cur)
        {
            g.setColour (cur ? juce::Colour (0xff2c3a14) : juce::Colour (0xff2a2c30));
            g.fillRect (0, 0, w, h);
        }
        g.setFont (mono (13.0f, false));
        g.setColour (tab == 0 ? col::lcd : col::dim);
        g.drawText (num, 6, 0, 36, h, juce::Justification::centredLeft);
        g.setColour (cur ? juce::Colour (0xffe9ffa4) : col::text);
        g.drawText (name, 46, 0, w - 50, h, juce::Justification::centredLeft);
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
    {
        if (tab == 2)
            proc.auditionFilePreset (row);
        else
            proc.selectPreset (number (row));
    }

    PrProcessor& proc;
    juce::ListBox list;
    int tab = 0, rev = -1, shown = -2;
};

class Monitor : public juce::Component, private juce::Timer
{
public:
    explicit Monitor (PrProcessor& p) : proc (p)
    {
        text.setMultiLine (true);
        text.setReadOnly (true);
        text.setFont (mono (12.0f, false));
        text.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff101113));
        text.setColour (juce::TextEditor::textColourId, col::lcd);
        addAndMakeVisible (text);
        startTimerHz (4);
    }
    void resized() override { text.setBounds (getLocalBounds().reduced (10).withTrimmedTop (24)); }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xf0141517));
        g.setColour (col::text);
        g.setFont (font (12.0f));
        g.drawText ("MIDI MONITOR  (click here to close)", getLocalBounds().reduced (10).removeFromTop (20), juce::Justification::centredLeft);
    }
    void mouseDown (const juce::MouseEvent&) override { setVisible (false); }

private:
    void timerCallback() override
    {
        if (! isVisible()) return;
        const auto lines = proc.getMonitor();
        if (lines.size() != shown)
        {
            shown = lines.size();
            text.setText (lines.joinIntoString ("\n"), false);
            text.moveCaretToEnd();
        }
    }
    PrProcessor& proc;
    juce::TextEditor text;
    int shown = -1;
};

// The channel whose preset the panel edits (the unit's basic channel, as on its front panel).
class ChannelBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ChannelBox (PrProcessor& p) : proc (p) { setTooltip ("The MIDI channel whose preset the panel edits (the Proteus basic channel)"); }
    void refresh() { if (proc.getEditChannel() != last) { last = proc.getEditChannel(); repaint(); } }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (col::dim);
        g.setFont (font (9.5f));
        g.drawText ("EDIT CHANNEL", r.removeFromTop (13), juce::Justification::centred);
        drawLcdBox (g, r.withSizeKeepingCentre (r.getWidth(), juce::jmin (24.0f, r.getHeight())), "CH " + juce::String (proc.getEditChannel() + 1).paddedLeft ('0', 2), false);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        juce::PopupMenu m;
        const auto& mix = proc.getMix();
        for (int i = 0; i < 16; ++i)
        {
            juce::String t = "Channel " + juce::String (i + 1);
            if (proc.isMixKnown())
                t << "   " << pr::presetLabel (mix[(size_t) i].preset) << " " << presetName (mix[(size_t) i].preset);
            m.addItem (i + 1, t, true, i == proc.getEditChannel());
        }
        juce::Component::SafePointer<ChannelBox> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
        {
            if (safe != nullptr && r > 0)
                safe->proc.setEditChannel (r - 1);
        });
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        if (std::abs (w.deltaY) > 0.0f)
            proc.setEditChannel (juce::jlimit (0, 15, proc.getEditChannel() + (w.deltaY > 0 ? 1 : -1)));
    }
    juce::String presetName (int n) const
    {
        const auto& lib = proc.getUnitLibrary();
        return (n >= 0 && n < pr::numPresets && lib[(size_t) n].valid) ? juce::String (pr::trimmed (pr::presetName (lib[(size_t) n].preset))) : juce::String();
    }

private:
    PrProcessor& proc;
    int last = -1;
};

// MIX: the 16 channels of the unit, as in its Master menu. Click the ON and PROG CHG boxes, drag or
// wheel the numbers, click PRESET or OUTPUT for a menu, click EDIT to edit that channel's preset.
class MixPage : public juce::Component, private juce::Timer
{
public:
    explicit MixPage (PrProcessor& p) : proc (p) { startTimerHz (10); }

    std::function<void()> onClose;

    void visibilityChanged() override
    {
        if (isVisible() && ! proc.isMixKnown() && proc.isOutputOpen())
            proc.requestMix();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        auto r = getLocalBounds().reduced (12, 6);
        g.setColour (col::sec);
        g.fillRoundedRectangle (r.toFloat(), 4.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (r.toFloat(), 4.0f, 1.0f);
        g.setColour (juce::Colours::white);
        g.setFont (font (13.0f));
        g.drawText ("MIX  16 CHANNELS", 34, 14, 300, 22, juce::Justification::centredLeft);
        g.setColour (col::dim);
        g.setFont (font (10.5f, false));
        g.drawText ("Channels play separately only with MIDI MODE = Multi (Master menu). Changes go to the unit at once.",
                    300, 14, 760, 22, juce::Justification::centredLeft);
        drawButton (g, readRect, "READ MIX");
        drawButton (g, closeRect, "CLOSE");

        g.setFont (font (9.5f));
        const char* heads[] = { "CH", "EDIT", "ON", "PRESET", "VOLUME", "PAN", "OUTPUT", "PROG CHG" };
        for (int c = 0; c < 8; ++c)
            g.drawText (heads[c], colRect (c, -1), juce::Justification::centred);

        const auto& mix = proc.getMix();
        const bool known = proc.isMixKnown();
        const int edit = proc.getEditChannel();
        for (int row = 0; row < 16; ++row)
        {
            const auto& m = mix[(size_t) row];
            if (row == edit)
            {
                g.setColour (col::lcd.withAlpha (0.07f));
                g.fillRect (juce::Rectangle<int> (24, rowY (row) - 2, getWidth() - 48, rowH));
            }
            g.setColour (col::text);
            g.setFont (font (14.0f));
            g.drawText (juce::String (row + 1), colRect (0, row), juce::Justification::centred);
            auto pill = colRect (1, row).toFloat().reduced (4, 4);
            g.setColour (row == edit ? col::lcd : col::line);
            g.drawRoundedRectangle (pill, 3.0f, 1.0f);
            if (row == edit) { g.setColour (col::lcd.withAlpha (0.25f)); g.fillRoundedRectangle (pill, 3.0f); }
            g.setColour (row == edit ? col::lcd : col::dim);
            g.setFont (font (10.0f));
            g.drawText ("EDIT", pill, juce::Justification::centred);
            if (! known)
                continue;
            drawLcdBox (g, colRect (2, row).toFloat().reduced (2, 4), m.enable ? "On" : "Off", m.enable == 0);
            const auto& lib = proc.getUnitLibrary();
            juce::String name = (m.preset >= 0 && m.preset < pr::numPresets && lib[(size_t) m.preset].valid)
                                  ? juce::String (pr::trimmed (pr::presetName (lib[(size_t) m.preset].preset))) : juce::String();
            drawLcdBox (g, colRect (3, row).toFloat().reduced (2, 4), juce::String (pr::presetLabel (m.preset)) + "  " + name, m.enable == 0, juce::Justification::centredLeft);
            drawLcdBox (g, colRect (4, row).toFloat().reduced (2, 4), juce::String (m.volume), m.enable == 0);
            drawLcdBox (g, colRect (5, row).toFloat().reduced (2, 4), m.pan == 0 ? "0" : (m.pan > 0 ? "R" + juce::String (m.pan) : "L" + juce::String (-m.pan)), m.enable == 0);
            drawLcdBox (g, colRect (6, row).toFloat().reduced (2, 4), pr::channelOutputs()[(size_t) juce::jlimit (0, 3, m.out)], m.enable == 0, juce::Justification::centredLeft);
            drawLcdBox (g, colRect (7, row).toFloat().reduced (2, 4), m.program ? "On" : "Off", m.enable == 0);
        }
        if (! known)
        {
            g.setColour (col::dim);
            g.setFont (font (13.0f, false));
            g.drawText (proc.isOutputOpen() ? "READ MIX reads the 16 channels from the Proteus" : "No MIDI output: choose the Proteus port in SETUP",
                        getLocalBounds().withTrimmedTop (60), juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto pos = e.getPosition();
        if (readRect.contains (pos)) { proc.requestMix(); return; }
        if (closeRect.contains (pos)) { if (onClose) onClose(); return; }
        int row = -1, c = -1;
        hit (pos, row, c);
        if (row < 0)
            return;
        if (c == 1) { proc.setEditChannel (row); if (onClose) onClose(); return; }
        if (! proc.isMixKnown())
            return;
        const auto& m = proc.getMix()[(size_t) row];
        dragRow = row; dragCol = c; dragY = (float) pos.y;
        dragStart = c == 4 ? m.volume : (c == 5 ? m.pan : 0);
        if (c == 2) proc.setMixValue (row, PrProcessor::MixField::enable, m.enable ? 0 : 1);
        else if (c == 7) proc.setMixValue (row, PrProcessor::MixField::program, m.program ? 0 : 1);
        else if (c == 3) presetMenu (row);
        else if (c == 6)
        {
            juce::PopupMenu menu;
            for (int i = 0; i < 4; ++i)
                menu.addItem (i + 1, pr::channelOutputs()[(size_t) i], true, i == m.out);
            juce::Component::SafePointer<MixPage> safe (this);
            menu.showMenuAsync ({}, [safe, row] (int r) { if (safe != nullptr && r > 0) safe->proc.setMixValue (row, PrProcessor::MixField::out, r - 1); });
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragRow < 0 || (dragCol != 4 && dragCol != 5))
            return;
        const float dy = dragY - e.position.y;
        if (dragCol == 4)
            proc.setMixValue (dragRow, PrProcessor::MixField::volume, dragStart + juce::roundToInt (dy / 2.0f));
        else
            proc.setMixValue (dragRow, PrProcessor::MixField::pan, dragStart + juce::roundToInt (dy / 12.0f));
    }
    void mouseUp (const juce::MouseEvent&) override { dragRow = -1; }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        int row = -1, c = -1;
        hit (e.getPosition(), row, c);
        if (row < 0 || ! proc.isMixKnown() || std::abs (w.deltaY) <= 0.0f)
            return;
        const int d = w.deltaY > 0 ? 1 : -1;
        const auto& m = proc.getMix()[(size_t) row];
        if (c == 4) proc.setMixValue (row, PrProcessor::MixField::volume, m.volume + d);
        else if (c == 5) proc.setMixValue (row, PrProcessor::MixField::pan, m.pan + d);
        else if (c == 3) proc.setMixValue (row, PrProcessor::MixField::preset, juce::jlimit (0, pr::numPresets - 1, m.preset + d));
    }

private:
    static constexpr int rowH = 44, top = 70;
    static int rowY (int row) { return top + row * rowH; }
    juce::Rectangle<int> colRect (int c, int row) const
    {
        static const int xs[] = { 30, 100, 190, 290, 760, 880, 1000, 1180 };
        static const int ws[] = { 60, 80, 80, 450, 100, 100, 160, 100 };
        if (row < 0)
            return { xs[c], top - 20, ws[c], 16 };
        return { xs[c], rowY (row), ws[c], rowH - 4 };
    }
    void hit (juce::Point<int> p, int& row, int& c) const
    {
        row = c = -1;
        if (p.y < top || p.y >= rowY (16))
            return;
        const int r = (p.y - top) / rowH;
        for (int i = 0; i < 8; ++i)
            if (colRect (i, r).contains (p)) { row = r; c = i; return; }
    }
    static void drawButton (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& t)
    {
        g.setColour (juce::Colour (0xff2c2d31));
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (r.toFloat(), 3.0f, 1.0f);
        g.setColour (col::text);
        g.setFont (font (11.0f));
        g.drawText (t, r, juce::Justification::centred);
    }
    void presetMenu (int row)
    {
        const auto& lib = proc.getUnitLibrary();
        const int cur = proc.getMix()[(size_t) row].preset;
        juce::PopupMenu menu;
        for (int b = 0; b < pr::numPresets / 32; ++b)
        {
            juce::PopupMenu sub;
            for (int n = b * 32; n < b * 32 + 32; ++n)
                sub.addItem (n + 1, juce::String (pr::presetLabel (n)) + "  " + (lib[(size_t) n].valid ? juce::String (pr::trimmed (pr::presetName (lib[(size_t) n].preset))) : juce::String()), true, n == cur);
            menu.addSubMenu (juce::String (pr::presetLabel (b * 32)) + "-" + juce::String (pr::presetLabel (b * 32 + 31)) + (b < 8 ? "  RAM" : "  ROM"), sub, true, nullptr, cur / 32 == b);
        }
        juce::Component::SafePointer<MixPage> safe (this);
        menu.showMenuAsync ({}, [safe, row] (int r) { if (safe != nullptr && r > 0) safe->proc.setMixValue (row, PrProcessor::MixField::preset, r - 1); });
    }
    void timerCallback() override
    {
        if (! isVisible()) return;
        const int rev = proc.getMixRevision() * 32 + proc.getEditChannel() + (proc.isMixKnown() ? 16 : 0);
        if (rev != shown) { shown = rev; repaint(); }
    }

    PrProcessor& proc;
    juce::Rectangle<int> readRect { 1240, 12, 110, 26 }, closeRect { 1360, 12, 110, 26 };
    int dragRow = -1, dragCol = -1, dragStart = 0, shown = -1;
    float dragY = 0.0f;
};
} // namespace

//==============================================================================

class PrPanel : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PrPanel (PrProcessor& p) : proc (p), keyRanges (p), library (p), monitor (p), channelBox (p), mixPage (p)
    {
        setSize (PrEditor::panelWidth, PrEditor::panelHeight);
        buildToolbar();
        buildPreset();
        buildLayer (0, { 304, 168, 570, 286 });
        buildLayer (1, { 304, 466, 570, 286 });
        buildControllers();
        buildLinks();
        buildRanges();
        buildLfo();
        buildModulation();

        addAndMakeVisible (library);
        library.setBounds (24, 428, 256, 560);
        sections.push_back ({ { 12, 404, 280, 588 }, "LIBRARY", col::dim });

        addChildComponent (mixPage);
        mixPage.setBounds (0, 162, getWidth(), getHeight() - 162);
        mixPage.onClose = [this] { mixPage.setVisible (false); };

        addChildComponent (monitor);
        monitor.setBounds (0, 118, getWidth(), getHeight() - 118);
    }

    void refreshAll()
    {
        for (auto* b : boxes) b->refresh();
        for (auto* t : toggles) t->refresh();
        for (auto* e : envs) e->refresh();
        keyRanges.refresh();
        library.refresh();
        channelBox.refresh();
        const auto name = proc.getPresetName();
        if (! nameTyped && nameEdit.getText() != name)
            nameEdit.setText (name, false);
        const int t = proc.lastTouched();
        const int v = t >= 0 ? proc.getValue (t) : 0;
        const auto key = juce::String (t) + ":" + juce::String (v) + ":" + name + ":" + juce::String (proc.getPresetNumber());
        if (key != lcdKey) { lcdKey = key; repaint (lcdRect); }
        const bool inA = proc.midiInActivity.exchange (false), outA = proc.midiOutActivity.exchange (false);
        if (inA != ledIn || outA != ledOut) { ledIn = inA; ledOut = outA; repaint (0, 0, getWidth(), 118); }
        auto s = proc.takeStatus();
        if (s.isNotEmpty()) { statusText = s; repaint (statusRect); }
    }

    void showLibraryTab (int t) { library.setTab (t); }
    void showMix (bool b) { mixPage.setVisible (b); if (b) mixPage.toFront (false); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);
        paintFront (g);
        // toolbar
        g.setColour (juce::Colour (0xff18191b));
        g.fillRect (0, 118, getWidth(), 44);
        g.setColour (juce::Colour (0xff7f8086));
        g.setFont (font (10.5f, false));
        juce::String ports = "OUT " + (proc.getOutputPortName().isEmpty() ? juce::String ("-") : proc.getOutputPortName())
                             + "   IN " + (proc.getInputPortName().isEmpty() ? juce::String ("-") : proc.getInputPortName())
                             + "   ID " + juce::String (proc.getDeviceId()).paddedLeft ('0', 2)
                             + (proc.getUnitVersion().isNotEmpty() ? "   " + proc.getUnitVersion() : juce::String());
        g.drawText (ports, juce::Rectangle<int> (1200, 124, 288, 32), juce::Justification::centredRight);
        g.setColour (proc.isBusy() ? col::orange : col::dim);
        g.setFont (font (11.0f, false));
        g.drawFittedText (statusText, statusRect, juce::Justification::centredLeft, 2, 1.0f);

        for (const auto& s : sections)
        {
            g.setColour (col::sec);
            g.fillRoundedRectangle (s.r.toFloat(), 4.0f);
            g.setColour (col::line);
            g.drawRoundedRectangle (s.r.toFloat(), 4.0f, 1.0f);
            g.setFont (font (11.0f));
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), s.title) + 46.0f;
            juce::Rectangle<float> tr ((float) s.r.getX() + 10, (float) s.r.getY(), tw, 18);
            g.setColour (juce::Colour (0xff0f1012));
            g.fillRect (tr);
            g.setColour (s.accent);
            g.fillRect (tr.getX() + 8, tr.getCentreY() - 1, 18.0f, 2.0f);
            g.setColour (juce::Colours::white);
            g.drawText (s.title, tr.withTrimmedLeft (32), juce::Justification::centredLeft);
        }
        for (const auto& l : labels)
        {
            g.setColour (col::dim);
            g.setFont (font (9.5f));
            g.drawText (l.second, l.first, juce::Justification::centredLeft);
        }
    }

private:
    void paintFront (juce::Graphics& g)
    {
        const juce::Rectangle<float> f (0, 0, (float) getWidth(), 118);
        g.setGradientFill (juce::ColourGradient (col::front1, 0, 0, col::front2, 0, 118, false));
        g.fillRect (f);
        g.setColour (juce::Colour (0xff1e1f22));
        g.fillRect (0.0f, 0.0f, 22.0f, 118.0f);
        g.fillRect ((float) getWidth() - 22, 0.0f, 22.0f, 118.0f);
        g.setColour (juce::Colour (0xff0c0c0d));
        for (float x : { 6.0f, (float) getWidth() - 16 })
            for (float y : { 18.0f, 86.0f })
                g.fillRoundedRectangle (x, y, 10, 15, 5);
        g.setColour (juce::Colours::black);
        g.drawLine (0, 117, (float) getWidth(), 117, 2.0f);
        // logo
        g.setColour (juce::Colour (0xfff1f1ee));
        g.setFont (font (30.0f));
        g.drawText ("PROTEUS/1", 46, 18, 200, 36, juce::Justification::centredLeft);
        g.setColour (col::orange);
        g.setFont (font (8.5f));
        g.drawText ("16 BIT MULTI-TIMBRAL", 222, 24, 140, 11, juce::Justification::centredLeft);
        g.drawText ("DIGITAL SOUND MODULE", 222, 36, 140, 11, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffdddddd));
        g.drawRect (350, 22, 34, 24, 2);
        g.setFont (font (16.0f));
        g.drawText ("XR", 350, 22, 34, 24, juce::Justification::centred);
        g.setFont (font (12.5f));
        g.drawText ("EDITOR", getWidth() - 220, 26, 180, 16, juce::Justification::centredRight);
        // MIDI leds
        auto led = [&] (float x, bool on, const juce::String& t)
        {
            g.setColour (on ? col::green : juce::Colour (0xff1e3a22));
            g.fillEllipse (x, 70, 8, 8);
            g.setColour (juce::Colour (0xffd9d9d4));
            g.setFont (font (8.5f));
            g.drawText (t, (int) x - 14, 82, 36, 10, juce::Justification::centred);
        };
        led (70, ledIn, "MIDI IN");
        led (120, ledOut, "MIDI OUT");
        // decorative buttons and knobs
        auto button = [&] (float x, const char* t)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4b50), x + 10, 62, juce::Colour (0xff151618), x + 15, 86, true));
            g.fillEllipse (x, 62, 28, 28);
            g.setColour (juce::Colour (0xffd9d9d4));
            g.setFont (font (8.5f));
            g.drawText (t, (int) x - 16, 94, 60, 12, juce::Justification::centred);
        };
        button (240, "MASTER");
        button (320, "EDIT");
        button (400, "ENTER");
        button (980, "CURSOR");
        auto knob = [&] (float x, const char* t)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff55565c), x + 14, 52, juce::Colour (0xff0f1012), x + 22, 90, true));
            g.fillEllipse (x, 52, 44, 44);
            g.setColour (juce::Colour (0xffdddddd));
            g.fillRoundedRectangle (x + 20, 56, 4, 12, 2);
            g.setFont (font (8.5f));
            g.drawText (t, (int) x - 8, 100, 60, 12, juce::Justification::centred);
        };
        knob (1180, "DATA");
        knob (1320, "VOLUME");
        // LCD: preset on the first line, last parameter touched on the second
        g.setColour (juce::Colour (0xff0c0d0e));
        g.fillRoundedRectangle (lcdRect.toFloat(), 4.0f);
        auto lr = lcdRect.toFloat().reduced (8);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc2e45c), lr.getCentreX(), lr.getY(), juce::Colour (0xff8db12d), lr.getCentreX(), lr.getBottom(), false));
        g.fillRoundedRectangle (lr, 2.0f);
        g.setColour (juce::Colour (0xff1d2a06));
        g.setFont (mono (22.0f));
        const int n = proc.getPresetNumber();
        const juce::String l1 = (n >= 0 ? juce::String (pr::presetLabel (n)) : juce::String ("---")) + " " + proc.getPresetName().paddedRight (' ', 12).substring (0, 12);
        juce::String l2 = proc.isSoundKnown() ? "EDITING" : "GET reads unit";
        if (const int t = proc.lastTouched(); t >= 0)
        {
            const auto& d = pr::params()[(size_t) t];
            l2 = juce::String (d.label).substring (0, 16 - (int) proc.valueText (t, proc.getValue (t)).length() - 1).paddedRight (' ', 16);
            const auto vt = proc.valueText (t, proc.getValue (t));
            l2 = l2.substring (0, 16 - vt.length()) + vt;
        }
        g.drawText (l1, lr.withTrimmedLeft (10).removeFromTop (lr.getHeight() / 2), juce::Justification::centredLeft);
        g.drawText (l2.substring (0, 16), lr.withTrimmedLeft (10).removeFromBottom (lr.getHeight() / 2), juce::Justification::centredLeft);
    }

    ValueBox* box (const juce::String& id, juce::Rectangle<int> r, const juce::String& label = {}, juce::Colour c = col::lcd)
    {
        auto* b = new ValueBox (proc, id, label, c);
        owned.add (b);
        boxes.add (b);
        addAndMakeVisible (b);
        b->setBounds (r);
        return b;
    }
    void toggle (const juce::String& id, juce::Rectangle<int> r, const juce::String& label)
    {
        auto* t = new Toggle (proc, id, label);
        owned.add (t);
        toggles.add (t);
        addAndMakeVisible (t);
        t->setBounds (r);
    }
    void env (const juce::String& prefix, juce::Rectangle<int> r, juce::Colour c, bool delay)
    {
        auto* e = new EnvGraph (proc, prefix, c, delay);
        owned.add (e);
        envs.add (e);
        addAndMakeVisible (e);
        e->setBounds (r);
    }
    void button (const juce::String& t, ActionButton::Style s, juce::Rectangle<int> r, std::function<void()> f)
    {
        auto* b = new ActionButton (t, s, std::move (f));
        owned.add (b);
        addAndMakeVisible (b);
        b->setBounds (r);
    }

    void buildToolbar()
    {
        int x = 12;
        auto next = [&x] (int w) { juce::Rectangle<int> r (x, 125, w, 30); x += w + 6; return r; };
        button ("GET FROM UNIT", ActionButton::go, next (118), [this] { proc.requestGet(); });
        button ("SEND TO UNIT", ActionButton::go, next (112), [this] { proc.sendToUnit(); });
        button ("STORE...", ActionButton::warn, next (84), [this] { askStore(); });
        button ("UNDO", ActionButton::normal, next (60), [this] { proc.undoEdits(); });
        button ("INIT", ActionButton::normal, next (52), [this] { proc.initPreset(); });
        button ("LOAD .SYX", ActionButton::normal, next (86), [this] { load(); });
        button ("SAVE .SYX", ActionButton::normal, next (86), [this] { save(); });
        button ("BACKUP RAM", ActionButton::normal, next (98), [this] { proc.requestBackup(); });
        button ("READ ROM", ActionButton::normal, next (86), [this] { proc.requestRomNames(); });
        button ("MIX", ActionButton::normal, next (52), [this] { showMix (! mixPage.isVisible()); });
        button ("SETUP", ActionButton::normal, next (68), [this] { setupMenu(); });
        statusRect = { x + 8, 121, 1196 - x - 8, 38 };
    }

    void buildPreset()
    {
        sections.push_back ({ { 12, 168, 280, 226 }, "PRESET", col::dim });
        nameEdit.setFont (mono (14.0f));
        nameEdit.setInputRestrictions (12);
        nameEdit.setColour (juce::TextEditor::backgroundColourId, col::lcdBg);
        nameEdit.setColour (juce::TextEditor::textColourId, col::lcd);
        nameEdit.setColour (juce::TextEditor::outlineColourId, juce::Colours::black);
        // The name goes to the unit only when it was typed: the field can hold the focus from the
        // moment the window opens, and a stale text must never overwrite the preset read by GET.
        nameEdit.onTextChange = [this] { nameTyped = true; };
        auto commitName = [this]
        {
            if (nameTyped && nameEdit.getText() != proc.getPresetName())
                proc.setPresetName (nameEdit.getText());
            nameTyped = false;
        };
        nameEdit.onReturnKey = [this, commitName] { commitName(); unfocusAllComponents(); };
        nameEdit.onEscapeKey = [this] { nameTyped = false; nameEdit.setText (proc.getPresetName(), false); unfocusAllComponents(); };
        nameEdit.onFocusLost = commitName;
        addAndMakeVisible (nameEdit);
        nameEdit.setBounds (24, 207, 256, 24);
        labels.add ({ { 24, 192, 256, 13 }, "NAME (12 CHARACTERS, RETURN TO SEND)" });
        box ("output", { 24, 240, 80, 38 }, "Output");
        box ("bend", { 112, 240, 80, 38 }, "Bend");
        box ("vel_curve", { 200, 240, 80, 38 }, "Vel curve");
        box ("key_center", { 24, 288, 80, 38 }, "Key center");
        box ("tuning", { 112, 288, 80, 38 }, "Tuning");
        box ("pressure_amt", { 200, 288, 80, 38 }, "Pressure");
        box ("key_lo", { 24, 336, 80, 38 }, "Key low");
        box ("key_hi", { 112, 336, 80, 38 }, "Key high");
        addAndMakeVisible (channelBox);
        channelBox.setBounds (200, 336, 80, 38);
    }

    void buildLayer (int layer, juce::Rectangle<int> s)
    {
        const juce::String p = layer == 0 ? "pri_" : "sec_";
        const auto c = layer == 0 ? col::pri : col::secL;
        sections.push_back ({ s, layer == 0 ? "PRIMARY" : "SECONDARY", c });
        const int x = s.getX() + 12, y = s.getY() + 24;
        box (p + "instrument", { x, y, 330, 38 }, "Instrument", c);
        toggle (p + "chorus", { x + 342, y + 14, 64, 24 }, "CHORUS");
        toggle (p + "solo", { x + 412, y + 14, 60, 24 }, "SOLO");
        toggle (p + "reverse", { x + 478, y + 14, 68, 24 }, "REVERSE");
        const char* ids[] = { "volume", "pan", "coarse", "fine", "delay", "start", "key_lo", "key_hi" };
        const char* names[] = { "Volume", "Pan", "Coarse", "Fine", "Delay", "Smp start", "Key low", "Key high" };
        for (int i = 0; i < 8; ++i)
            box (p + ids[i], { x + i * 68, y + 46, 62, 38 }, names[i], c);
        toggle (p + "alt_env", { x, y + 98, 90, 22 }, "ALT ENVELOPE");
        env (p, { x, y + 126, 546, 64 }, c, false);
        const char* e[] = { "attack", "hold", "decay", "sustain", "release" };
        const char* en[] = { "Attack", "Hold", "Decay", "Sustain", "Release" };
        for (int i = 0; i < 5; ++i)
            box (p + e[i], { x + i * 68, y + 198, 62, 38 }, en[i], c)->setDimmedBy (nullptr);
        labels.add ({ { x + 350, y + 208, 200, 24 }, "ALT ENVELOPE OFF = FACTORY ENVELOPE" });
    }

    void buildControllers()
    {
        sections.push_back ({ { 304, 764, 570, 110 }, "CONTROLLERS  FOOTSWITCHES", col::mod });
        const char* ids[] = { "ctrl_a_amt", "ctrl_b_amt", "ctrl_c_amt", "ctrl_d_amt" };
        const char* n[] = { "Ctrl A amt", "Ctrl B amt", "Ctrl C amt", "Ctrl D amt" };
        for (int i = 0; i < 4; ++i)
            box (ids[i], { 316 + i * 76, 790, 70, 38 }, n[i], col::mod);
        for (int i = 0; i < 3; ++i)
            box ("fs" + juce::String (i + 1) + "_dst", { 316 + i * 182, 834, 172, 34 }, {}, col::mod);
        labels.add ({ { 624, 790, 240, 38 }, "CC NUMBERS ARE GLOBAL (MASTER MENU)" });
    }

    void buildLinks()
    {
        sections.push_back ({ { 304, 884, 570, 108 }, "LINKS", col::dim });
        for (int i = 0; i < 3; ++i)
        {
            const int y = 908 + i * 27;
            const juce::String n (i + 1);
            labels.add ({ { 316, y, 20, 22 }, n });
            box ("link" + n, { 336, y, 80, 22 });
            box ("link" + n + "_lo", { 424, y, 70, 22 });
            box ("link" + n + "_hi", { 502, y, 70, 22 });
        }
        labels.add ({ { 584, 908, 280, 22 }, "LINKED PRESET AND ITS KEY RANGE" });
    }

    void buildRanges()
    {
        sections.push_back ({ { 886, 168, 602, 182 }, "KEY RANGE  CROSSFADE", col::dim });
        addAndMakeVisible (keyRanges);
        keyRanges.setBounds (898, 192, 578, 92);
        box ("xf_mode", { 898, 296, 120, 38 }, "Mode");
        box ("xf_dir", { 1026, 296, 110, 38 }, "Direction");
        box ("xf_balance", { 1144, 296, 70, 38 }, "Balance");
        box ("xf_amount", { 1222, 296, 70, 38 }, "Amount");
        box ("xf_switch", { 1300, 296, 70, 38 }, "Switch pt");
    }

    void buildLfo()
    {
        sections.push_back ({ { 886, 360, 602, 262 }, "LFO 1  LFO 2  AUX ENVELOPE", col::mod });
        for (int l = 0; l < 2; ++l)
        {
            const juce::String p = "lfo" + juce::String (l + 1) + "_";
            const int y = 384 + l * 46;
            labels.add ({ { 898, y + 13, 50, 24 }, "LFO " + juce::String (l + 1) });
            box (p + "shape", { 946, y, 110, 38 }, "Shape", col::mod);
            box (p + "rate", { 1064, y, 70, 38 }, "Rate", col::mod);
            box (p + "delay", { 1142, y, 70, 38 }, "Delay", col::mod);
            box (p + "var", { 1220, y, 70, 38 }, "Variation", col::mod);
            box (p + "amount", { 1298, y, 70, 38 }, "Amount", col::mod);
        }
        env ("aux_", { 898, 482, 578, 64 }, col::mod, true);
        const char* e[] = { "amount", "delay", "attack", "hold", "decay", "sustain", "release" };
        const char* en[] = { "Amount", "Delay", "Attack", "Hold", "Decay", "Sustain", "Release" };
        for (int i = 0; i < 7; ++i)
            box (juce::String ("aux_") + e[i], { 898 + i * 76, 556, 70, 38 }, en[i], col::mod);
    }

    void buildModulation()
    {
        sections.push_back ({ { 886, 632, 602, 360 }, "MODULATION", col::mod });
        labels.add ({ { 898, 654, 200, 14 }, "KEY / VELOCITY" });
        labels.add ({ { 1300, 654, 120, 14 }, "AMOUNT" });
        for (int i = 0; i < 6; ++i)
        {
            const juce::String n (i + 1);
            const int y = 670 + i * 25;
            labels.add ({ { 898, y, 16, 22 }, n });
            box ("kv" + n + "_src", { 916, y, 120, 22 }, {}, col::mod);
            auto* d = box ("kv" + n + "_dst", { 1042, y, 250, 22 }, {}, col::mod);
            d->setDimmedWhenZero (true);
            box ("kv" + n + "_amt", { 1300, y, 70, 22 }, {}, col::mod)->setDimmedBy (d);
        }
        labels.add ({ { 898, 824, 200, 14 }, "REALTIME" });
        for (int i = 0; i < 8; ++i)
        {
            const juce::String n (i + 1);
            const int y = 840 + i * 18;
            labels.add ({ { 898, y, 16, 16 }, n });
            box ("rt" + n + "_src", { 916, y, 120, 16 }, {}, col::mod);
            box ("rt" + n + "_dst", { 1042, y, 250, 16 }, {}, col::mod)->setDimmedWhenZero (true);
        }
        labels.add ({ { 1300, 840, 180, 40 }, "AMOUNTS: CONTROLLER A-D," });
        labels.add ({ { 1300, 856, 180, 40 }, "PRESSURE, LFO, AUX ENV" });
    }

    //==========================================================================
    void askStore()
    {
        auto* w = new juce::AlertWindow ("STORE", "Write \"" + proc.getPresetName() + "\" into a RAM preset of the Proteus.\n"
                                         "What the slot holds now is read and saved first in Documents/Proteus Editor/Before store.",
                                         juce::MessageBoxIconType::WarningIcon);
        juce::StringArray items;
        for (int i = 0; i < pr::numRam; ++i)
        {
            const auto& e = proc.getUnitLibrary()[(size_t) i];
            items.add (juce::String (pr::presetLabel (i)) + "  " + (e.valid ? juce::String (pr::trimmed (pr::presetName (e.preset))) : juce::String ("?")));
        }
        w->addComboBox ("slot", items, "RAM slot");
        const int cur = proc.getPresetNumber();
        if (auto* cb = w->getComboBoxComponent ("slot"))
            cb->setSelectedItemIndex (cur >= 0 && cur < pr::numRam ? cur : 0);
        w->addButton ("STORE", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<PrPanel> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
        {
            if (safe != nullptr && r == 1)
                if (auto* cb = w->getComboBoxComponent ("slot"))
                    safe->proc.storePreset (cb->getSelectedItemIndex());
        }), true);
    }

    void load()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a Proteus preset or bank", proc.getDataFolder(), "*.syx");
        juce::Component::SafePointer<PrPanel> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File()) return;
            if (safe->proc.loadFile (fc.getResult()) && safe->proc.getFileLibrary().size() > 1)
                safe->library.setTab (2);
        });
    }

    void save()
    {
        const auto folder = proc.getDataFolder().getChildFile ("Presets");
        folder.createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Save the preset", folder.getChildFile (juce::File::createLegalFileName (proc.getPresetName()) + ".syx"), "*.syx");
        juce::Component::SafePointer<PrPanel> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [safe] (const juce::FileChooser& fc)
        {
            if (safe != nullptr && fc.getResult() != juce::File())
                safe->proc.savePresetFile (fc.getResult().withFileExtension ("syx"));
        });
    }

    void setupMenu()
    {
        juce::PopupMenu outs, ins, ids, scale;
        const auto outDevs = juce::MidiOutput::getAvailableDevices();
        const auto inDevs = juce::MidiInput::getAvailableDevices();
        outs.addItem (1000, "None", true, ! proc.isOutputOpen());
        for (int i = 0; i < outDevs.size(); ++i)
            outs.addItem (1001 + i, outDevs[i].name, true, outDevs[i].name == proc.getOutputPortName());
        ins.addItem (2000, "None", true, ! proc.isInputOpen());
        for (int i = 0; i < inDevs.size(); ++i)
            ins.addItem (2001 + i, inDevs[i].name, true, inDevs[i].name == proc.getInputPortName());
        for (int i = 0; i < 16; ++i)
            ids.addItem (3000 + i, juce::String (i).paddedLeft ('0', 2), true, proc.getDeviceId() == i);
        for (int s : { 60, 70, 80, 90, 100, 110, 125 })
            scale.addItem (4000 + s, juce::String (s) + "%", true, proc.getEditorScale100() == s);
        juce::PopupMenu m;
        m.addSubMenu ("MIDI output (to the Proteus MIDI IN)", outs);
        m.addSubMenu ("MIDI input (from the Proteus MIDI OUT)", ins);
        m.addSubMenu ("Device ID (Master > MIDI MODE)", ids);
        m.addItem (5000, "Total recall: send the project sound when the project opens", true, proc.getTotalRecall());
        m.addSubMenu ("Panel size", scale);
        m.addItem (5001, "MIDI monitor");
        m.addItem (5002, "Open the data folder");
        juce::Component::SafePointer<PrPanel> safe (this);
        m.showMenuAsync ({}, [safe, outDevs, inDevs] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            auto& p = safe->proc;
            if (r == 1000) p.setOutputPort ({});
            else if (r > 1000 && r < 2000) p.setOutputPort (outDevs[r - 1001].identifier);
            else if (r == 2000) p.setInputPort ({});
            else if (r > 2000 && r < 3000) p.setInputPort (inDevs[r - 2001].identifier);
            else if (r >= 3000 && r < 3016) p.setDeviceId (r - 3000);
            else if (r >= 4000 && r < 5000)
            {
                if (auto* ed = safe->findParentComponentOfClass<PrEditor>())
                    ed->setScale100 (r - 4000);
            }
            else if (r == 5000) p.setTotalRecall (! p.getTotalRecall());
            else if (r == 5001) { safe->monitor.setVisible (true); safe->monitor.toFront (false); }
            else if (r == 5002) { p.getDataFolder().createDirectory(); p.getDataFolder().startAsProcess(); }
            safe->repaint();
        });
    }

    PrProcessor& proc;
    juce::OwnedArray<juce::Component> owned;
    juce::Array<ValueBox*> boxes;
    juce::Array<Toggle*> toggles;
    juce::Array<EnvGraph*> envs;
    KeyRanges keyRanges;
    Library library;
    Monitor monitor;
    ChannelBox channelBox;
    MixPage mixPage;
    juce::TextEditor nameEdit;
    bool nameTyped = false;
    std::vector<Section> sections;
    juce::Array<std::pair<juce::Rectangle<int>, juce::String>> labels;
    juce::Rectangle<int> lcdRect { 540, 14, 400, 92 }, statusRect;
    juce::String statusText { "GET reads the preset playing on the Proteus" }, lcdKey;
    bool ledIn = false, ledOut = false;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================

PrEditor::PrEditor (PrProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    panel = std::make_unique<PrPanel> (p);
    addAndMakeVisible (*panel);
    proc.addChangeListener (this);
    const int savedScale = proc.getEditorScale100();   // read before any resized() stores a size
    // The window can be dragged to any size from 50% to 150%; the panel keeps its proportions.
    setResizable (true, true);
    setResizeLimits (panelWidth / 2, panelHeight / 2, panelWidth * 3 / 2, panelHeight * 3 / 2);
    getConstrainer()->setFixedAspectRatio ((double) panelWidth / (double) panelHeight);
    setScale100 (savedScale);
    startTimerHz (20);
}

PrEditor::~PrEditor() { proc.removeChangeListener (this); }

void PrEditor::setScale100 (int s)
{
    s = juce::jlimit (50, 150, s);
    setSize (juce::roundToInt (panelWidth * s / 100.0f), juce::roundToInt (panelHeight * s / 100.0f));
}

void PrEditor::showLibraryTab (int t) { panel->showLibraryTab (t); }
void PrEditor::showMix (bool b) { panel->showMix (b); }
void PrEditor::paint (juce::Graphics& g) { g.fillAll (col::bg); }
void PrEditor::resized()
{
    if (getWidth() <= 0)
        return;
    const float k = juce::jlimit (0.5f, 1.5f, (float) getWidth() / (float) panelWidth);
    panel->setTransform (juce::AffineTransform::scale (k));
    proc.setEditorScale100 (juce::roundToInt (k * 100.0f));
}
void PrEditor::changeListenerCallback (juce::ChangeBroadcaster*) { panel->repaint(); }
void PrEditor::timerCallback() { panel->refreshAll(); }
