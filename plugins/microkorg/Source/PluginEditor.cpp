#include "PluginEditor.h"

namespace
{
namespace col
{
const juce::Colour panelTop { 0xffe9e9e7 }, panelBottom { 0xffd6d6d3 }, secTop { 0xfff3f3f1 }, secBottom { 0xffe4e4e1 },
    secBorder { 0xffb9b9b5 }, headTop { 0xffa9a8a3 }, headBottom { 0xff8f8e89 }, text { 0xff333333 }, chip { 0xffc9c8c4 },
    orange { 0xffe0521e }, dim { 0xff9a9a96 }, lcdFrame { 0xff5e605d }, lcdTop { 0xffb9cbc8 }, lcdBottom { 0xffa7bbb8 }, lcdText { 0xff22302e };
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
juce::Font mono (float h) { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, juce::Font::plain)); }

void drawWood (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (juce::Colour (0xff5a3a22));
    g.fillRect (r);
    const juce::Colour stripes[] = { juce::Colour (0xff6e4a2c), juce::Colour (0xff4c301b), juce::Colour (0xff7a5432) };
    for (float x = r.getX(); x < r.getRight(); x += 14.0f)
    {
        g.setColour (stripes[0]); g.fillRect (x + 3.0f, r.getY(), 5.0f, r.getHeight());
        g.setColour (stripes[1]); g.fillRect (x + 8.0f, r.getY(), 2.0f, r.getHeight());
        g.setColour (stripes[2]); g.fillRect (x + 10.0f, r.getY(), 4.0f, r.getHeight());
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.45f), r.getX(), 0, juce::Colours::transparentBlack, r.getCentreX(), 0, false));
    g.fillRect (r);
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, r.getCentreX(), 0, juce::Colours::black.withAlpha (0.45f), r.getRight(), 0, false));
    g.fillRect (r);
}

// A parameter of the panel: a base id, resolved to timbre 1 or 2 when it is a timbre parameter.
struct Binding
{
    MkProcessor& proc;
    juce::String key;
    bool timbre;

    int index() const { return MkProcessor::paramIndex (timbre ? "t" + juce::String (proc.getEditTimbre() + 1) + "_" + key : key); }
    const mk::ParamDef* def() const { const int i = index(); return i < 0 ? nullptr : mk::params()[(size_t) i].def; }
    int get() const { return proc.getValue (index()); }
    void set (int v) const { proc.setValue (index(), v); }
    juce::String text() const { return proc.valueText (index(), get()); }
};

bool isTimbreKey (const juce::String& key)
{
    for (const auto& d : mk::timbreDefs)
        if (key == d.id)
            return true;
    return false;
}

//==============================================================================

class Item : public juce::Component, public juce::SettableTooltipClient
{
public:
    Item (MkProcessor& p, const juce::String& key, juce::String l, juce::String s)
        : bind { p, key, isTimbreKey (key) }, label (std::move (l)), sub (std::move (s)) {}

    virtual void refresh()
    {
        const int v = bind.get();
        const int t = bind.proc.getEditTimbre();
        if (v != last || t != lastTimbre)
        {
            last = v;
            lastTimbre = t;
            repaint();
        }
    }

protected:
    float drawHeader (juce::Graphics& g)   // label and sub label, returns the y below them
    {
        float y = 0.0f;
        const float w = (float) getWidth();
        if (label.isNotEmpty())
        {
            g.setColour (col::text);
            g.setFont (font (11.0f));
            g.drawText (label, juce::Rectangle<float> (0, y, w, 13), juce::Justification::centred);
            y += 13.0f;
        }
        if (sub.isNotEmpty())
        {
            g.setFont (font (8.0f, false));
            const float sw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), sub) + 8.0f;
            g.setColour (col::chip);
            g.fillRect (juce::Rectangle<float> ((w - sw) / 2, y + 1, sw, 10));
            g.setColour (juce::Colours::white);
            g.drawText (sub, juce::Rectangle<float> ((w - sw) / 2, y + 1, sw, 10), juce::Justification::centred);
            y += 13.0f;
        }
        return y;
    }

    void drawValue (juce::Graphics& g, float y, const juce::String& s)
    {
        g.setColour (col::orange);
        g.setFont (font (11.0f));
        g.drawText (s, juce::Rectangle<float> (0, y, (float) getWidth(), 13), juce::Justification::centred);
    }

    Binding bind;
    juce::String label, sub;
    int last = -99999, lastTimbre = -1;
};

class Knob : public Item
{
public:
    Knob (MkProcessor& p, const juce::String& key, juce::String l, juce::String s, int sz, bool valueOnRight = false)
        : Item (p, key, l, s), size (sz), compact (valueOnRight) {}

    void paint (juce::Graphics& g) override
    {
        const auto* d = bind.def();
        if (d == nullptr)
            return;
        float y = drawHeader (g);
        const float cx = compact ? size / 2.0f + 6.0f : getWidth() / 2.0f;
        if (compact)
        {
            g.setColour (col::dim);
            g.setFont (font (11.0f));
            g.drawText (juce::String::fromUTF8 ("\xe2\x96\xb7 ") + bind.text(), juce::Rectangle<float> (size + 14.0f, y, getWidth() - size - 14.0f, (float) size + 4),
                        juce::Justification::centredLeft);
        }
        // Orange marker on top, like the panel.
        if (! compact)
        {
            juce::Path tri;
            tri.addTriangle (cx - 4, y, cx + 4, y, cx, y + 6);
            g.setColour (juce::Colour (0xffe5552a));
            g.fillPath (tri);
            y += 7.0f;
        }
        const float r = size / 2.0f, cy = y + r + 2;
        knobArea = { cx - r - 4, cy - r - 4, size + 8.0f, size + 8.0f };
        // Tick ring.
        g.setColour (juce::Colour (0x99333333));
        for (int i = 0; i <= 10; ++i)
        {
            const float a = juce::MathConstants<float>::pi * (-0.75f + 1.5f * i / 10.0f);
            g.drawLine (cx + (r + 2) * std::sin (a), cy - (r + 2) * std::cos (a), cx + (r + 5) * std::sin (a), cy - (r + 5) * std::cos (a), 1.0f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillEllipse (cx - r, cy - r + 3, 2 * r, 2 * r);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3a), cx, cy - r, juce::Colour (0xff0d0d0d), cx, cy + r, false));
        g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r);
        g.setColour (juce::Colour (0xff141414));
        g.fillEllipse (cx - r * 0.72f, cy - r * 0.72f, r * 1.44f, r * 1.44f);
        g.setColour (juce::Colour (0xff2b2b2b));
        g.drawEllipse (cx - r * 0.72f, cy - r * 0.72f, r * 1.44f, r * 1.44f, 1.0f);
        const int v = bind.get();
        const float norm = d->max > d->min ? (float) (v - d->min) / (float) (d->max - d->min) : 0.0f;
        const float a = juce::MathConstants<float>::pi * (-0.75f + 1.5f * norm);
        g.setColour (juce::Colour (0xfff4f4f4));
        g.drawLine (cx + r * 0.15f * std::sin (a), cy - r * 0.15f * std::cos (a), cx + (r - 3) * std::sin (a), cy - (r - 3) * std::cos (a), 3.0f);
        if (! compact)
            drawValue (g, cy + r + 4, bind.text());
    }

    void mouseDown (const juce::MouseEvent& e) override { dragStart = bind.get(); dragY = e.position.y; dragX = e.position.x; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto* d = bind.def();
        if (d == nullptr)
            return;
        const float range = (float) (d->max - d->min);
        const float px = e.mods.isShiftDown() ? 600.0f : 180.0f;
        const float delta = (dragY - e.position.y + (e.position.x - dragX) * 0.3f) / px * juce::jmax (range, 1.0f);
        bind.set (dragStart + juce::roundToInt (delta));
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (const auto* d = bind.def()) bind.set (d->def); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        const auto* d = bind.def();
        if (d == nullptr)
            return;
        const int step = juce::jmax (1, (d->max - d->min) / 64);
        bind.set (bind.get() + (w.deltaY > 0 ? step : -step));
    }

private:
    int size;
    bool compact;
    int dragStart = 0;
    float dragY = 0, dragX = 0;
    juce::Rectangle<float> knobArea;
};

// A value from a list: click for the list, wheel to step.
class Selector : public Item
{
public:
    using Item::Item;
    void paint (juce::Graphics& g) override
    {
        const float y = drawHeader (g);
        drawValue (g, y, bind.text());
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        const auto* d = bind.def();
        if (d == nullptr)
            return;
        juce::PopupMenu m;
        const int cur = bind.get();
        for (int v = d->min; v <= d->max; ++v)
            m.addItem (v - d->min + 1, mk::text (*d, v), true, v == cur);
        juce::Component::SafePointer<Selector> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, d] (int r)
        {
            if (safe != nullptr && r > 0)
                safe->bind.set (d->min + r - 1);
        });
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { bind.set (bind.get() + (w.deltaY > 0 ? 1 : -1)); }
};

// Tempo sync and its note in one value: OFF, or the note the LFO / delay follows.
class SyncSelector : public Item
{
public:
    SyncSelector (MkProcessor& p, const juce::String& syncKey, const juce::String& noteKey, juce::String l)
        : Item (p, syncKey, l, ""), note { p, noteKey, isTimbreKey (noteKey) } {}
    void refresh() override
    {
        const int v = bind.get() * 100 + note.get();
        const int t = bind.proc.getEditTimbre();
        if (v != last || t != lastTimbre) { last = v; lastTimbre = t; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        const float y = drawHeader (g);
        drawValue (g, y, bind.get() != 0 ? note.text() : juce::String ("OFF"));
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        const auto* d = note.def();
        if (d == nullptr)
            return;
        juce::PopupMenu m;
        m.addItem (1000, "OFF", true, bind.get() == 0);
        for (int v = d->min; v <= d->max; ++v)
            m.addItem (v + 1, mk::text (*d, v), true, bind.get() != 0 && note.get() == v);
        juce::Component::SafePointer<SyncSelector> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
        {
            if (safe == nullptr || r <= 0)
                return;
            if (r == 1000)
                safe->bind.set (0);
            else
            {
                safe->note.set (r - 1);
                safe->bind.set (1);
            }
        });
    }

private:
    Binding note;
};

// An on/off switch: black (or white) key with its state below, or a purple lit key.
class Switch : public Item
{
public:
    enum Style { black, white, purple };
    Switch (MkProcessor& p, const juce::String& key, juce::String l, juce::String s, Style st, bool showValue = true)
        : Item (p, key, l, s), style (st), valueShown (showValue) {}
    void paint (juce::Graphics& g) override
    {
        float y = drawHeader (g);
        const bool on = bind.get() != 0;
        const float w = style == white ? 56.0f : 44.0f;
        const juce::Rectangle<float> b ((getWidth() - w) / 2.0f, y + 2, w, 24);
        if (style == purple)
            g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xffe7a3ff) : juce::Colour (0xff6a4a72), b.getCentreX(), b.getCentreY(),
                                                     on ? juce::Colour (0xff4a1060) : juce::Colour (0xff231629), b.getX(), b.getY(), true));
        else if (style == white)
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffafafa), 0, b.getY(), juce::Colour (0xffcfcfcf), 0, b.getBottom(), false));
        else
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3a), 0, b.getY(), juce::Colour (0xff111111), 0, b.getBottom(), false));
        g.fillRoundedRectangle (b, 3.0f);
        g.setColour (juce::Colour (0xff777777));
        g.drawRoundedRectangle (b, 3.0f, 2.0f);
        if (style != purple)
        {
            // LED on the key
            g.setColour (on ? juce::Colour (0xffff7a1a) : juce::Colour (0xff666666));
            g.fillEllipse (b.getCentreX() - 3, b.getY() + 4, 6, 6);
        }
        if (valueShown)
            drawValue (g, b.getBottom() + 2, bind.text());
    }
    void mouseDown (const juce::MouseEvent&) override { bind.set (bind.get() != 0 ? 0 : 1); }

private:
    Style style;
    bool valueShown;
};

// The arpeggiator steps: click toggles a step, right click (or alt) sets the last step.
class Steps : public juce::Component
{
public:
    explicit Steps (MkProcessor& p) : proc (p) {}
    void paint (juce::Graphics& g) override
    {
        g.setFont (font (11.0f));
        g.setColour (col::text);
        g.drawText ("STEP", juce::Rectangle<float> (0, 0, 40, 18), juce::Justification::centredLeft);
        const int lastStep = proc.getValue (MkProcessor::paramIndex ("arp_last"));
        for (int i = 0; i < 8; ++i)
        {
            const auto r = stepRect (i);
            const bool on = proc.getValue (MkProcessor::paramIndex ("arp_step" + juce::String (i + 1))) != 0;
            const float alpha = i > lastStep ? 0.35f : 1.0f;
            g.setColour ((on ? juce::Colour (0xffff7a1a) : juce::Colour (0xffcfcfcb)).withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (r, 2.0f);
            g.setColour ((on ? juce::Colour (0xffc45208) : juce::Colour (0xff999999)).withMultipliedAlpha (alpha));
            g.drawRoundedRectangle (r, 2.0f, 1.0f);
            g.setColour ((on ? juce::Colours::white : juce::Colour (0xff666666)).withMultipliedAlpha (alpha));
            g.setFont (font (9.0f));
            g.drawText (juce::String (i + 1), r, juce::Justification::centred);
        }
        g.setColour (col::text);
        g.setFont (font (11.0f));
        g.drawText ("LAST " + juce::String (lastStep + 1), juce::Rectangle<float> (40 + 8 * 26 + 6, 0, 70, 18), juce::Justification::centredLeft);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 8; ++i)
            if (stepRect (i).contains (e.position))
            {
                if (e.mods.isPopupMenu() || e.mods.isAltDown())
                    proc.setValue (MkProcessor::paramIndex ("arp_last"), i);
                else
                {
                    const int idx = MkProcessor::paramIndex ("arp_step" + juce::String (i + 1));
                    proc.setValue (idx, proc.getValue (idx) != 0 ? 0 : 1);
                }
            }
    }
    void refresh()
    {
        int sig = proc.getValue (MkProcessor::paramIndex ("arp_last"));
        for (int i = 0; i < 8; ++i)
            sig = sig * 2 + proc.getValue (MkProcessor::paramIndex ("arp_step" + juce::String (i + 1)));
        if (sig != last)
        {
            last = sig;
            repaint();
        }
    }

private:
    juce::Rectangle<float> stepRect (int i) const { return { 40.0f + i * 26.0f, 1.0f, 22.0f, 16.0f }; }
    MkProcessor& proc;
    int last = -1;
};

struct Section { juce::Rectangle<int> r; juce::String title; };

class ActionButton : public juce::Component
{
public:
    ActionButton (juce::String l, bool dark, bool hot, std::function<void()> f, std::function<bool()> litFn = {})
        : label (std::move (l)), black (dark), orange (hot), action (std::move (f)), lit (std::move (litFn)) { setName (label); }
    void refreshLit() { if (lit) { const bool v = lit(); if (v != shownLit) { shownLit = v; repaint(); } } }
    void paint (juce::Graphics& g) override
    {
        g.setFont (font (12.0f));
        g.setColour (orange ? col::orange : juce::Colour (0xff444444));
        g.drawText (label, juce::Rectangle<float> (0, 0, (float) getWidth(), 14), juce::Justification::centred);
        const juce::Rectangle<float> b ((getWidth() - 56) / 2.0f, 19, 56, 26);
        g.setColour (juce::Colours::black.withAlpha (0.3f));
        g.fillRoundedRectangle (b.translated (0, 2), 3.0f);
        if (black)
            g.setGradientFill (juce::ColourGradient (juce::Colour (pressed ? 0xff222222 : 0xff444444), 0, b.getY(), juce::Colour (0xff111111), 0, b.getBottom(), false));
        else
            g.setGradientFill (juce::ColourGradient (juce::Colour (pressed ? 0xffdddddd : 0xffffffff), 0, b.getY(), juce::Colour (0xffcfcfcf), 0, b.getBottom(), false));
        g.fillRoundedRectangle (b, 3.0f);
        g.setColour (juce::Colour (0xff555555));
        g.drawRoundedRectangle (b, 3.0f, 2.0f);
        if (lit)
        {
            g.setColour (shownLit ? juce::Colour (0xffff7a1a) : juce::Colour (0xff999999));
            g.fillEllipse (b.getCentreX() - 3, b.getY() + 4, 6, 6);
        }
    }
    void mouseDown (const juce::MouseEvent&) override { pressed = true; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        pressed = false;
        repaint();
        if (getLocalBounds().contains (e.getPosition()) && action)
            action();
    }

private:
    juce::String label;
    bool black, orange, pressed = false, shownLit = false;
    std::function<void()> action;
    std::function<bool()> lit;
};
} // namespace

//==============================================================================
// The library page: the 128 programs of the last backup.

class LibraryPage : public juce::Component
{
public:
    LibraryPage (MkProcessor& p, std::function<void()> close) : proc (p), onClose (std::move (close))
    {
        addAndMakeVisible (closeBtn);
        addAndMakeVisible (backupBtn);
        addAndMakeVisible (loadBtn);
        addAndMakeVisible (saveBtn);
        addAndMakeVisible (openBtn);
        closeBtn.onClick = [this] { onClose(); };
        backupBtn.onClick = [this] { proc.requestBackup(); };
        openBtn.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Open a bank or program (.syx)", proc.getDataFolder(), "*.syx");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
            {
                if (c.getResult().existsAsFile())
                    proc.loadProgramFile (c.getResult());
                repaint();
            });
        };
        saveBtn.onClick = [this]
        {
            const auto folder = proc.getDataFolder().getChildFile ("Programs");
            folder.createDirectory();
            chooser = std::make_unique<juce::FileChooser> ("Save the program in edit", folder.getChildFile (juce::File::createLegalFileName (proc.getProgramName()) + ".syx"), "*.syx");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& c)
            {
                if (c.getResult() != juce::File())
                    proc.saveProgramFile (c.getResult().withFileExtension ("syx"));
            });
        };
        loadBtn.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Open a bank (.syx)", proc.getDataFolder().getChildFile ("Backups"), "*.syx");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
            {
                if (c.getResult().existsAsFile())
                    proc.loadBank (c.getResult());
                repaint();
            });
        };
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10).removeFromBottom (28);
        for (auto* b : { &backupBtn, &loadBtn, &openBtn, &saveBtn })
            b->setBounds (r.removeFromLeft (150).reduced (3, 0));
        closeBtn.setBounds (r.removeFromRight (100));
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (col::secTop);
        g.fillRect (getLocalBounds());
        g.setColour (col::secBorder);
        g.drawRect (getLocalBounds());
        g.setGradientFill (juce::ColourGradient (col::headTop, 0, 0, col::headBottom, 0, 20, false));
        g.fillRect (0, 0, getWidth(), 20);
        g.setColour (juce::Colours::white);
        g.setFont (font (12.0f));
        const auto& lib = proc.getLibrary();
        g.drawText ("LIBRARY  -  " + (lib.valid ? lib.source : juce::String ("no backup yet: BACKUP reads the 128 programs")), 0, 0, getWidth(), 20, juce::Justification::centred);
        if (! lib.valid)
            return;
        const int cols = 8, rows = 16;
        const float cw = (getWidth() - 20) / (float) cols, rh = (getHeight() - 70) / (float) rows;
        const auto cur = proc.getProgram();
        for (int i = 0; i < 128; ++i)
        {
            const int c = i / rows, r = i % rows;
            const juce::Rectangle<float> cell (10 + c * cw, 26 + r * rh, cw - 4, rh - 2);
            const bool sel = i == hover;
            g.setColour (sel ? juce::Colour (0xffffe0c8) : juce::Colour (0xffe8e8e5));
            g.fillRect (cell);
            g.setFont (font (10.0f));
            g.setColour (col::dim);
            g.drawText (juce::String (mk::slotLabel (i)), cell.withWidth (34).translated (3, 0), juce::Justification::centredLeft);
            const auto& p = lib.programs[(size_t) i];
            g.setColour (mk::voiceMode (p) == mk::Voice::vocoder ? juce::Colour (0xff3d6a9a) : col::text);
            g.setFont (font (11.0f, p == cur));
            g.drawText (juce::String (mk::displayName (p)), cell.withTrimmedLeft (36), juce::Justification::centredLeft);
        }
    }

    int cellAt (juce::Point<float> pt) const
    {
        const int cols = 8, rows = 16;
        const float cw = (getWidth() - 20) / (float) cols, rh = (getHeight() - 70) / (float) rows;
        const int c = (int) ((pt.x - 10) / cw), r = (int) ((pt.y - 26) / rh);
        if (pt.x < 10 || pt.y < 26 || c < 0 || c >= cols || r < 0 || r >= rows)
            return -1;
        return c * rows + r;
    }
    void mouseMove (const juce::MouseEvent& e) override { const int h = cellAt (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = cellAt (e.position);
        if (i >= 0 && proc.getLibrary().valid)
        {
            proc.auditionLibraryProgram (i);
            repaint();
        }
    }

private:
    MkProcessor& proc;
    std::function<void()> onClose;
    juce::TextButton closeBtn { "CLOSE" }, backupBtn { "BACKUP" }, loadBtn { "OPEN BANK..." }, saveBtn { "SAVE PROGRAM..." }, openBtn { "OPEN PROGRAM..." };
    std::unique_ptr<juce::FileChooser> chooser;
    int hover = -1;
};

class MonitorPage : public juce::Component, private juce::Timer
{
public:
    MonitorPage (MkProcessor& p, std::function<void()> close) : proc (p), onClose (std::move (close))
    {
        addAndMakeVisible (text);
        addAndMakeVisible (closeBtn);
        text.setMultiLine (true);
        text.setReadOnly (true);
        text.setFont (mono (12.0f));
        closeBtn.onClick = [this] { onClose(); };
        startTimerHz (5);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        closeBtn.setBounds (r.removeFromBottom (26).removeFromRight (100));
        r.removeFromTop (20);
        text.setBounds (r.reduced (0, 4));
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::secTop);
        g.setColour (col::secBorder);
        g.drawRect (getLocalBounds());
        g.setGradientFill (juce::ColourGradient (col::headTop, 0, 0, col::headBottom, 0, 20, false));
        g.fillRect (0, 0, getWidth(), 20);
        g.setColour (juce::Colours::white);
        g.setFont (font (12.0f));
        g.drawText ("MIDI MONITOR", 0, 0, getWidth(), 20, juce::Justification::centred);
    }

private:
    void timerCallback() override
    {
        const auto lines = proc.getMonitor();
        if (lines.size() != shown || (! lines.isEmpty() && lines[lines.size() - 1] != lastLine))
        {
            shown = lines.size();
            lastLine = lines.isEmpty() ? juce::String() : lines[lines.size() - 1];
            text.setText (lines.joinIntoString ("\n"), false);
            text.moveCaretToEnd();
        }
    }
    MkProcessor& proc;
    std::function<void()> onClose;
    juce::TextEditor text;
    juce::TextButton closeBtn { "CLOSE" };
    int shown = -1;
    juce::String lastLine;
};

//==============================================================================

class MkPanel : public juce::Component
{
public:
    explicit MkPanel (MkProcessor& p) : proc (p)
    {
        build();
        library = std::make_unique<LibraryPage> (proc, [this] { library->setVisible (false); });
        addChildComponent (*library);
        library->setBounds (378, 30, 1050, 637);
        monitorPage = std::make_unique<MonitorPage> (proc, [this] { monitorPage->setVisible (false); });
        addChildComponent (*monitorPage);
        monitorPage->setBounds (378, 30, 1050, 637);
    }

    void refresh()
    {
        for (auto* i : items)
            i->refresh();
        for (auto* b : buttons)
            b->refreshLit();
        steps->refresh();
        const auto name = proc.getProgramName();
        const int t = proc.getEditTimbre();
        if (name != shownName || t != shownTimbre || lcdLine3 != shownLcd3 || proc.isOutputOpen() != shownOut)
        {
            shownName = name;
            shownTimbre = t;
            shownLcd3 = lcdLine3;
            shownOut = proc.isOutputOpen();
            repaint();
        }
        if (library->isVisible())
            library->repaint();
    }

    void setStatus (const juce::String& s) { lcdLine3 = s; lcdUntil = juce::Time::getMillisecondCounter() + 6000; }
    void showLibrary() { monitorPage->setVisible (false); library->setVisible (true); library->toFront (false); }

    void paint (juce::Graphics& g) override
    {
        g.setGradientFill (juce::ColourGradient (col::panelTop, 0, 0, col::panelBottom, 0, (float) getHeight(), false));
        g.fillAll();
        drawWood (g, { 0, 0, 44, (float) getHeight() });
        drawWood (g, { (float) getWidth() - 44, 0, 44, (float) getHeight() });

        // Logo
        g.setColour (juce::Colour (0xff7a6c64));
        g.setFont (font (40.0f));
        g.drawText ("MK", 68, 32, 70, 46, juce::Justification::left);
        g.setFont (font (40.0f, false));
        g.drawText ("-2000", 128, 32, 200, 46, juce::Justification::left);
        g.setColour (juce::Colour (0xff6a6a66));
        g.setFont (font (15.0f));
        g.drawText ("HARDWARE EDITOR & LIBRARIAN", 68, 76, 310, 18, juce::Justification::left);
        g.setFont (font (11.0f, false));
        g.setColour (juce::Colour (0xff777777));
        g.drawText ("for microKORG  -  v0.1", 68, 94, 300, 14, juce::Justification::left);

        // Top strip: ports
        auto box = [&g] (juce::Rectangle<int> r, const juce::String& l, const juce::String& v, bool dark)
        {
            g.setColour (dark ? juce::Colour (0xff2b2b2b) : juce::Colour (0xffe6e6e3));
            g.fillRect (r);
            g.setColour (juce::Colour (0xff888888));
            g.drawRect (r);
            g.setFont (font (11.0f));
            g.setColour (dark ? juce::Colour (0xffdddddd) : juce::Colour (0xff444444));
            g.drawText (l, r.reduced (6, 0), juce::Justification::centredLeft);
            g.setColour (dark ? juce::Colour (0xffffb35a) : col::orange);
            g.drawText (v, r.reduced (6, 0).withTrimmedLeft (80), juce::Justification::centredLeft);
        };
        box ({ 376, 8, 148, 20 }, "TIMBRE :", juce::String (proc.getEditTimbre() + 1), true);
        box ({ 540, 8, 170, 20 }, "MIDI CH :", juce::String (proc.getChannel() + 1), true);
        box ({ 718, 8, 330, 20 }, "MIDI IN :", proc.getInputPortName().isEmpty() ? "- (MENU)" : proc.getInputPortName(), false);
        box ({ 1062, 8, 366, 20 }, "MIDI OUT :", proc.getOutputPortName().isEmpty() ? "- (MENU)" : proc.getOutputPortName(), false);
        g.setColour (inLed ? juce::Colour (0xffff7a1a) : juce::Colour (0xffbbbbbb));
        g.fillEllipse (1032, 13, 9, 9);
        g.setColour (outLed ? juce::Colour (0xffff7a1a) : juce::Colour (0xffbbbbbb));
        g.fillEllipse (1412, 13, 9, 9);

        for (const auto& s : sections)
        {
            const auto r = s.r.toFloat();
            g.setColour (juce::Colours::black.withAlpha (0.12f));
            g.fillRect (r.translated (0, 1));
            g.setGradientFill (juce::ColourGradient (col::secTop, 0, r.getY(), col::secBottom, 0, r.getBottom(), false));
            g.fillRect (r);
            g.setColour (col::secBorder);
            g.drawRect (r);
            if (s.title.isNotEmpty())
            {
                const auto h = r.withHeight (20);
                g.setGradientFill (juce::ColourGradient (col::headTop, 0, h.getY(), col::headBottom, 0, h.getBottom(), false));
                g.fillRect (h);
                g.setColour (juce::Colours::white);
                g.setFont (font (12.0f));
                g.drawText (s.title, h, juce::Justification::centred);
            }
        }

        // Static texts inside sections
        g.setColour (col::text);
        g.setFont (font (11.0f));
        g.drawText ("EG 1 ( FILTER )", 607, 30 + 118, 450, 14, juce::Justification::centred);
        g.drawText ("EG 2 ( AMPLIFIER )", 607, 260 + 122, 450, 14, juce::Justification::centred);
        g.drawText ("OSC 2 PITCH", 378, 206 + 112, 148, 14, juce::Justification::centred);

        // Program name (click to rename) in the COMMON box
        // LCD
        const juce::Rectangle<float> lcd (1068, 40, 350, 118);
        g.setColour (col::lcdFrame);
        g.fillRoundedRectangle (lcd, 3.0f);
        g.setColour (juce::Colour (0xff7b7c79));
        g.drawRoundedRectangle (lcd, 3.0f, 3.0f);
        const auto scr = lcd.reduced (9);
        g.setGradientFill (juce::ColourGradient (col::lcdTop, 0, scr.getY(), col::lcdBottom, 0, scr.getBottom(), false));
        g.fillRect (scr);
        g.setColour (col::lcdText);
        g.setFont (mono (15.0f));
        const auto prog = proc.getProgram();
        const int up = proc.getUnitProgram();
        const auto voice = mk::voiceMode (prog);
        g.drawText ("PATCH NAME: " + shownName, scr.reduced (10, 6).withHeight (20), juce::Justification::centredLeft);
        g.drawText ("PROG: " + (up >= 0 ? juce::String (mk::slotLabel (up)) : juce::String ("---")) + "   " + juce::String (voice == mk::Voice::vocoder ? "VOCODER" : voice == mk::Voice::layer ? "LAYER" : "SINGLE")
                    + "  T" + juce::String (proc.getEditTimbre() + 1),
                    scr.reduced (10, 6).withY (scr.getY() + 26).withHeight (20), juce::Justification::centredLeft);
        g.setFont (mono (12.0f));
        g.setColour (col::lcdText.withAlpha (0.85f));
        const juce::String l3 = juce::Time::getMillisecondCounter() < lcdUntil ? lcdLine3
                              : (proc.isOutputOpen() ? (proc.isSoundKnown() ? "Ready." : "GET reads the microKORG.") : "MENU: choose the MIDI ports.");
        g.drawFittedText (l3, scr.reduced (10, 6).withY (scr.getY() + 52).withHeight (40).toNearestInt(), juce::Justification::topLeft, 2);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (juce::Rectangle<int> (1068, 40, 350, 40).contains (e.getPosition()))
            renameProgram();
    }

    bool inLed = false, outLed = false;

private:
    Section& sec (int x, int y, int w, int h, const juce::String& t) { sections.push_back ({ { x, y, w, h }, t }); return sections.back(); }

    template <typename T> T* add (std::unique_ptr<T> c, juce::Rectangle<int> r)
    {
        auto* raw = c.get();
        addAndMakeVisible (*c);
        c->setBounds (r);
        owned.push_back (std::move (c));
        if (auto* it = dynamic_cast<Item*> (raw))
            items.push_back (it);
        if (auto* ab = dynamic_cast<ActionButton*> (raw))
            buttons.push_back (ab);
        return raw;
    }

    void knob (const Section& s, int x, int y, const char* label, const char* sub, const char* key, int size = 40, int w = 90)
    {
        const int h = (label[0] ? 13 : 0) + (sub[0] ? 13 : 0) + 7 + size + 6 + 14;
        add (std::make_unique<Knob> (proc, key, label, sub, size), { s.r.getX() + x, s.r.getY() + y, w, h });
    }
    void knobR (const Section& s, int x, int y, const char* sub, const char* key, int size, int w)
    {
        add (std::make_unique<Knob> (proc, key, "", sub, size, true), { s.r.getX() + x, s.r.getY() + y, w, (sub[0] ? 13 : 0) + size + 10 });
    }
    void sync (const Section& s, int x, int y, const char* label, const char* syncKey, const char* noteKey, int w = 90)
    {
        add (std::make_unique<SyncSelector> (proc, syncKey, noteKey, label), { s.r.getX() + x, s.r.getY() + y, w, 27 });
    }
    void sel (const Section& s, int x, int y, const char* label, const char* sub, const char* key, int w = 90)
    {
        add (std::make_unique<Selector> (proc, key, label, sub), { s.r.getX() + x, s.r.getY() + y, w, (label[0] ? 13 : 0) + (sub[0] ? 13 : 0) + 14 });
    }
    void sw (const Section& s, int x, int y, const char* label, const char* key, Switch::Style st, bool showValue = true, int w = 90)
    {
        add (std::make_unique<Switch> (proc, key, label, "", st, showValue), { s.r.getX() + x, s.r.getY() + y, w, 13 + 28 + (showValue ? 14 : 0) });
    }

    void build()
    {
        // Column 1
        auto& common = sec (72, 140, 148, 180, "COMMON");
        sel (common, 29, 26, "MODE", "", "voice");
        sel (common, 29, 66, "OCTAVE SHIFT", "", "octave");
        add (std::make_unique<ActionButton> ("NAME", false, false, [this] { renameProgram(); }), { 72 + 44, 140 + 108, 60, 48 });

        auto& ts = sec (72, 346, 148, 98, "TIMBRE SELECT");
        add (std::make_unique<ActionButton> ("TIMBRE 1", true, false, [this] { proc.setEditTimbre (0); }, [this] { return proc.getEditTimbre() == 0; }), { 72 + 4, 346 + 28, 70, 50 });
        add (std::make_unique<ActionButton> ("TIMBRE 2", true, false, [this] { proc.setEditTimbre (1); }, [this] { return proc.getEditTimbre() == 1; }), { 72 + 74, 346 + 28, 70, 50 });
        juce::ignoreUnused (ts);

        auto& lib = sec (72, 452, 148, 90, "LIBRARY");
        add (std::make_unique<ActionButton> ("BROWSER", false, false, [this] { showLibrary(); }), { 72 + 4, 452 + 30, 70, 50 });
        add (std::make_unique<ActionButton> ("BACKUP", false, false, [this] { proc.requestBackup(); }), { 72 + 74, 452 + 30, 70, 50 });
        juce::ignoreUnused (lib);

        auto& gl = sec (72, 550, 148, 95, "GLOBAL / MIDI");
        add (std::make_unique<ActionButton> ("MIDI MON", false, false, [this] { library->setVisible (false); monitorPage->setVisible (true); monitorPage->toFront (false); }), { 72 + 4, 550 + 30, 70, 50 });
        add (std::make_unique<ActionButton> ("MENU", false, false, [this] { showMenu(); }), { 72 + 74, 550 + 30, 70, 50 });
        juce::ignoreUnused (gl);

        // Column 2
        auto& voice = sec (225, 140, 148, 280, "VOICE");
        knob (voice, -8, 24, "TRANSPOSE", "", "transpose");
        knob (voice, 64, 24, "TUNE", "", "tune");
        sel (voice, 29, 104, "ASSIGN", "", "assign");
        sel (voice, 29, 140, "BEND RANGE", "", "bend");
        sw (voice, 29, 190, "TRIGGER", "trigger", Switch::black);
        auto& lfo1 = sec (225, 426, 148, 219, "LFO 1");
        sel (lfo1, -6, 26, "WAVE", "", "lfo1_wave");
        sel (lfo1, 66, 26, "KEY SYNC", "", "lfo1_keysync");
        sync (lfo1, 29, 70, "TEMPO SYNC", "lfo1_sync", "lfo1_note");
        knob (lfo1, 29, 118, "FREQUENCY", "FREQUENCY", "lfo1_freq", 46);

        // Column 3
        auto& osc1 = sec (378, 30, 148, 170, "OSCILLATOR 1");
        sel (osc1, -6, 26, "WAVE", "WAVE", "osc1_wave");
        sel (osc1, 66, 26, "DWGS", "", "dwgs");
        knob (osc1, -6, 80, "CONTROL 1", "CONTROL 1", "osc1_ctrl1");
        knob (osc1, 66, 80, "CONTROL 2", "CONTROL 2", "osc1_ctrl2");
        auto& osc2 = sec (378, 206, 148, 214, "OSCILLATOR 2");
        sel (osc2, 29, 26, "WAVE", "", "osc2_wave");
        sel (osc2, 29, 70, "OSC MOD", "", "osc_mod");
        knob (osc2, -6, 128, "SEMITONE", "HPF LEVEL", "osc2_semi");
        knob (osc2, 66, 128, "TUNE", "THRESHOLD", "osc2_tune");
        auto& lfo2 = sec (378, 426, 148, 219, "LFO 2");
        sel (lfo2, -6, 26, "WAVE", "", "lfo2_wave");
        sel (lfo2, 66, 26, "KEY SYNC", "", "lfo2_keysync");
        sync (lfo2, 29, 70, "TEMPO SYNC", "lfo2_sync", "lfo2_note");
        knob (lfo2, 29, 118, "FREQUENCY", "FREQUENCY", "lfo2_freq", 46);

        // Column 4
        auto& mix = sec (530, 30, 72, 286, "MIXER");
        knob (mix, -9, 24, "OSC 1", "OSC 1", "osc1_level", 34);
        knob (mix, -9, 112, "OSC 2", "INST", "osc2_level", 34);
        knob (mix, -9, 198, "NOISE", "NOISE", "noise", 34);
        auto& pitch = sec (530, 322, 72, 98, "PITCH");
        knob (pitch, -9, 24, "VIBRATO", "", "vibrato", 36);
        auto& porta = sec (530, 426, 72, 112, "PORTA");
        knob (porta, -9, 24, "TIME", "TIME", "portamento");
        auto& det = sec (530, 544, 72, 101, "DETUNE");
        knob (det, -9, 24, "CENTS", "UNISON", "unison_detune");

        // Filter / amp
        auto& flt = sec (607, 30, 450, 224, "FILTER / EG 1");
        knob (flt, 0, 26, "CUTOFF", "CUTOFF", "cutoff", 42);
        knob (flt, 88, 26, "RESO", "RESO", "resonance", 42);
        sel (flt, 176, 26, "FILTER TYPE", "FRM SHIFT", "filter_type");
        knob (flt, 264, 26, "EG1 INT", "FC MOD INT", "eg1_int", 42);
        knob (flt, 352, 26, "KBD TRACK", "E.F.SENSE", "filter_kbd", 42);
        knobR (flt, 186, 66, "VELOCITY", "filter_vel", 24, 80);
        knob (flt, 0, 134, "ATTACK", "ATTACK", "eg1_a", 42);
        knob (flt, 88, 134, "DECAY", "DECAY", "eg1_d", 42);
        knob (flt, 176, 134, "SUSTAIN", "SUSTAIN", "eg1_s", 42);
        knob (flt, 264, 134, "RELEASE", "RELEASE", "eg1_r", 42);
        sw (flt, 352, 140, "EG RESET", "eg1_reset", Switch::purple, false);

        auto& amp = sec (607, 260, 450, 230, "AMPLIFIER / EG 2");
        knob (amp, 0, 26, "LEVEL", "LEVEL", "amp_level", 42);
        knob (amp, 88, 26, "PAN", "DIR LEVEL", "pan", 42);
        sw (amp, 176, 26, "DISTORTION", "distortion", Switch::white);
        knobR (amp, 270, 30, "VELOCITY", "amp_vel", 24, 80);
        knob (amp, 352, 26, "KBD TRACK", "", "amp_kbd", 42);
        knob (amp, 0, 138, "ATTACK", "ATTACK", "eg2_a", 42);
        knob (amp, 88, 138, "DECAY", "DECAY", "eg2_d", 42);
        knob (amp, 176, 138, "SUSTAIN", "SUSTAIN", "eg2_s", 42);
        knob (amp, 264, 138, "RELEASE", "RELEASE", "eg2_r", 42);
        sw (amp, 352, 144, "EG RESET", "eg2_reset", Switch::purple, false);

        auto& mod = sec (607, 496, 148, 149, "MOD EFFECT");
        sel (mod, 29, 26, "TYPE", "", "mod_type");
        knob (mod, -6, 66, "LFO SPEED", "LFO SPEED", "mod_speed", 38);
        knob (mod, 66, 66, "DEPTH", "DEPTH", "mod_depth", 38);
        auto& dly = sec (759, 496, 148, 149, "DELAY EFFECT");
        sel (dly, -6, 26, "TYPE", "", "delay_type");
        sync (dly, 66, 26, "SYNC", "delay_sync", "delay_note");
        knob (dly, -6, 66, "TIME", "", "delay_time", 38);
        knob (dly, 66, 66, "DEPTH", "DEPTH", "delay_depth", 38);
        auto& eq = sec (910, 496, 147, 149, "EQUALIZER");
        knob (eq, -6, 20, "LOW FREQ", "", "eq_lo_freq", 24);
        knob (eq, 66, 20, "HI FREQ", "", "eq_hi_freq", 24);
        knob (eq, -6, 84, "LOW GAIN", "", "eq_lo_gain", 24);
        knob (eq, 66, 84, "HI GAIN", "", "eq_hi_gain", 24);

        // Right: actions, arpeggiator, virtual patch
        add (std::make_unique<ActionButton> ("GET", true, false, [this] { proc.requestGet(); }), { 1062, 170, 74, 50 });
        add (std::make_unique<ActionButton> ("SEND", true, false, [this] { proc.sendToUnit(); }), { 1136, 170, 74, 50 });
        add (std::make_unique<ActionButton> ("UNDO", false, false, [this] { proc.undoEdits(); }), { 1210, 170, 74, 50 });
        add (std::make_unique<ActionButton> ("WRITE...", false, true, [this] { askWrite(); }), { 1284, 170, 74, 50 });
        add (std::make_unique<ActionButton> ("RANDOMIZE", false, true, [this] { askRandom(); }), { 1358, 170, 74, 50 });

        auto& arp = sec (1062, 244, 366, 190, "ARPEGGIATOR");
        knob (arp, -6, 24, "TEMPO", "", "arp_tempo", 42);
        knob (arp, 74, 24, "GATE", "", "arp_gate", 40);
        knob (arp, 144, 24, "SWING", "", "arp_swing", 40);
        sw (arp, 214, 24, "LATCH", "arp_latch", Switch::black, true, 72);
        sw (arp, 288, 24, "KEY SYNC", "arp_keysync", Switch::black, true, 76);
        sw (arp, -6, 110, "ARP", "arp_on", Switch::white, true, 80);
        sel (arp, 70, 112, "TYPE", "", "arp_type", 70);
        sel (arp, 140, 112, "RANGE", "", "arp_range", 80);
        sel (arp, 222, 112, "RESOLUTION", "", "arp_reso", 70);
        sel (arp, 292, 112, "TARGET", "", "arp_target", 74);
        steps = add (std::make_unique<Steps> (proc), { 1062 + 10, 244 + 164, 330, 20 });

        auto& vp = sec (1062, 440, 366, 205, "VIRTUAL PATCH");
        for (int i = 0; i < 4; ++i)
        {
            const juce::String n (i + 1);
            const char* srcKey[] = { "p1_src", "p2_src", "p3_src", "p4_src" };
            const char* dstKey[] = { "p1_dst", "p2_dst", "p3_dst", "p4_dst" };
            const char* intKey[] = { "p1_int", "p2_int", "p3_int", "p4_int" };
            const char* srcLbl[] = { "PATCH 1 SOURCE", "PATCH 2 SOURCE", "PATCH 3 SOURCE", "PATCH 4 SOURCE" };
            sel (vp, 8, 28 + i * 43, srcLbl[i], "", srcKey[i], 130);
            knobR (vp, 150, 26 + i * 43, "", intKey[i], 28, 90);
            sel (vp, 240, 28 + i * 43, "DESTINATION", "", dstKey[i], 110);
        }
    }

    void renameProgram()
    {
        auto* w = new juce::AlertWindow ("Program name", "Up to 12 characters", juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("name", proc.getProgramName());
        w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<MkPanel> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
        {
            if (safe != nullptr && r == 1)
                safe->proc.setProgramName (w->getTextEditorContents ("name").substring (0, 12));
        }), true);
    }

    void askWrite()
    {
        juce::PopupMenu m;
        for (int bank = 0; bank < 2; ++bank)
        {
            juce::PopupMenu sub;
            for (int i = 0; i < 64; ++i)
            {
                const int slot = bank * 64 + i;
                const auto& lib = proc.getLibrary();
                sub.addItem (slot + 1, juce::String (mk::slotLabel (slot)) + (lib.valid ? "  " + juce::String (mk::displayName (lib.programs[(size_t) slot])) : juce::String()));
            }
            m.addSubMenu (bank == 0 ? "Bank A" : "Bank b", sub);
        }
        juce::Component::SafePointer<MkPanel> safe (this);
        m.showMenuAsync ({}, [safe] (int r)
        {
            if (safe == nullptr || r <= 0)
                return;
            const int slot = r - 1;
            const auto& lib = safe->proc.getLibrary();
            const juce::String old = lib.valid ? "\"" + juce::String (mk::getName (lib.programs[(size_t) slot])) + "\"" : "the program";
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Write " + juce::String (mk::slotLabel (slot)),
                "Replace " + old + " in " + mk::slotLabel (slot) + " with \"" + safe->proc.getProgramName() + "\"?"
                + (lib.valid ? "\nA copy of the old one goes in Documents/microKORG Editor/Before write." : "\nNo backup yet: the old program is not saved."),
                "Write", "Cancel", safe.getComponent(), juce::ModalCallbackFunction::create ([safe, slot] (int ok)
                {
                    if (safe != nullptr && ok == 1)
                        safe->proc.writeProgram (slot);
                }));
        });
    }

    void askRandom()
    {
        juce::PopupMenu m;
        m.addItem (1, "Timbre in edit");
        m.addItem (2, "Both timbres");
        m.addItem (3, "Effects and EQ");
        juce::Component::SafePointer<MkPanel> safe (this);
        m.showMenuAsync ({}, [safe] (int r)
        {
            if (safe == nullptr || r <= 0)
                return;
            static juce::Random rnd;
            safe->proc.randomize (r == 1 ? MkProcessor::RandomScope::timbre : r == 2 ? MkProcessor::RandomScope::both : MkProcessor::RandomScope::effects, rnd);
        });
    }

    void showMenu()
    {
        juce::PopupMenu m, outs, ins, chans, size;
        const auto outDevs = juce::MidiOutput::getAvailableDevices();
        const auto inDevs = juce::MidiInput::getAvailableDevices();
        outs.addItem (1000, "(none)", true, proc.getOutputPortName().isEmpty());
        for (int i = 0; i < outDevs.size(); ++i)
            outs.addItem (1001 + i, outDevs[i].name, true, outDevs[i].name == proc.getOutputPortName());
        ins.addItem (2000, "(none)", true, proc.getInputPortName().isEmpty());
        for (int i = 0; i < inDevs.size(); ++i)
            ins.addItem (2001 + i, inDevs[i].name, true, inDevs[i].name == proc.getInputPortName());
        for (int c = 0; c < 16; ++c)
            chans.addItem (3000 + c, juce::String (c + 1), true, c == proc.getChannel());
        for (int s : { 75, 90, 100, 115, 130 })
            size.addItem (4000 + s, juce::String (s) + " %", true, s == proc.getEditorScale100());
        m.addSubMenu ("MIDI output (to the microKORG)", outs);
        m.addSubMenu ("MIDI input (from the microKORG)", ins);
        m.addSubMenu ("MIDI channel (GLOBAL > MIDI CH)", chans);
        m.addSeparator();
        m.addItem (5001, "Total recall: send the project sound when the project opens", true, proc.getTotalRecall());
        m.addItem (5002, "Program change on the microKORG: GET it", true, proc.getFollowProgramChange());
        m.addSeparator();
        m.addSubMenu ("Window size", size);
        juce::Component::SafePointer<MkPanel> safe (this);
        m.showMenuAsync ({}, [safe, outDevs, inDevs] (int r)
        {
            if (safe == nullptr || r <= 0)
                return;
            auto& p = safe->proc;
            if (r == 1000) p.setOutputPort ({});
            else if (r > 1000 && r - 1001 < outDevs.size()) p.setOutputPort (outDevs[r - 1001].identifier);
            else if (r == 2000) p.setInputPort ({});
            else if (r > 2000 && r - 2001 < inDevs.size()) p.setInputPort (inDevs[r - 2001].identifier);
            else if (r >= 3000 && r < 3016) p.setChannel (r - 3000);
            else if (r >= 4000 && r < 4200)
            {
                p.setEditorScale100 (r - 4000);
                if (auto* ed = safe->findParentComponentOfClass<MkEditor>())
                    ed->setScale100 (r - 4000);
            }
            else if (r == 5001) p.setTotalRecall (! p.getTotalRecall());
            else if (r == 5002) p.setFollowProgramChange (! p.getFollowProgramChange());
            safe->repaint();
        });
    }

    MkProcessor& proc;
    std::vector<Section> sections;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<Item*> items;
    std::vector<ActionButton*> buttons;
    Steps* steps = nullptr;
    std::unique_ptr<LibraryPage> library;
    std::unique_ptr<MonitorPage> monitorPage;
    juce::String shownName, lcdLine3, shownLcd3;
    int shownTimbre = -1;
    bool shownOut = false;
    juce::uint32 lcdUntil = 0;
};

//==============================================================================

MkEditor::MkEditor (MkProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    panel = std::make_unique<MkPanel> (proc);
    addAndMakeVisible (*panel);
    panel->setBounds (0, 0, panelWidth, panelHeight);
    setScale100 (proc.getEditorScale100());
    proc.addChangeListener (this);
    startTimerHz (30);
}

MkEditor::~MkEditor() { proc.removeChangeListener (this); }

void MkEditor::setScale100 (int s)
{
    s = juce::jlimit (50, 200, s);
    // Never larger than the screen.
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        s = juce::jmin (s, (int) (100.0 * d->userArea.getWidth() / panelWidth));
    const float k = s / 100.0f;
    panel->setTransform (juce::AffineTransform::scale (k));
    setSize (juce::roundToInt (panelWidth * k), juce::roundToInt (panelHeight * k));
}

void MkEditor::showLibrary() { panel->showLibrary(); }

void MkEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff2a2a2a)); }
void MkEditor::resized() {}

void MkEditor::changeListenerCallback (juce::ChangeBroadcaster*) { panel->repaint(); }

void MkEditor::timerCallback()
{
    for (auto s = proc.takeStatus(); s.isNotEmpty(); s = proc.takeStatus())
        panel->setStatus (s);
    panel->inLed = proc.midiInActivity.exchange (false);
    panel->outLed = proc.midiOutActivity.exchange (false);
    panel->refresh();
    panel->repaint (juce::Rectangle<int> (1028, 8, 400, 20));
}
