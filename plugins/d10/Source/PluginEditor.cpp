#include "PluginEditor.h"
#include <map>

using namespace d10ui;
namespace po = d10::patchOff;
namespace pp = d10::partial;

//==============================================================================
// Look and feel

D10LookAndFeel::D10LookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1b1c1f));
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, dim);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff202124));
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3a3b40));
    setColour (juce::TextButton::textColourOffId, juce::Colour (0xffdddddd));
    setColour (juce::TextButton::textColourOnId, juce::Colour (0xff111111));
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0c0d0e));
    setColour (juce::TextEditor::textColourId, lcd);
    setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff444444));
    setColour (juce::TextEditor::focusedOutlineColourId, lcd);
    setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff1b1c1f));
    setColour (juce::Slider::trackColourId, synth);
    setColour (juce::Slider::backgroundColourId, juce::Colour (0xff0d0d0e));
    setColour (juce::Slider::thumbColourId, juce::Colour (0xffe9e9e4));
    setColour (juce::ToggleButton::textColourId, text);
    setColour (juce::ToggleButton::tickColourId, red);
    setColour (juce::AlertWindow::backgroundColourId, face);
    setColour (juce::AlertWindow::textColourId, text);
}

void D10LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    // Scale ticks.
    g.setColour (juce::Colour (0xff6c6e74));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (end - start) * (float) i / 10.0f;
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (r * 0.88f, a), c.getPointOnCircumference (r, a)), 1.0f);
    }
    // Knurled skirt, shadow, cap.
    const float skirt = r * 0.8f;
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.fillEllipse (c.x - skirt, c.y - skirt + 2.5f, 2 * skirt, 2 * skirt);
    g.setColour (juce::Colour (0xff0e0e10));
    g.fillEllipse (c.x - skirt, c.y - skirt, 2 * skirt, 2 * skirt);
    g.setColour (juce::Colour (0xff2e2f33));
    for (int i = 0; i < 36; ++i)
    {
        juce::Path wedge;
        const float a = juce::MathConstants<float>::twoPi * (float) i / 36.0f;
        wedge.addPieSegment (c.x - skirt, c.y - skirt, 2 * skirt, 2 * skirt, a, a + juce::MathConstants<float>::twoPi / 72.0f, 0.0f);
        g.fillPath (wedge);
    }
    const float cap = r * 0.62f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff66676c), c.x - cap * 0.35f, c.y - cap * 0.45f,
                                             juce::Colour (0xff17181a), c.x + cap * 0.3f, c.y + cap, true));
    g.fillEllipse (c.x - cap, c.y - cap, 2 * cap, 2 * cap);
    g.setColour (juce::Colours::white.withAlpha (0.1f));
    g.drawEllipse (c.x - cap + 0.5f, c.y - cap + 0.5f, 2 * cap - 1.0f, 2 * cap - 1.0f, 1.0f);
    const float angle = start + pos * (end - start);
    juce::Path p;
    p.addRoundedRectangle (-1.4f, -skirt + 1.5f, 2.8f, skirt * 0.6f, 1.0f);
    g.setColour (juce::Colour (0xfff0f0ea));
    g.fillPath (p, juce::AffineTransform::rotation (angle).translated (c));
}

void D10LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const auto kind = b.getProperties()["kind"].toString();
    juce::Colour top { 0xff3a3b40 }, bottom { 0xff26272a };
    if (kind == "light") { top = juce::Colour (0xffe9e9e4); bottom = juce::Colour (0xffbcbcb6); }
    if (kind == "hot")   { top = juce::Colour (0xff9a3426); bottom = juce::Colour (0xff6e2219); }
    if (kind == "pg")    { top = juce::Colour (0xff4a4b4f); bottom = juce::Colour (0xff2a2b2e); }
    if (on)              { top = juce::Colour (0xffe9e9e4); bottom = juce::Colour (0xffc4c4be); }
    if (over)            { top = top.brighter (0.08f); }
    if (down)            { std::swap (top, bottom); }
    if (! b.isEnabled()) { top = top.withMultipliedAlpha (0.4f); bottom = bottom.withMultipliedAlpha (0.4f); }
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r.translated (0, 1.5f), 3.0f);
    g.setGradientFill (juce::ColourGradient (top, 0, r.getY(), bottom, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colour (0xff4a4c52));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}

void D10LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (box.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (dim);
    g.fillPath (arrow);
}

void D10LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                       juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (! s.isVertical())
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0.0f, 0.0f, style, s);
        return;
    }
    // PG-1000 fader: scale ticks both sides, black slot, numbered square across the slot, black cap
    // with a white line.
    const float cx = (float) x + (float) w * 0.5f;
    const float top = (float) y, bottom = (float) (y + h);
    g.setColour (juce::Colour (0xff8a8c90));
    for (int i = 0; i <= 10; ++i)
    {
        const float ty = top + (bottom - top) * (float) i / 10.0f;
        const float len = (i % 5 == 0) ? 6.0f : 4.0f;
        g.fillRect (cx - 9.0f - len, ty - 0.5f, len, 1.0f);
        g.fillRect (cx + 9.0f, ty - 0.5f, len, 1.0f);
    }
    auto slot = juce::Rectangle<float> (cx - 3.0f, top - 6.0f, 6.0f, bottom - top + 12.0f);
    g.setColour (juce::Colour (0xff6d6f74));
    g.fillRoundedRectangle (slot.expanded (1.5f), 2.5f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (slot, 2.0f);
    const int number = (int) s.getProperties()["number"];
    if (number > 0)
    {
        auto sq = juce::Rectangle<float> (cx - 10.0f, (top + bottom) * 0.5f - 8.0f, 20.0f, 16.0f);
        g.setColour (juce::Colour (0xff050505));
        g.fillRect (sq);
        g.setColour (juce::Colour (0xffe8e8e2));
        g.drawRect (sq, 1.0f);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (juce::String (number), sq, juce::Justification::centred, false);
    }
    auto cap = juce::Rectangle<float> (cx - 11.0f, pos - 9.0f, 22.0f, 18.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (cap.translated (0.0f, 2.5f), 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3c3d41), 0, cap.getY(), juce::Colour (0xff0b0b0c), 0, cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 2.0f);
    g.setColour (juce::Colour (0xff55575c));
    g.drawRoundedRectangle (cap.reduced (0.5f), 2.0f, 1.0f);
    g.setColour (juce::Colour (0xfff2f2ec));
    g.fillRect (cap.getX() + 2.0f, pos - 1.0f, cap.getWidth() - 4.0f, 2.0f);
}

//==============================================================================
// Fader

PgSlider::PgSlider (int number)
{
    slider.setSliderStyle (juce::Slider::LinearVertical);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.getProperties().set ("number", number);
    slider.onValueChange = [this]
    {
        repaint();
        if (onTouch != nullptr && slider.isMouseOverOrDragging())
            onTouch();
    };
    slider.onDragStart = [this] { if (onTouch != nullptr) onTouch(); };
    addAndMakeVisible (slider);
}

void PgSlider::attach (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId, const juce::String& text)
{
    attachment.reset();
    label = text;
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramId, slider);
    repaint();
}

void PgSlider::resized()
{
    slider.setBounds (getLocalBounds().withTrimmedTop (24).withTrimmedBottom (16));
}

void PgSlider::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xffeeeee8));
    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
    g.drawFittedText (label, getLocalBounds().removeFromTop (22), juce::Justification::centredBottom, 2, 1.0f);
    g.setColour (isEnabled() ? lcd : dim);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::bold));
    g.drawText (slider.getTextFromValue (slider.getValue()), getLocalBounds().removeFromBottom (14), juce::Justification::centred, false);
}


//==============================================================================
// Browser

//==============================================================================
// TUNE/FUNC (system area)

SystemPanel::SystemPanel (D10Processor& p) : proc (p)
{
    addAndMakeVisible (readButton);
    addAndMakeVisible (closeButton);
    readButton.onClick = [this] { proc.requestSystem(); };
    closeButton.onClick = [this] { if (onClose) onClose(); };

    // Master tune: 0-127 over 432.1-457.6 Hz (one semitone); the Hz shown is approximate.
    setUp (masterTune, D10Processor::sysMasterTune, 0, 127,
           [] (double v) { return juce::String (432.1 * std::pow (457.6 / 432.1, v / 127.0), 1) + " Hz  (" + juce::String ((int) v) + ")"; });
    reverbMode.addItemList ({ "Room 1", "Room 2", "Hall 1", "Hall 2", "Plate", "Tap Delay 1", "Tap Delay 2", "Tap Delay 3", "OFF" }, 1);
    reverbMode.onChange = [this]
    {
        if (! updating)
            proc.setSystem (D10Processor::sysReverbMode, reverbMode.getSelectedItemIndex());
    };
    addAndMakeVisible (reverbMode);
    setUp (reverbTime, D10Processor::sysReverbTime, 0, 7, [] (double v) { return juce::String ((int) v + 1); });
    setUp (reverbLevel, D10Processor::sysReverbLevel, 0, 7, [] (double v) { return juce::String ((int) v); });
    for (int i = 0; i < 9; ++i)
    {
        setUp (reserve[(size_t) i], D10Processor::sysReserve + i, 0, 32, [] (double v) { return juce::String ((int) v); });
        setUp (level[(size_t) i], D10Processor::sysLevel + i, 0, 100, [] (double v) { return juce::String ((int) v); });
    }
    for (int i = 0; i < 8; ++i)
        setUp (pan[(size_t) i], D10Processor::sysPan + i, 0, 14, [] (double v)
        {
            const int x = (int) v - 7;
            return x == 0 ? juce::String ("C") : (x < 0 ? "L" + juce::String (-x) : "R" + juce::String (x));
        });
    refresh();
}

void SystemPanel::setUp (juce::Slider& s, int offset, int lo, int hi, std::function<juce::String (double)> text)
{
    s.setSliderStyle (juce::Slider::LinearHorizontal);
    s.setTextBoxStyle (juce::Slider::TextBoxRight, true, 96, 20);
    s.setRange (lo, hi, 1);
    s.textFromValueFunction = std::move (text);
    s.onValueChange = [this, &s, offset]
    {
        if (! updating)
            proc.setSystem (offset, (int) s.getValue());
    };
    addAndMakeVisible (s);
    sliders.push_back ({ &s, offset });
}

void SystemPanel::refresh()
{
    const juce::ScopedValueSetter<bool> svs (updating, true);
    const bool known = proc.isSystemKnown();
    for (auto& [s, offset] : sliders)
    {
        s->setEnabled (known);
        s->setValue (proc.getSystem (offset), juce::dontSendNotification);
        s->updateText();
    }
    reverbMode.setEnabled (known);
    reverbMode.setSelectedItemIndex (juce::jlimit (0, 8, proc.getSystem (D10Processor::sysReverbMode)), juce::dontSendNotification);
    repaint();
}

void SystemPanel::resized()
{
    closeButton.setBounds (getWidth() - 40, 8, 28, 22);
    readButton.setBounds (getWidth() - 220, 8, 170, 24);
    const int x = 150, w = 420;
    masterTune.setBounds (x, 84, w, 24);
    const int y0 = 168;
    reverbMode.setBounds (x, y0, 200, 24);
    reverbTime.setBounds (x, y0 + 32, w, 24);
    reverbLevel.setBounds (x, y0 + 64, w, 24);
    const int ty = 330, rh = 34, cx = 150, cw = 300;
    for (int i = 0; i < 9; ++i)
    {
        reserve[(size_t) i].setBounds (cx, ty + i * rh, cw, 24);
        level[(size_t) i].setBounds (cx + cw + 30, ty + i * rh, cw, 24);
        if (i < 8)
            pan[(size_t) i].setBounds (cx + 2 * (cw + 30), ty + i * rh, cw, 24);
    }
}

void SystemPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff141518));
    g.setColour (line);
    g.drawRect (getLocalBounds(), 1);
    g.setColour (text);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("TUNE / FUNC  -  system settings of the D-10: every change is sent at once", 16, 8, getWidth() - 260, 22,
                juce::Justification::centredLeft, false);
    g.setColour (dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (proc.isSystemKnown() ? "Values read from the unit. MIDI settings (channels, Unit #, program change) and Memory Protect are only on the D-10 panel."
                                     : "Press READ FROM UNIT first (read only). MIDI settings and Memory Protect are only on the D-10 panel.",
                16, 30, getWidth() - 40, 18, juce::Justification::centredLeft, false);

    auto heading = [&g] (int y, const juce::String& t)
    {
        g.setColour (lcd);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (t, 16, y, 900, 16, juce::Justification::centredLeft, false);
    };
    auto label = [&g] (int y, const juce::String& t)
    {
        g.setColour (text);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (t, 24, y, 120, 24, juce::Justification::centredLeft, false);
    };
    heading (62, "TUNE");
    label (84, "MASTER TUNE");
    heading (146, "MULTI TIMBRAL  -  reverb");
    label (168, "MODE");
    label (200, "TIME");
    label (232, "LEVEL");
    heading (290, "MULTI TIMBRAL  -  parts");
    g.setColour (dim);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("PARTIAL RESERVE (32 in all)", 150, 308, 300, 16, juce::Justification::centredLeft, false);
    g.drawText ("OUTPUT LEVEL", 480, 308, 300, 16, juce::Justification::centredLeft, false);
    g.drawText ("PAN", 810, 308, 300, 16, juce::Justification::centredLeft, false);
    int total = 0;
    for (int i = 0; i < 9; ++i)
    {
        label (330 + i * 34, i < 8 ? "PART " + juce::String (i + 1) : juce::String ("RHYTHM"));
        total += proc.getSystem (D10Processor::sysReserve + i);
    }
    g.setColour (total > 32 ? red : dim);
    g.drawText ("total " + juce::String (total) + " / 32", 150, 330 + 9 * 34, 300, 18, juce::Justification::centredLeft, false);
}

BrowserPanel::BrowserPanel (D10Processor& p) : proc (p) {}

juce::Rectangle<int> BrowserPanel::closeArea() const { return { getWidth() - 40, 8, 28, 22 }; }

juce::Rectangle<int> BrowserPanel::patchArea() const
{
    auto r = getLocalBounds().reduced (16, 10).withTrimmedTop (44);
    return r.removeFromLeft (r.getWidth() / 2 - 10);
}

juce::Rectangle<int> BrowserPanel::timbreArea() const
{
    auto r = getLocalBounds().reduced (16, 10).withTrimmedTop (44);
    return r.removeFromRight (r.getWidth() / 2 - 10);
}

// 128 cells: 4 columns of 32, A11..A88 then B11..B88.
juce::Rectangle<int> BrowserPanel::cell (juce::Rectangle<int> area, int n)
{
    const int cw = area.getWidth() / 4, ch = area.getHeight() / 32;
    return { area.getX() + (n / 32) * cw, area.getY() + (n % 32) * ch, cw, ch };
}

void BrowserPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff141518));
    g.setColour (line);
    g.drawRect (getLocalBounds(), 1);
    g.setColour (text);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("BROWSER  -  click: sent to the temporary area of the D-10 (nothing is written)", 16, 8, getWidth() - 80, 22,
                juce::Justification::centredLeft, false);
    g.drawText ("X", closeArea(), juce::Justification::centred, false);
    g.setColour (line);
    g.drawRect (closeArea(), 1);

    const bool perf = proc.getMode() == D10Processor::performance;
    const auto& patches = proc.getUserPatches();
    const auto& timbres = proc.getUserTimbres();
    const auto& tones = proc.getUserTones();
    auto heading = [&g] (juce::Rectangle<int> a, const juce::String& t, bool active)
    {
        g.setColour (active ? lcd : dim);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (t, a.withY (a.getY() - 18).withHeight (16), juce::Justification::centredLeft, false);
    };
    heading (patchArea(), "PERFORMANCE PATCHES" + juce::String (perf ? "" : "  (switch to PERFORMANCE to play them)"), perf);
    heading (timbreArea(), "MULTI TIMBRAL TIMBRES  -  to the part in edit" + juce::String (perf ? "  (switch to MULTI TIMBRAL)" : ""), ! perf);

    auto toneLabel = [&tones] (int group, int number) -> juce::String
    {
        juce::String s (d10::toneRef (group, number));
        if (group < 2)
            s << " " << d10::presetToneName (group, number);
        else if (group == 2 && tones[(size_t) number].known)
            s << " " << juce::String (d10::toneName (tones[(size_t) number].tone)).trim();
        return s;
    };
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::plain));
    for (int n = 0; n < 128; ++n)
    {
        for (int side = 0; side < 2; ++side)
        {
            const auto r = cell (side == 0 ? patchArea() : timbreArea(), n).reduced (2, 1);
            const bool sel = n == (side == 0 ? selPatch : selTimbre);
            if (sel)
            {
                g.setColour (juce::Colour (0xff3a3b40));
                g.fillRect (r);
            }
            if (n % 8 == 0 && n > 0 && n % 32 != 0)
            {
                g.setColour (juce::Colour (0xff2a2b2e));
                g.drawHorizontalLine (r.getY() - 1, (float) r.getX(), (float) r.getRight());
            }
            juce::String label (d10::memoryRef (n));
            bool known = false;
            if (side == 0 && patches[(size_t) n].known)
            {
                known = true;
                label << " " << juce::String (d10::patchName (patches[(size_t) n].patch)).trim();
            }
            else if (side == 1 && timbres[(size_t) n].known)
            {
                known = true;
                const auto& d = timbres[(size_t) n].data;
                label << " " << toneLabel (d[0] & 3, d[1] & 63);
            }
            const bool active = (side == 0) == perf;
            g.setColour (! known ? dim.withAlpha (0.5f) : (sel ? juce::Colours::white : (active ? juce::Colour (0xffcfcfca) : dim)));
            g.drawText (label, r.withTrimmedLeft (4), juce::Justification::centredLeft, true);
        }
    }
    if (! patches[0].known)
    {
        g.setColour (lcd);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText ("Press BACKUP once: the list comes from the backup of the D-10", getLocalBounds().withTrimmedTop (getHeight() / 2 - 20).withHeight (40),
                    juce::Justification::centred, false);
    }
}

void BrowserPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.getPosition();
    if (closeArea().contains (pos))
    {
        if (onClose != nullptr)
            onClose();
        return;
    }
    for (int n = 0; n < 128; ++n)
    {
        if (cell (patchArea(), n).contains (pos))
        {
            selPatch = n;
            proc.selectPatch (n);
            repaint();
            return;
        }
        if (cell (timbreArea(), n).contains (pos))
        {
            selTimbre = n;
            proc.selectTimbre (n);
            repaint();
            return;
        }
    }
}

//==============================================================================

namespace
{
const juce::StringArray keyModes { "WHOLE", "DUAL", "SPLIT" };
const juce::StringArray reverbModes { "Room 1", "Room 2", "Hall 1", "Hall 2", "Plate", "Tap delay 1", "Tap delay 2", "Tap delay 3", "Off" };

// The programmer: three rows of faders on a 23-column grid, as on the PG-1000 (row 1 to the right of
// the buttons, row 2 full width, row 3 to the right of PARAMETER REQUEST / MANUAL). Levels sit under
// the matching times.
struct Spot { int offset; const char* label; int row, col; };
const Spot spots[] = {
    { pp::pitchCoarse, "COARSE", 0, 10 }, { pp::pitchFine, "FINE", 0, 11 }, { pp::pitchKeyf, "KF", 0, 12 }, { pp::bender, "BENDER", 0, 13 },
    { pp::waveform, "WF", 0, 14 }, { pp::pcmWave, "PCM #", 0, 15 }, { pp::pulseWidth, "PW", 0, 16 }, { pp::pwVelo, "PW VELO", 0, 17 },
    { pp::lfoRate, "RATE", 0, 18 }, { pp::lfoDepth, "DEPTH", 0, 19 }, { pp::modSens, "MOD SENS", 0, 20 },
    { pp::penvDepth, "DEPTH", 0, 21 }, { pp::penvVelo, "VELO", 0, 22 },

    { pp::cutoff, "CUTOFF FREQ", 1, 0 }, { pp::resonance, "RESO", 1, 1 }, { pp::tvfKeyf, "KF", 1, 2 }, { pp::tvfBiasPoint, "BIAS POINT", 1, 3 },
    { pp::tvfBiasLevel, "BIAS LEVEL", 1, 4 }, { pp::tvfEnvDepth, "ENV DEPTH", 1, 5 }, { pp::tvfEnvVelo, "ENV VELO", 1, 6 },
    { pp::tvfDepthKeyf, "DEPTH KF", 1, 7 }, { pp::tvfTimeKeyf, "TIME KF", 1, 8 },
    { pp::tvfT1, "T 1", 1, 9 }, { pp::tvfT2, "T 2", 1, 10 }, { pp::tvfT3, "T 3", 1, 11 }, { pp::tvfT4, "T 4", 1, 12 },
    { pp::tvaT1, "T 1", 1, 13 }, { pp::tvaT2, "T 2", 1, 14 }, { pp::tvaT3, "T 3", 1, 15 }, { pp::tvaT4, "T 4", 1, 16 },
    { pp::tvaTimeKeyf, "TKF", 1, 17 }, { pp::tvaTimeVelo, "T VELO", 1, 18 },
    { pp::penvT1, "T 1", 1, 19 }, { pp::penvT2, "T 2", 1, 20 }, { pp::penvT3, "T 3", 1, 21 }, { pp::penvT4, "T 4", 1, 22 },

    { pp::tvaLevel, "LEVEL", 2, 3 }, { pp::tvaVelo, "VELO", 2, 4 }, { pp::tvaBiasPoint1, "BIAS P 1", 2, 5 }, { pp::tvaBiasLevel1, "BIAS L 1", 2, 6 },
    { pp::tvaBiasPoint2, "BIAS P 2", 2, 7 }, { pp::tvaBiasLevel2, "BIAS L 2", 2, 8 },
    { pp::tvfL1, "L 1", 2, 9 }, { pp::tvfL2, "L 2", 2, 10 }, { pp::tvfSustain, "SUS L", 2, 11 },
    { pp::tvaL1, "L 1", 2, 13 }, { pp::tvaL2, "L 2", 2, 14 }, { pp::tvaSustain, "SUS L", 2, 15 },
    { pp::penvL0, "L 0", 2, 18 }, { pp::penvL1, "L 1", 2, 19 }, { pp::penvL2, "L 2", 2, 20 }, { pp::penvEnd, "END L", 2, 21 },
    { pp::penvTimeKeyf, "TKF", 2, 22 },
};
constexpr int numSpots = (int) (sizeof (spots) / sizeof (spots[0]));
static_assert (numSpots == 53, "every partial parameter has one fader");

struct Group { const char* name; int row, col, count; };
const Group groups[] = {
    { "WG PITCH", 0, 10, 4 }, { "WG WAVEFORM", 0, 14, 4 }, { "LFO", 0, 18, 3 }, { "P-ENV", 0, 21, 2 },
    { "TVF", 1, 0, 9 }, { "TVF ENV", 1, 9, 4 }, { "TVA ENV", 1, 13, 6 }, { "PITCH ENV", 1, 19, 4 },
    { "TVA", 2, 3, 6 }, { "TVF ENV", 2, 9, 3 }, { "TVA ENV", 2, 13, 3 }, { "PITCH ENV", 2, 18, 5 },
};

const char* groupOf (int spot)
{
    for (const auto& gr : groups)
        if (gr.row == spots[spot].row && spots[spot].col >= gr.col && spots[spot].col < gr.col + gr.count)
            return gr.name;
    return "";
}

bool synthOnly (int offset)
{
    return offset == pp::pulseWidth || offset == pp::pwVelo || (offset >= pp::cutoff && offset <= pp::tvfSustain);
}

juce::String toneItem (int group, int number)
{
    juce::String s (d10::toneRef (group, number));
    if (group < 2)
        s << "  " << d10::presetToneName (group, number);
    return s;
}

} // namespace

D10Panel::D10Panel (D10Processor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    // Toolbar
    for (auto* b : { &browserButton, &getButton, &sendButton, &undoButton, &loadButton, &saveButton, &backupButton, &writeButton })
        addAndMakeVisible (*b);
    browserButton.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff1a1a1c));
    browserButton.onClick = [this]
    {
        systemPanel.setVisible (false);
        browser.setVisible (! browser.isVisible());
        browserButton.setToggleState (browser.isVisible(), juce::dontSendNotification);
        if (browser.isVisible())
            browser.toFront (false);
        repaint();
    };
    browser.onClose = [this]
    {
        browser.setVisible (false);
        browserButton.setToggleState (false, juce::dontSendNotification);
        repaint();
    };
    addChildComponent (browser);
    systemPanel.onClose = [this] { systemPanel.setVisible (false); repaint(); };
    addChildComponent (systemPanel);
    writeButton.getProperties().set ("kind", "hot");
    getButton.onClick = [this] { proc.requestGet(); };
    sendButton.onClick = [this] { proc.sendToUnit(); };
    undoButton.onClick = [this] { proc.undoEdits(); };
    backupButton.onClick = [this] { proc.requestBackup(); };
    writeButton.onClick = [this] { showWriteDialog(); };
    loadButton.onClick = [this]
    {
        proc.getDataFolder().getChildFile ("Tones").createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Load a D-10 tone", proc.getDataFolder().getChildFile ("Tones"), "*.syx");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadSyx (fc.getResult()); });
    };
    saveButton.onClick = [this]
    {
        const auto folder = proc.getDataFolder().getChildFile ("Tones");
        folder.createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Save the tone", folder.getChildFile (proc.getToneName().trim() + ".syx"), "*.syx");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f != juce::File())
                                  {
                                      proc.saveSyx (f.withFileExtension ("syx"));
                                      refreshLibrary();
                                  }
                              });
    };

    modeBox.addItemList ({ "PERFORMANCE", "MULTI TIMBRAL" }, 1);
    modeBox.onChange = [this] { proc.setMode (modeBox.getSelectedItemIndex()); };
    partBox.onChange = [this] { if (partBox.getSelectedItemIndex() >= 0) proc.setPart (partBox.getSelectedItemIndex()); };
    for (int u = 17; u <= 32; ++u)
        unitBox.addItem ("UNIT # " + juce::String (u), u);
    unitBox.onChange = [this] { proc.setUnitNumber (unitBox.getSelectedId()); };
    outPort.onChange = [this]
    {
        const int i = outPort.getSelectedId() - 2;
        proc.setOutputPort (i >= 0 && i < outDevices.size() ? outDevices[i].identifier : juce::String());
    };
    inPort.onChange = [this]
    {
        const int i = inPort.getSelectedId() - 2;
        proc.setInputPort (i >= 0 && i < inDevices.size() ? inDevices[i].identifier : juce::String());
    };
    for (auto* c : { &modeBox, &partBox, &outPort, &inPort, &unitBox })
        addAndMakeVisible (*c);

    // Common
    nameEditor.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 18.0f, juce::Font::bold));
    nameEditor.setInputRestrictions (d10::toneNameLength);
    nameEditor.onTextChange = [this] { proc.setToneName (nameEditor.getText()); };
    addAndMakeVisible (nameEditor);
    for (auto* c : { &struct12, &struct34 })
    {
        c->addItemList (juce::StringArray::fromTokens (d10::structureChoices, "|", ""), 1);
        c->onChange = [this] { selectPartial (partial); repaint(); };
        addAndMakeVisible (*c);
    }
    envMode.addItemList ({ "NORMAL", "NO SUSTAIN" }, 1);
    addAndMakeVisible (envMode);
    struct12Att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, D10Processor::commonId (0), struct12);
    struct34Att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, D10Processor::commonId (1), struct34);
    envModeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, D10Processor::commonId (2), envMode);
    for (int i = 0; i < 4; ++i)
    {
        mutes[(size_t) i].setButtonText ("P" + juce::String (i + 1));
        mutes[(size_t) i].onClick = [this] { repaint(); };
        addAndMakeVisible (mutes[(size_t) i]);
        muteAtt[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, D10Processor::muteId (i), mutes[(size_t) i]);
    }

    // Patch
    keyMode.addItemList (keyModes, 1);
    for (auto* c : { &upperTone, &lowerTone })
        for (int g = 0; g < 4; ++g)
            for (int n = 0; n < (g == 3 ? 63 : 64); ++n)
                c->addItem (toneItem (g, n), g * 64 + n + 1);
    reverbMode.addItemList (reverbModes, 1);
    for (int i = 1; i <= 8; ++i) reverbTime.addItem ("TIME " + juce::String (i), i);
    for (int i = 0; i <= 7; ++i) reverbLevel.addItem ("LEVEL " + juce::String (i), i + 1);
    auto patchCombo = [this] (juce::ComboBox& c, std::function<void (int)> apply)
    {
        c.onChange = [this, &c, apply] { if (! updatingPatch && c.getSelectedId() > 0) apply (c.getSelectedId()); };
        addAndMakeVisible (c);
    };
    patchCombo (keyMode, [this] (int id) { proc.setPatchValue (po::keyMode, id - 1); });
    patchCombo (upperTone, [this] (int id) { proc.setPatchValue (po::upperGroup, (id - 1) / 64); proc.setPatchValue (po::upperNumber, (id - 1) % 64); });
    patchCombo (lowerTone, [this] (int id) { proc.setPatchValue (po::lowerGroup, (id - 1) / 64); proc.setPatchValue (po::lowerNumber, (id - 1) % 64); });
    patchCombo (reverbMode, [this] (int id) { proc.setPatchValue (po::reverbMode, id - 1); });
    patchCombo (reverbTime, [this] (int id) { proc.setPatchValue (po::reverbTime, id - 1); });
    patchCombo (reverbLevel, [this] (int id) { proc.setPatchValue (po::reverbLevel, id - 1); });
    for (auto* s : { &balance, &patchLevel })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 36, 18);
        s->setRange (0, 100, 1);
        s->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (*s);
    }
    balance.onValueChange = [this] { if (! updatingPatch) proc.setPatchValue (po::balance, (int) balance.getValue()); };
    patchLevel.onValueChange = [this] { if (! updatingPatch) proc.setPatchValue (po::level, (int) patchLevel.getValue()); };
    patchName.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::bold));
    patchName.setColour (juce::Label::textColourId, text);
    addAndMakeVisible (patchName);

    // Library
    libraryModel.owner = this;
    library.setModel (&libraryModel);
    library.setRowHeight (18);
    addAndMakeVisible (library);

    // Programmer
    for (int i = 0; i < numSpots; ++i)
    {
        auto* f = faders.add (new PgSlider (i + 1));
        f->onTouch = [this, i] { touched (i); };
        addAndMakeVisible (f);
    }
    addAndMakeVisible (pcmBox);
    for (auto* b : { &lowerButton, &upperButton, &muteButton, &requestButton, &manualButton })
    {
        b->getProperties().set ("kind", "pg");
        addAndMakeVisible (*b);
    }
    for (int i = 0; i < 4; ++i)
    {
        partialSelect[(size_t) i].getProperties().set ("kind", "pg");
        partialSelect[(size_t) i].onClick = [this, i] { selectPartial (i); };
        addAndMakeVisible (partialSelect[(size_t) i]);
    }
    upperButton.onClick = [this] { if (proc.getMode() == D10Processor::performance) proc.setPart (0); };
    lowerButton.onClick = [this] { if (proc.getMode() == D10Processor::performance) proc.setPart (1); };
    muteButton.onClick = [this]
    {
        if (auto* prm = proc.apvts.getParameter (D10Processor::muteId (partial)))
            prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
    };
    requestButton.onClick = [this] { proc.requestGet(); };
    manualButton.onClick = [this] { proc.sendToUnit(); };

    statusLabel.setColour (juce::Label::textColourId, dim);
    statusLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (statusLabel);

    setSize (designWidth, designHeight);
    refreshPorts();
    selectPartial (0);
    changeListenerCallback (nullptr);
    proc.addChangeListener (this);
    startTimerHz (15);
}

D10Panel::~D10Panel()
{
    proc.removeChangeListener (this);
    library.setModel (nullptr);
    setLookAndFeel (nullptr);
}

int D10Panel::param (const juce::String& id) const
{
    if (auto* v = proc.apvts.getRawParameterValue (id))
        return juce::roundToInt (v->load());
    return 0;
}

int D10Panel::partialParam (int field) const { return param (D10Processor::partialId (partial, field)); }

void D10Panel::selectPartial (int p)
{
    partial = juce::jlimit (0, 3, p);
    if (faders.size() < numSpots)
        return;
    for (int i = 0; i < numSpots; ++i)
        faders[i]->attach (proc.apvts, D10Processor::partialId (partial, d10::findPartialField (spots[i].offset)), spots[i].label);
    lastPcmBank = -1;
    refreshPcmList();
    repaint();
}

void D10Panel::touched (int spot)
{
    if (lastSpot != spot)
    {
        lastSpot = spot;
        repaint (pgBand);
    }
}

void D10Panel::refreshPcmList()
{
    const int bank = (partialParam (d10::findPartialField (pp::waveform)) >> 1) & 1;
    if (bank == lastPcmBank)
        return;
    lastPcmBank = bank;
    pcmAtt.reset();
    pcmBox.clear (juce::dontSendNotification);
    for (int w = 0; w < 128; ++w)
        pcmBox.addItem (juce::String (w + 1) + "  " + d10::pcmName (bank, w), w + 1);
    pcmAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, D10Processor::partialId (partial, d10::findPartialField (pp::pcmWave)), pcmBox);
}

void D10Panel::refreshPorts()
{
    auto fill = [] (juce::ComboBox& box, const juce::Array<juce::MidiDeviceInfo>& devices, const juce::String& current, const juce::String& prefix)
    {
        box.clear (juce::dontSendNotification);
        box.addItem (prefix + "none", 1);
        int selected = 1;
        for (int i = 0; i < devices.size(); ++i)
        {
            box.addItem (prefix + devices[i].name, i + 2);
            if (devices[i].name == current)
                selected = i + 2;
        }
        if (current.isNotEmpty() && selected == 1)
        {
            box.addItem (prefix + current + " (missing)", 999);
            selected = 999;
        }
        box.setSelectedId (selected, juce::dontSendNotification);
    };
    outDevices = juce::MidiOutput::getAvailableDevices();
    inDevices = juce::MidiInput::getAvailableDevices();
    fill (outPort, outDevices, proc.getOutputPortName(), "OUT: ");
    fill (inPort, inDevices, proc.getInputPortName(), "IN: ");
}

void D10Panel::refreshPatch()
{
    const juce::ScopedValueSetter<bool> svs (updatingPatch, true);
    const bool perf = proc.getMode() == D10Processor::performance;
    const bool known = perf && proc.isPatchKnown();
    const auto& pt = proc.getPatch();
    keyMode.setSelectedId (known ? pt[po::keyMode] + 1 : 0, juce::dontSendNotification);
    upperTone.setSelectedId (known ? pt[po::upperGroup] * 64 + pt[po::upperNumber] + 1 : 0, juce::dontSendNotification);
    lowerTone.setSelectedId (known ? pt[po::lowerGroup] * 64 + pt[po::lowerNumber] + 1 : 0, juce::dontSendNotification);
    reverbMode.setSelectedId (known ? pt[po::reverbMode] + 1 : 0, juce::dontSendNotification);
    reverbTime.setSelectedId (known ? pt[po::reverbTime] + 1 : 0, juce::dontSendNotification);
    reverbLevel.setSelectedId (known ? pt[po::reverbLevel] + 1 : 0, juce::dontSendNotification);
    balance.setValue (known ? pt[po::balance] : 50, juce::dontSendNotification);
    patchLevel.setValue (known ? pt[po::level] : 80, juce::dontSendNotification);
    patchName.setText (known ? juce::String (d10::patchName (pt)).trimEnd() : (perf ? "(GET to read the patch)" : "(Multi Timbral mode)"),
                       juce::dontSendNotification);
    for (juce::Component* c : { (juce::Component*) &keyMode, (juce::Component*) &upperTone, (juce::Component*) &lowerTone,
                                (juce::Component*) &reverbMode, (juce::Component*) &reverbTime, (juce::Component*) &reverbLevel,
                                (juce::Component*) &balance, (juce::Component*) &patchLevel })
        c->setEnabled (known);
}

void D10Panel::refreshLibrary()
{
    juce::String signature;
    const auto& user = proc.getUserTones();
    for (const auto& u : user)
        signature << (u.known ? juce::String (d10::toneName (u.tone)) : "-");
    const auto& patches = proc.getUserPatches();
    for (const auto& u : patches)
        signature << (u.known ? juce::String (d10::patchName (u.patch)) : "-");
    juce::Array<juce::File> files;
    proc.getDataFolder().getChildFile ("Tones").findChildFiles (files, juce::File::findFiles, false, "*.syx");
    files.sort();
    for (const auto& f : files)
        signature << f.getFileName();
    const auto banksFolder = proc.getDataFolder().getChildFile ("Banks");
    juce::Array<juce::File> banks;
    banksFolder.findChildFiles (banks, juce::File::findFiles, true, "*.syx;*.SYX;*.mid");
    banks.sort();
    for (const auto& f : banks)
        signature << f.getFullPathName() << f.getLastModificationTime().toMilliseconds();
    if (signature == lastLibrarySignature)
        return;
    lastLibrarySignature = signature;
    libraryModel.rows.clear();
    libraryModel.slots.clear();
    libraryModel.files.clear();
    libraryModel.bank.clear();
    libraryModel.bankTones.clear();
    bool anyUser = false;
    for (int s = 0; s < 64; ++s)
        if (user[(size_t) s].known)
        {
            if (! anyUser) { libraryModel.rows.add ("#INTERNAL i (LAST BACKUP)"); libraryModel.slots.push_back (-1); libraryModel.files.add ({}); }
            anyUser = true;
            libraryModel.rows.add (juce::String (d10::toneRef (2, s)) + " " + juce::String (d10::toneName (user[(size_t) s].tone)));
            libraryModel.slots.push_back (s);
            libraryModel.files.add ({});
        }
    if (! anyUser)
    {
        libraryModel.rows.add ("#INTERNAL i: press BACKUP to list them");
        libraryModel.slots.push_back (-1);
        libraryModel.files.add ({});
    }
    bool anyPatch = false;
    for (int n = 0; n < 128; ++n)
        if (patches[(size_t) n].known)
        {
            if (! anyPatch) { libraryModel.rows.add ("#PATCHES (LAST BACKUP, PERFORMANCE)"); libraryModel.slots.push_back (-1); libraryModel.files.add ({}); }
            anyPatch = true;
            libraryModel.rows.add (juce::String (d10::memoryRef (n)) + " " + juce::String (d10::patchName (patches[(size_t) n].patch)));
            libraryModel.slots.push_back (1000 + n);
            libraryModel.files.add ({});
        }
    libraryModel.rows.add ("#FILES (Documents/D-10 Editor/Tones)");
    libraryModel.slots.push_back (-1);
    libraryModel.files.add ({});
    for (const auto& f : files)
    {
        libraryModel.rows.add (f.getFileNameWithoutExtension());
        libraryModel.slots.push_back (-1);
        libraryModel.files.add (f);
    }
    // Banks from the net (D-10 / D-20 / D-110 dumps, MT-32 timbre banks): every tone, to audition.
    libraryModel.rows.add (banks.isEmpty() ? "#BANKS: put .syx banks in Documents/D-10 Editor/Banks" : "#BANKS (Documents/D-10 Editor/Banks)");
    libraryModel.slots.push_back (-1);
    libraryModel.files.add ({});
    for (const auto& f : banks)
    {
        const auto tones = D10Processor::readBank (f);
        libraryModel.rows.add ("#" + f.getFileNameWithoutExtension().toUpperCase() + "  (" + juce::String ((int) tones.size()) + " tones)");
        libraryModel.slots.push_back (-1);
        libraryModel.files.add ({});
        for (const auto& t : tones)
        {
            libraryModel.rows.add (t.ref + " " + juce::String (d10::toneName (t.tone)));
            libraryModel.slots.push_back (-1);
            libraryModel.files.add ({});
            libraryModel.bank.resize ((size_t) libraryModel.rows.size() - 1, -1);
            libraryModel.bank.push_back ((int) libraryModel.bankTones.size());
            libraryModel.bankTones.push_back (t);
        }
    }
    libraryModel.bank.resize ((size_t) libraryModel.rows.size(), -1);
    library.updateContent();
    library.repaint();
}

void D10Panel::LibraryModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= rows.size())
        return;
    const auto s = rows[row];
    if (s.startsWith ("#"))
    {
        g.setColour (dim);
        g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
        g.drawText (s.substring (1), 6, 0, w - 8, h, juce::Justification::bottomLeft, true);
        return;
    }
    if (selected)
    {
        g.setColour (juce::Colour (0xff3a3b40));
        g.fillRoundedRectangle (2.0f, 1.0f, (float) w - 4.0f, (float) h - 2.0f, 2.0f);
    }
    g.setColour (selected ? juce::Colours::white : juce::Colour (0xffcfcfca));
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain));
    g.drawText (s, 8, 0, w - 10, h, juce::Justification::centredLeft, true);
}

void D10Panel::LibraryModel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (row < 0 || row >= rows.size() || owner == nullptr)
        return;
    if ((size_t) row < bank.size() && bank[(size_t) row] >= 0)
    {
        const auto& b = bankTones[(size_t) bank[(size_t) row]];
        owner->proc.loadTone (b.tone, "bank tone " + b.ref);
    }
    else if (rows[row].startsWith ("#BANKS"))
    {
        const auto folder = owner->proc.getDataFolder().getChildFile ("Banks");
        folder.createDirectory();
        folder.startAsProcess();
    }
    else if (slots[(size_t) row] >= 1000)
        owner->proc.selectPatch (slots[(size_t) row] - 1000);
    else if (slots[(size_t) row] >= 0)
        owner->proc.loadUserTone (slots[(size_t) row]);
    else if (files[row].existsAsFile())
        owner->proc.loadSyx (files[row]);
}

void D10Panel::showWriteDialog()
{
    auto* w = new juce::AlertWindow ("WRITE", "The D-10 stores the tone in edit (or the patch) in its internal memory.\n"
                                              "The slot is read first and kept in Documents/D-10 Editor/Before write.\n"
                                              "Memory Protect must be off on the unit.", juce::MessageBoxIconType::WarningIcon);
    juce::StringArray tones;
    const auto& user = proc.getUserTones();
    for (int s = 0; s < 64; ++s)
        tones.add (juce::String (d10::toneRef (2, s)) + (user[(size_t) s].known ? "  " + juce::String (d10::toneName (user[(size_t) s].tone)) : juce::String()));
    w->addComboBox ("tone", tones, "Tone slot");
    const bool perf = proc.getMode() == D10Processor::performance && proc.isPatchKnown();
    if (perf)
    {
        juce::StringArray patches;
        for (int n = 0; n < 128; ++n)
            patches.add (d10::memoryRef (n));
        w->addComboBox ("patch", patches, "Patch number");
        w->addButton ("WRITE PATCH", 2);
    }
    w->addButton ("WRITE TONE", 1);
    w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int result)
    {
        if (result == 1)
            proc.writeTone (w->getComboBoxComponent ("tone")->getSelectedItemIndex());
        else if (result == 2)
            proc.writePatch (w->getComboBoxComponent ("patch")->getSelectedItemIndex());
    }), true);
}

void D10Panel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    const auto s = proc.takeStatus();
    if (s.isNotEmpty())
        statusLabel.setText (s, juce::dontSendNotification);
    if (browser.isVisible())
        browser.repaint();
    if (systemPanel.isVisible())
        systemPanel.refresh();
    if (! nameEditor.hasKeyboardFocus (true))
        nameEditor.setText (proc.getToneName(), juce::dontSendNotification);
    modeBox.setSelectedItemIndex (proc.getMode(), juce::dontSendNotification);
    partBox.clear (juce::dontSendNotification);
    if (proc.getMode() == D10Processor::performance)
        partBox.addItemList ({ "UPPER", "LOWER" }, 1);
    else
        for (int i = 1; i <= 8; ++i)
            partBox.addItem ("PART " + juce::String (i), i);
    partBox.setSelectedItemIndex (proc.getPart(), juce::dontSendNotification);
    unitBox.setSelectedId (proc.getUnitNumber(), juce::dontSendNotification);
    refreshPatch();
    refreshLibrary();
    lastPcmBank = -1;
    refreshPcmList();
    repaint();
}

void D10Panel::timerCallback()
{
    refreshPcmList();
    if (--portRefreshCountdown <= 0)
    {
        portRefreshCountdown = 45;
        const auto outs = juce::MidiOutput::getAvailableDevices();
        const auto ins = juce::MidiInput::getAvailableDevices();
        if (outs != outDevices || ins != inDevices)
            refreshPorts();
    }
    // Synth-only faders are dimmed on a PCM partial, the PCM wave number on a synth partial.
    const auto tone = proc.getTone();
    const bool pcm = d10::isPcmPartial (tone, partial);
    for (int i = 0; i < numSpots; ++i)
    {
        const bool off = pcm ? synthOnly (spots[i].offset) : spots[i].offset == pp::pcmWave;
        faders[i]->setEnabled (! off);
        faders[i]->setAlpha (off ? 0.35f : 1.0f);
    }
    pcmBox.setEnabled (pcm);
    const bool perf = proc.getMode() == D10Processor::performance;
    lowerButton.setEnabled (perf);
    upperButton.setEnabled (perf);
    repaint (0, 0, getWidth(), 220);
    repaint (pgBand);
    repaint (pgArea.getX(), pgArea.getY(), pgColW * 10, pgRowH);
}

//==============================================================================
// Layout

void D10Panel::resized()
{
    if (faders.isEmpty())
        return;
    auto r = getLocalBounds();
    r.removeFromTop (178);
    auto bar = r.removeFromTop (44).reduced (12, 8);
    for (auto* b : { &browserButton, &getButton, &sendButton, &undoButton, &loadButton, &saveButton, &backupButton, &writeButton })
    {
        b->setBounds (bar.removeFromLeft (b == &undoButton ? 56 : (b == &writeButton ? 80 : (b == &getButton || b == &sendButton ? 100 : 82))));
        bar.removeFromLeft (6);
    }
    unitBox.setBounds (bar.removeFromRight (100));
    bar.removeFromRight (6);
    inPort.setBounds (bar.removeFromRight (150));
    bar.removeFromRight (6);
    outPort.setBounds (bar.removeFromRight (150));
    bar.removeFromRight (10);
    partBox.setBounds (bar.removeFromRight (90));
    bar.removeFromRight (6);
    modeBox.setBounds (bar.removeFromRight (140));

    statusLabel.setBounds (r.removeFromBottom (26).reduced (12, 3));

    auto side = r.removeFromLeft (300).reduced (14, 12);
    // Common box
    side.removeFromTop (18);
    auto common = side.removeFromTop (230).reduced (10);
    nameEditor.setBounds (common.removeFromTop (34));
    common.removeFromTop (8);
    auto structs = common.removeFromTop (100);
    struct12.setBounds (structs.removeFromLeft (structs.getWidth() / 2 - 4).removeFromBottom (24));
    structs.removeFromLeft (8);
    struct34.setBounds (structs.removeFromBottom (24));
    common.removeFromTop (8);
    envMode.setBounds (common.removeFromTop (24).withTrimmedLeft (90));
    common.removeFromTop (8);
    auto muteRow = common.removeFromTop (24).withTrimmedLeft (90);
    const int muteW = muteRow.getWidth() / 4;
    for (auto& m : mutes)
        m.setBounds (muteRow.removeFromLeft (muteW));
    side.removeFromTop (12 + 18);
    // Patch box
    auto patchBox = side.removeFromTop (236).reduced (10);
    patchName.setBounds (patchBox.removeFromTop (22));
    auto row = [&patchBox] (int h = 24) { auto x = patchBox.removeFromTop (h).withTrimmedLeft (84); patchBox.removeFromTop (4); return x; };
    keyMode.setBounds (row());
    upperTone.setBounds (row());
    lowerTone.setBounds (row());
    reverbMode.setBounds (row());
    auto rv = row();
    reverbTime.setBounds (rv.removeFromLeft (rv.getWidth() / 2 - 2));
    reverbLevel.setBounds (rv.withTrimmedLeft (4));
    balance.setBounds (row (22));
    patchLevel.setBounds (row (22));
    side.removeFromTop (12 + 18);
    library.setBounds (side.reduced (6));

    // Programmer: LCD band on top, then three rows of faders on a 23-column grid.
    auto main = r.reduced (16, 10);
    pgBand = main.removeFromTop (78);
    pgLcd = juce::Rectangle<int> (pgBand.getX() + 14, pgBand.getY() + 10, 380, 54);
    main.removeFromTop (6);
    pgArea = main;
    browser.setBounds (pgBand.getUnion (pgArea));
    systemPanel.setBounds (pgBand.getUnion (pgArea));
    pgColW = main.getWidth() / 23;
    pgRowH = main.getHeight() / 3;
    const int gridX = main.getRight() - pgColW * 23;
    for (int i = 0; i < numSpots; ++i)
        faders[i]->setBounds (gridX + spots[i].col * pgColW, main.getY() + spots[i].row * pgRowH + 22, pgColW, pgRowH - 30);

    // Buttons left of row 1, as on the PG-1000.
    const int bx = main.getX() + 14, by = main.getY() + 34;
    upperButton.setBounds (bx, by, 64, 22);
    lowerButton.setBounds (bx + 72, by, 64, 22);
    muteButton.setBounds (bx + 176, by, 64, 22);
    for (int i = 0; i < 4; ++i)
        partialSelect[(size_t) i].setBounds (bx + i * 72, by + 64, 64, 22);
    pcmBox.setBounds (bx, by + 128, gridX + 10 * pgColW - bx - 24, 24);
    // PARAMETER REQUEST / MANUAL left of row 3.
    requestButton.setBounds (bx + 20, main.getY() + 2 * pgRowH + 46, 64, 22);
    manualButton.setBounds (bx + 20, main.getY() + 2 * pgRowH + 112, 64, 22);
}

//==============================================================================
// Painting

void D10Panel::paintProgrammer (juce::Graphics& g)
{
    const juce::Colour ink { 0xffeeeee8 }, body { 0xff121213 };
    const auto tone = proc.getTone();
    const bool pcm = d10::isPcmPartial (tone, partial);
    const bool perf = proc.getMode() == D10Processor::performance;

    // Glossy black body.
    auto all = pgBand.getUnion (pgArea).expanded (16, 10);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1d1f), 0, (float) all.getY(), body, 0, (float) all.getBottom(), false));
    g.fillRect (all);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.fillRect (all.removeFromTop (2));

    // Display band: LCD on the left, logo on the right.
    auto lcdR = pgLcd.toFloat();
    g.setColour (juce::Colour (0xff050505));
    g.fillRoundedRectangle (lcdR.expanded (5.0f), 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffbcd650), 0, lcdR.getY(), juce::Colour (0xff97b532), 0, lcdR.getBottom(), false));
    g.fillRect (lcdR);
    juce::String l1, l2;
    if (lastSpot >= 0)
    {
        const auto& sp = spots[lastSpot];
        const int field = d10::findPartialField (sp.offset);
        const int v = partialParam (field);
        l1 << "P" << (partial + 1) << " " << groupOf (lastSpot) << " " << juce::String (sp.label).removeCharacters (" ");
        if (sp.offset == pp::pcmWave)
            l2 << (v + 1) << " " << d10::pcmName ((partialParam (d10::findPartialField (pp::waveform)) >> 1) & 1, v);
        else
            l2 = d10::display (d10::partialFields()[(size_t) field], v);
    }
    else
    {
        l1 << (perf ? (proc.getPart() == 0 ? "UPPER" : "LOWER") : "PART " + juce::String (proc.getPart() + 1))
           << "  PARTIAL " << (partial + 1) << (pcm ? " PCM" : " SYN");
        l2 = proc.getToneName();
    }
    g.setColour (lcdInk);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 19.0f, juce::Font::bold));
    g.drawText (l1.substring (0, 24), lcdR.reduced (10, 4).removeFromTop (lcdR.getHeight() * 0.5f - 2), juce::Justification::centredLeft, false);
    g.drawText (l2.substring (0, 24), lcdR.reduced (10, 4).removeFromBottom (lcdR.getHeight() * 0.5f - 2), juce::Justification::centredLeft, false);
    // Partial indicators printed under the LCD.
    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
    for (int i = 0; i < 4; ++i)
    {
        auto t = juce::Rectangle<float> (lcdR.getX() + 40.0f + (float) i * 80.0f, lcdR.getBottom() + 5.0f, 40.0f, 10.0f);
        g.setColour (i == partial ? ink : dim);
        g.drawText ("P" + juce::String (i + 1), t, juce::Justification::centred, false);
        if (i == partial)
            g.fillRect (t.getCentreX() - 10.0f, t.getBottom() + 1.0f, 20.0f, 1.5f);
    }
    {
        auto logo = pgBand.toFloat().withTrimmedLeft (pgLcd.getRight() - pgBand.getX() + 40.0f).reduced (8.0f, 6.0f);
        juce::GlyphArrangement ga;
        ga.addLineOfText (juce::FontOptions (54.0f, juce::Font::bold), "LA-10 PG", 0, 0);
        juce::Path path;
        ga.createPath (path);
        const auto pb = path.getBounds();
        path.applyTransform (juce::AffineTransform::translation (logo.getRight() - pb.getRight(), logo.getBottom() - 4.0f - pb.getBottom()));
        g.setColour (ink);
        g.strokePath (path, juce::PathStrokeType (1.6f));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold | juce::Font::italic));
        g.drawText ("LINEAR  SYNTHESIZER  PROGRAMMER", juce::Rectangle<float> (path.getBounds().getX() - 260.0f, path.getBounds().getY() - 2.0f, 250.0f, 14.0f),
                    juce::Justification::centredRight, false);
    }

    // Stepped frame around the faders, white rule like the printed panel.
    const float gx = (float) (pgArea.getRight() - pgColW * 23), cw = (float) pgColW, rh = (float) pgRowH;
    const float y0 = (float) pgArea.getY(), right = (float) pgArea.getRight() + 4.0f;
    juce::Path frame;
    frame.startNewSubPath (gx + 10 * cw - 6.0f, y0);
    frame.lineTo (right, y0);
    frame.lineTo (right, y0 + 3 * rh);
    frame.lineTo (gx + 3 * cw - 6.0f, y0 + 3 * rh);
    frame.lineTo (gx + 3 * cw - 6.0f, y0 + 2 * rh);
    frame.lineTo (gx - 6.0f, y0 + 2 * rh);
    frame.lineTo (gx - 6.0f, y0 + rh);
    frame.lineTo (gx + 10 * cw - 6.0f, y0 + rh);
    frame.closeSubPath();
    g.setColour (ink.withAlpha (0.75f));
    g.strokePath (frame, juce::PathStrokeType (1.2f));

    // Group boxes above each run of faders.
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    for (const auto& gr : groups)
    {
        auto box = juce::Rectangle<float> (gx + (float) gr.col * cw + 3.0f, y0 + (float) gr.row * rh + 5.0f, (float) gr.count * cw - 6.0f, 13.0f);
        const bool dimmed = pcm && (juce::String (gr.name) == "TVF" || (juce::String (gr.name) == "TVF ENV"));
        g.setColour (ink.withAlpha (dimmed ? 0.3f : 0.9f));
        g.drawRect (box, 1.0f);
        g.drawText (gr.name, box, juce::Justification::centred, false);
    }

    // Button captions.
    auto caption = [&g, ink] (juce::Rectangle<int> b, const juce::String& above, const juce::String& below)
    {
        g.setColour (ink);
        g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
        if (above.isNotEmpty())
            g.drawText (above, b.withY (b.getY() - 14).withHeight (12).expanded (12, 0), juce::Justification::centred, false);
        if (below.isNotEmpty())
            g.drawText (below, b.withY (b.getBottom() + 2).withHeight (12).expanded (12, 0), juce::Justification::centred, false);
    };
    caption (upperButton.getBounds(), "UPPER", "");
    caption (lowerButton.getBounds(), "LOWER", "");
    caption (upperButton.getBounds().getUnion (lowerButton.getBounds()).translated (0, -14), "COMMON SELECT", "");
    caption (muteButton.getBounds(), "PARTIAL", "MUTE");
    for (int i = 0; i < 4; ++i)
        caption (partialSelect[(size_t) i].getBounds(), "", juce::String (i + 1));
    caption (partialSelect[0].getBounds().getUnion (partialSelect[3].getBounds()), "PARTIAL SELECT", "");
    caption (pcmBox.getBounds(), "PCM WAVE  (BANK FROM WF)", "");
    caption (requestButton.getBounds().translated (0, -12), "PARAMETER", "");
    caption (requestButton.getBounds(), "REQUEST", "GET");
    caption (manualButton.getBounds(), "MANUAL", "SEND");

}

void D10Panel::paintStructure (juce::Graphics& g, juce::Rectangle<float> r, int value)
{
    const auto s = d10::structure (value);
    const auto a = juce::Colour (s.firstPcm ? pcm : synth), b = juce::Colour (s.secondPcm ? pcm : synth);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    const float y1 = r.getY() + r.getHeight() * 0.28f, y2 = r.getY() + r.getHeight() * 0.72f, ym = r.getCentreY();
    const float x0 = r.getX() + 4, x1 = r.getX() + 18, xm = r.getCentreX(), x2 = r.getRight() - 6;
    g.setColour (a); g.drawText (s.firstPcm ? "P" : "S", juce::Rectangle<float> (x0, y1 - 8, 14, 16), juce::Justification::centred);
    g.setColour (b); g.drawText (s.secondPcm ? "P" : "S", juce::Rectangle<float> (x0, y2 - 8, 14, 16), juce::Justification::centred);
    g.setColour (juce::Colour (0xffcfcfca));
    juce::Path p;
    if (s.pairing == d10::Structure::stereo)
    {
        p.startNewSubPath (x1, y1); p.lineTo (x2, y1);
        p.startNewSubPath (x1, y2); p.lineTo (x2, y2);
        g.strokePath (p, juce::PathStrokeType (1.6f));
        return;
    }
    p.startNewSubPath (x1, y1); p.lineTo (xm, y1); p.lineTo (xm, ym);
    p.startNewSubPath (x1, y2); p.lineTo (xm, y2); p.lineTo (xm, ym);
    p.startNewSubPath (xm, ym); p.lineTo (x2, ym);
    g.strokePath (p, juce::PathStrokeType (1.6f));
    const bool isRing = s.pairing != d10::Structure::mixed;
    const auto box = juce::Rectangle<float> (xm - 9, ym - 8, 18, 16);
    g.setColour (juce::Colour (0xff151618));
    g.fillRect (box);
    g.setColour (isRing ? ring : juce::Colour (0xffcfcfca));
    g.drawRect (box, 1.4f);
    g.drawText (isRing ? "R" : "+", box, juce::Justification::centred);
    if (s.pairing == d10::Structure::ringMix)
    {
        // Partial 1 also goes to the output beside the ring modulator.
        g.setColour (juce::Colour (0xffcfcfca).withAlpha (0.6f));
        g.drawLine (xm - 20, y1, xm - 20, y1 - 6);
        g.drawLine (xm - 20, y1 - 6, x2 - 12, y1 - 6);
        g.drawLine (x2 - 12, y1 - 6, x2 - 12, ym);
    }
}

void D10Panel::paintFront (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff27282b), 0, (float) area.getY(), juce::Colour (0xff19191b), 0, (float) area.getBottom(), false));
    g.fillRect (area);
    g.setColour (juce::Colours::black);
    g.fillRect (area.removeFromBottom (3));
    auto r = area.reduced (18, 14);

    // Brand (no maker's mark: the editor's own name)
    auto brand = r.removeFromLeft (200);
    g.setColour (text);
    g.setFont (juce::FontOptions (40.0f, juce::Font::bold));
    g.drawText ("LA-10", brand.withTrimmedBottom (40), juce::Justification::bottomLeft, false);
    g.setColour (dim);
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    g.drawText ("MULTI TIMBRAL", brand.withTrimmedBottom (24).removeFromBottom (14), juce::Justification::bottomLeft, false);
    g.drawText ("LINEAR SYNTHESIZER EDITOR", brand.withTrimmedBottom (10).removeFromBottom (14), juce::Justification::bottomLeft, false);

    // Two sliders (volume, value)
    auto sliders = r.removeFromLeft (100);
    for (int i = 0; i < 2; ++i)
    {
        auto s = sliders.removeFromLeft (46);
        auto track = juce::Rectangle<float> ((float) s.getCentreX() - 4, (float) s.getY() + 16, 8, 100);
        g.setColour (juce::Colour (0xff070707));
        g.fillRoundedRectangle (track, 3.0f);
        const float y = track.getY() + (i == 0 ? 26.0f : 50.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5b5c61), 0, y, juce::Colour (0xff2c2d30), 0, y + 14, false));
        g.fillRoundedRectangle (track.getCentreX() - 15, y, 30, 14, 2.0f);
        g.setColour (juce::Colour (0xffdddddd));
        g.fillRect (track.getCentreX() - 15, y, 30.0f, 2.0f);
        g.setColour (dim);
        g.drawText (i == 0 ? "VOLUME" : "VALUE", s.withTop (s.getBottom() - 14), juce::Justification::centred, false);
    }

    // LCD: what the editor holds
    r.removeFromLeft (14);
    auto lcdArea = r.removeFromLeft (380).withHeight (70).translated (0, 8).toFloat();
    g.setColour (juce::Colour (0xff0a0a0a));
    g.fillRoundedRectangle (lcdArea, 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffbfd84e), 0, lcdArea.getY(), juce::Colour (0xff9fbf33), 0, lcdArea.getBottom(), false));
    g.fillRoundedRectangle (lcdArea.reduced (4.0f), 2.0f);
    const bool perf = proc.getMode() == D10Processor::performance;
    juce::String line1 = perf ? (proc.getPart() == 0 ? "Upper" : "Lower") : "Part " + juce::String (proc.getPart() + 1);
    if (perf && proc.isPatchKnown())
    {
        const auto& pt = proc.getPatch();
        const int g0 = proc.getPart() == 0 ? pt[po::upperGroup] : pt[po::lowerGroup];
        const int n0 = proc.getPart() == 0 ? pt[po::upperNumber] : pt[po::lowerNumber];
        line1 << ":" << juce::String (d10::toneRef (g0, n0));
    }
    line1 = line1.paddedRight (' ', 12) + (proc.isSoundKnown() ? "LIVE" : "----");
    juce::String partials;
    for (int i = 0; i < 4; ++i)
        partials << (mutes[(size_t) i].getToggleState() ? juce::String (i + 1) : "_");
    const auto line2 = proc.getToneName().paddedRight (' ', 12) + partials;
    g.setColour (lcdInk);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 22.0f, juce::Font::bold));
    g.drawText (line1, lcdArea.reduced (16, 8).removeFromTop (26), juce::Justification::centredLeft, false);
    g.drawText (line2, lcdArea.reduced (16, 8).removeFromBottom (26), juce::Justification::centredLeft, false);

    // Panel buttons under the LCD: PERFORM and MULTI choose the mode, the others are decoration.
    frontKeys.clear();
    auto keys = juce::Rectangle<float> (lcdArea.getX(), lcdArea.getBottom() + 14, 380, 22);
    const char* names[] = { "PERFORM", "MULTI", "EDIT", "TUNE/FUNC", "MIDI", "COMPARE", "WRITE" };
    const float kw = (keys.getWidth() - 6 * 6) / 7.0f;
    for (int i = 0; i < 7; ++i)
    {
        auto k = keys.removeFromLeft (kw);
        keys.removeFromLeft (6);
        const bool light = i < 2;
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (k.translated (0, 2), 2.0f);
        g.setColour (i == 6 ? juce::Colour (0xffd8705e) : (light ? juce::Colour (0xffdcdcd6) : juce::Colour (0xff35363a)));
        g.fillRoundedRectangle (k, 2.0f);
        g.setColour (light || i == 6 ? juce::Colour (0xff1b1b1b) : juce::Colour (0xffeeeeee));
        g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
        g.drawText (names[i], k, juce::Justification::centred, false);
        if (i < 2)
            frontKeys.push_back ({ k, i == 0 ? "perform" : "multi" });
        if (i == 3 || i == 4)
            frontKeys.push_back ({ k, i == 3 ? "tune" : "midi" });
        if (light)
        {
            const bool on = (i == 0) == perf;
            g.setColour (on ? red : juce::Colour (0xff3a1210));
            g.fillEllipse (k.getCentreX() - 3, k.getY() - 9, 6, 6);
        }
    }

    // Bank / number buttons
    r.removeFromLeft (20);
    auto bank = r.removeFromLeft (360).toFloat();
    g.setColour (juce::Colour (0xff6a6c72));
    g.drawRect (bank, 1.0f);
    g.setColour (dim);
    g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
    g.drawText ("BANK", bank.reduced (8, 4).removeFromTop (10), juce::Justification::centredLeft, false);
    g.drawText ("NUMBER", bank.reduced (8, 4).removeFromTop (10), juce::Justification::centredRight, false);
    {
        const auto sel = "PATCH " + juce::String (patchGroup == 0 ? "A" : "B") + juce::String (patchBank)
                         + (patchNumber > 0 ? juce::String (patchNumber) : juce::String ("-"));
        g.setColour (text);
        g.drawText (sel, bank.reduced (8, 4).removeFromTop (10), juce::Justification::centred, false);
    }
    auto grid = bank.reduced (8, 20);
    const float bw = (grid.getWidth() - 7 * 6) / 8.0f, bh = 20.0f;
    for (int row = 0; row < 2; ++row)
        for (int c = 0; c < 8; ++c)
        {
            auto k = juce::Rectangle<float> (grid.getX() + c * (bw + 6), grid.getY() + row * (bh + 10), bw, bh);
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (k.translated (0, 2), 2.0f);
            g.setColour (juce::Colour (0xffdcdcd6));
            g.fillRoundedRectangle (k, 2.0f);
            g.setColour (juce::Colour (0xff1b1b1b));
            const int value = (c % 4) + 1 + row * 4;
            g.drawText (juce::String (value), k, juce::Justification::centred, false);
            const bool isBank = c < 4;
            frontKeys.push_back ({ k, (isBank ? "bank" : "number") + juce::String (value) });
            const bool on = isBank ? value == patchBank : value == patchNumber;
            g.setColour (on ? red : juce::Colour (0xff3a1210).withAlpha (0.0f));
            g.fillEllipse (k.getRight() - 8, k.getY() + 3, 5, 5);
        }
    const char* lower[] = { "A / B", "INT / CARD", "UPPER", "LOWER" };
    for (int i = 0; i < 4; ++i)
    {
        auto k = juce::Rectangle<float> (grid.getX() + i * 2 * (bw + 6), grid.getY() + 2 * (bh + 10), bw * 2 + 6, bh);
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (k.translated (0, 2), 2.0f);
        g.setColour (juce::Colour (0xff35363a));
        g.fillRoundedRectangle (k, 2.0f);
        g.setColour (juce::Colour (0xffeeeeee));
        g.drawText (lower[i], k, juce::Justification::centred, false);
        if (i != 1)
            frontKeys.push_back ({ k, i == 0 ? "ab" : (i == 2 ? "upper" : "lower") });
        if (i == 0)
        {
            g.setColour (red);
            g.drawText (patchGroup == 0 ? "A" : "B", k.withTrimmedLeft (k.getWidth() - 16), juce::Justification::centred, false);
        }
        if (perf && i >= 2)
        {
            g.setColour ((i - 2) == proc.getPart() ? red : juce::Colour (0xff3a1210));
            g.fillEllipse (k.getRight() - 10, k.getCentreY() - 3, 6, 6);
        }
    }

    // LA block diagram, printed on the panel
    r.removeFromLeft (20);
    auto la = r.toFloat();
    g.setColour (juce::Colour (0xff6a6c72));
    g.drawRect (la, 1.0f);
    g.setColour (dim);
    g.drawText ("LA SYNTHESIS  -  PARTIAL", la.reduced (8, 4).removeFromTop (10), juce::Justification::centredLeft, false);
    auto d = la.reduced (12, 22);
    const float bx = 44, by = 26, step = (d.getWidth() - bx) / 3.0f;
    g.setColour (juce::Colour (0xffcfcfca));
    const char* blocks[] = { "WG", "TVF", "TVA" };
    const char* envs[] = { "P-ENV", "TVF ENV", "TVA ENV" };
    for (int i = 0; i < 3; ++i)
    {
        auto b = juce::Rectangle<float> (d.getX() + i * step, d.getY() + 30, bx, by);
        g.drawRect (b, 1.2f);
        g.drawText (blocks[i], b, juce::Justification::centred, false);
        auto e = juce::Rectangle<float> (b.getX(), d.getBottom() - 20, bx, 18);
        g.drawRect (e, 1.2f);
        g.drawText (envs[i], e, juce::Justification::centred, false);
        g.drawLine (b.getCentreX(), e.getY(), b.getCentreX(), b.getBottom(), 1.2f);
        g.drawLine (b.getRight(), b.getCentreY(), b.getRight() + step - bx, b.getCentreY(), 1.2f);
    }
    auto lfo = juce::Rectangle<float> (d.getX(), d.getY(), bx, 18);
    g.drawRect (lfo, 1.2f);
    g.drawText ("LFO", lfo, juce::Justification::centred, false);
    g.drawLine (lfo.getCentreX(), lfo.getBottom(), lfo.getCentreX(), d.getY() + 30, 1.2f);
}

void D10Panel::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    for (const auto& [area, id] : frontKeys)
    {
        if (! area.contains (pos))
            continue;
        if (id == "perform") proc.setMode (D10Processor::performance);
        else if (id == "multi") proc.setMode (D10Processor::multi);
        else if (id == "upper") proc.setPart (0);
        else if (id == "lower") proc.setPart (1);
        else if (id == "ab") patchGroup = 1 - patchGroup;
        else if (id == "tune")
        {
            browser.setVisible (false);
            browserButton.setToggleState (false, juce::dontSendNotification);
            systemPanel.setVisible (! systemPanel.isVisible());
            if (systemPanel.isVisible())
            {
                systemPanel.toFront (false);
                systemPanel.refresh();
                if (! proc.isSystemKnown())
                    proc.requestSystem();
            }
            repaint();
        }
        else if (id == "midi")
            statusLabel.setText ("MIDI settings (channels, Unit #, program change) are not reachable by SysEx on the D-10: set them on its panel",
                                 juce::dontSendNotification);
        else if (id.startsWith ("bank")) { patchBank = id.getTrailingIntValue(); patchNumber = 0; }
        else if (id.startsWith ("number"))
        {
            patchNumber = id.getTrailingIntValue();
            proc.selectPatch (patchGroup * 64 + (patchBank - 1) * 8 + (patchNumber - 1));
        }
        repaint (0, 0, getWidth(), 178);
        return;
    }
}

void D10Panel::paint (juce::Graphics& g)
{
    g.fillAll (panel);
    paintFront (g, getLocalBounds().removeFromTop (178));
    auto bar = getLocalBounds().withTrimmedTop (178).removeFromTop (44);
    g.setColour (juce::Colour (0xff111214));
    g.fillRect (bar);

    // Side column
    auto side = getLocalBounds().withTrimmedTop (222).withTrimmedBottom (26).removeFromLeft (300);
    g.setColour (face);
    g.fillRect (side);
    g.setColour (juce::Colours::black);
    g.drawVerticalLine (side.getRight() - 1, (float) side.getY(), (float) side.getBottom());
    auto s = side.reduced (14, 12);
    auto heading = [&g] (juce::Rectangle<int> r, const juce::String& t)
    {
        g.setColour (dim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (t, r, juce::Justification::centredLeft, false);
    };
    auto box = [&g] (juce::Rectangle<int> r)
    {
        g.setColour (card);
        g.fillRoundedRectangle (r.toFloat(), 4.0f);
        g.setColour (line);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 4.0f, 1.0f);
    };
    heading (s.removeFromTop (18), "TONE  -  COMMON");
    auto commonBox = s.removeFromTop (230);
    box (commonBox);
    {
        auto c = commonBox.reduced (10);
        c.removeFromTop (42);
        auto structs = c.removeFromTop (100);
        auto s1 = structs.removeFromLeft (structs.getWidth() / 2 - 4);
        structs.removeFromLeft (8);
        for (auto [area, label, id] : { std::tuple { s1, "STRUCTURE 1 & 2", 0 }, std::tuple { structs, "STRUCTURE 3 & 4", 1 } })
        {
            g.setColour (juce::Colour (0xff151618));
            g.fillRoundedRectangle (area.toFloat(), 3.0f);
            g.setColour (dim);
            g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
            g.drawText (label, area.removeFromTop (16), juce::Justification::centred, false);
            paintStructure (g, area.withTrimmedBottom (26).toFloat().reduced (2, 0), param (D10Processor::commonId (id)));
        }
        c.removeFromTop (8);
        g.setColour (text);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("ENV MODE", c.removeFromTop (24), juce::Justification::centredLeft, false);
        c.removeFromTop (8);
        g.drawText ("PARTIALS ON", c.removeFromTop (24), juce::Justification::centredLeft, false);
    }
    s.removeFromTop (12);
    heading (s.removeFromTop (18), "PATCH  (PERFORMANCE MODE)");
    auto patchBox = s.removeFromTop (236);
    box (patchBox);
    {
        auto c = patchBox.reduced (10);
        c.removeFromTop (22);
        g.setColour (text);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        for (auto* label : { "KEY MODE", "UPPER", "LOWER", "REVERB", "REV T / L", "BALANCE", "LEVEL" })
        {
            g.drawText (label, c.removeFromTop (juce::String (label) == "BALANCE" || juce::String (label) == "LEVEL" ? 22 : 24), juce::Justification::centredLeft, false);
            c.removeFromTop (4);
        }
    }
    s.removeFromTop (12);
    heading (s.removeFromTop (18), "LIBRARY  (DOUBLE-CLICK TO LOAD)");
    box (s);

    paintProgrammer (g);

    g.setColour (juce::Colour (0xff0f1012));
    g.fillRect (getLocalBounds().removeFromBottom (26));
}

void D10Panel::paintOverChildren (juce::Graphics& g)
{
    const auto tone = proc.getTone();
    const bool perf = proc.getMode() == D10Processor::performance;
    // LEDs: partial select shows the partial in edit, mute shows whether it sounds, common select the part.
    auto led = [&g] (juce::Rectangle<int> b, bool on)
    {
        g.setColour (on ? red : juce::Colour (0xff3a1210));
        g.fillEllipse ((float) b.getRight() - 12.0f, (float) b.getCentreY() - 3.0f, 6.0f, 6.0f);
    };
    if (! browser.isVisible() && ! systemPanel.isVisible())   // the programmer is under these windows
    {
        for (int i = 0; i < 4; ++i)
            led (partialSelect[(size_t) i].getBounds(), i == partial);
        led (muteButton.getBounds(), (tone[d10::common::mute] >> partial) & 1);
        led (upperButton.getBounds(), perf && proc.getPart() == 0);
        led (lowerButton.getBounds(), perf && proc.getPart() == 1);
    }

    // MIDI activity lamps in the toolbar.
    auto lamp = [&g] (float x, bool on, const juce::String& t)
    {
        g.setColour (on ? juce::Colour (0xff59c255) : juce::Colour (0xff23361f));
        g.fillEllipse (x, 178 + 18, 8, 8);
        g.setColour (dim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (t, juce::Rectangle<float> (x + 11, 178 + 14, 24, 16), juce::Justification::centredLeft, false);
    };
    const float lx = (float) modeBox.getX() - 80;
    lamp (lx, proc.midiInActivity.exchange (false), "IN");
    lamp (lx + 38, proc.midiOutActivity.exchange (false), "OUT");
}

//==============================================================================
D10Editor::D10Editor (D10Processor& p) : AudioProcessorEditor (&p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, D10Panel::designWidth, D10Panel::designHeight);
    const double aspect = (double) D10Panel::designWidth / D10Panel::designHeight;
    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (aspect);
        c->setSizeLimits (1000, juce::roundToInt (1000 / aspect), 2400, juce::roundToInt (2400 / aspect));
    }
    const int w = juce::jlimit (1000, 2400, p.getEditorWidth());
    setSize (w, juce::roundToInt (w / aspect));
}

void D10Editor::paint (juce::Graphics& g) { g.fillAll (juce::Colours::black); }

void D10Editor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) D10Panel::designWidth));
    if (auto* p = dynamic_cast<D10Processor*> (getAudioProcessor()))
        p->setEditorWidth (getWidth());
}
