#include "PluginEditor.h"

namespace
{
// MKS-70 front.
const juce::Colour rackBlack (0xff141517);
const juce::Colour superBlue (0xff2f6fd6);
const juce::Colour lcdGreen (0xffa6d850);
const juce::Colour lcdBack (0xff16210a);
const juce::Colour keyGrey (0xffd8d8d2);
// PG-800 (from photos of the programmer).
const juce::Colour pgPanel (0xff45474b);
const juce::Colour pgFrame (0xff8e9094);
const juce::Colour pgText (0xfff2f2ee);
const juce::Colour pgOrange (0xffff8c2a);
const juce::Colour pgRed (0xffe2362b);
// Editor parts.
const juce::Colour bodyBack (0xff1a1b1d);
const juce::Colour barBack (0xff0f1012);
const juce::Colour cellBack (0xff0d0f0b);
const juce::Colour textDim (0xff9a9ca3);

constexpr int frontH = 150, barY = 150, barH = 56, pgY = 214, statusY = 868;

juce::String noteName (int n)
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[n % 12]) + juce::String (n / 12 - 1);
}

juce::String patchLabel (int n)
{
    const bool cart = n >= 64;
    n &= 63;
    return juce::String (cart ? "C-" : "I-") + juce::String::charToString ((juce::juce_wchar) ('A' + n / 8)) + juce::String (n % 8 + 1);
}

juce::FontOptions bold (float size) { return juce::FontOptions (size, juce::Font::bold); }
juce::FontOptions mono (float size) { return juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::bold); }

const char* const functionKeyNames[8] = { "SHIFT", "<", ">", "ENTER", "CHASE", "PARAM", "MASTER\nTUNE", "WRITE" };
} // namespace

//==============================================================================
Mks70LookAndFeel::Mks70LookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1d1e21));
    setColour (juce::ComboBox::textColourId, pgText);
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff444444));
    setColour (juce::ComboBox::arrowColourId, pgOrange);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1d1e21));
    setColour (juce::PopupMenu::textColourId, pgText);
    setColour (juce::PopupMenu::headerTextColourId, pgOrange);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff5a3a1a));
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff1d1e21));
    setColour (juce::TooltipWindow::textColourId, pgText);
    setColour (juce::TooltipWindow::outlineColourId, pgFrame);
    setColour (juce::TextEditor::backgroundColourId, cellBack);
    setColour (juce::TextEditor::textColourId, lcdGreen);
    setColour (juce::TextEditor::outlineColourId, juce::Colours::black);
    setColour (juce::TextEditor::focusedOutlineColourId, pgOrange);
    setColour (juce::TextEditor::highlightColourId, juce::Colour (0xff3a5a1a));
    setColour (juce::CaretComponent::caretColourId, lcdGreen);
}

void Mks70LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (down ? 0xff111214 : 0xff2b2c31).brighter (highlighted ? 0.12f : 0.0f));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (! b.getClickingTogglesState() && b.getToggleState() ? pgOrange : juce::Colour (0xff4a4c52));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    if (b.getClickingTogglesState())
    {
        g.setColour (b.getToggleState() ? pgOrange : juce::Colour (0xff4a3420));
        g.fillEllipse (r.getX() + 7.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
    }
}

void Mks70LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour (pgText);
    g.setFont (bold (11.0f));
    auto area = b.getLocalBounds();
    if (b.getClickingTogglesState())
        area.removeFromLeft (14);
    g.drawText (b.getButtonText(), area, juce::Justification::centred);
}

//==============================================================================
// PG-800 controls

int PgControl::widthFor (Style s, int) { return s == Style::toggle ? 64 : s == Style::knob ? 60 : 44; }
int PgControl::heightFor (Style s, int n) { return s == Style::toggle ? 24 + n * 13 + 8 : s == Style::knob ? 76 : 140; }

juce::Rectangle<float> PgControl::trackArea() const
{
    auto r = getLocalBounds().toFloat().withTrimmedTop (24.0f);
    if (style == Style::toggle)
        return { r.getRight() - 18.0f, r.getY(), 14.0f, (float) options.size() * 13.0f + 8.0f };
    return { r.getCentreX() + 2.0f, r.getY(), 14.0f, r.getHeight() - 2.0f };
}

void PgControl::paint (juce::Graphics& g)
{
    const int v = get ? get() : 0;
    g.setColour (pgText);
    g.setFont (bold (8.5f));
    g.drawFittedText (label, getLocalBounds().removeFromTop (22).withTrimmedLeft (style == Style::toggle ? 0 : 0),
                      juce::Justification::centredBottom, 2, 0.9f);

    if (style == Style::knob)
    {
        auto c = getLocalBounds().toFloat().withTrimmedTop (26.0f).removeFromTop (38.0f);
        const auto k = juce::Rectangle<float> (34.0f, 34.0f).withCentre (c.getCentre());
        g.setColour (juce::Colour (0xff222224));
        g.fillEllipse (k.expanded (2.0f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3c3c3e), k.getX() + 10.0f, k.getY() + 8.0f,
                                                 juce::Colour (0xff0b0b0c), k.getRight(), k.getBottom(), true));
        g.fillEllipse (k);
        const float norm = (float) (v - minValue) / (float) juce::jmax (1, maxValue - minValue);
        const float angle = juce::MathConstants<float>::pi * (-0.75f + 1.5f * norm);
        const auto centre = k.getCentre();
        juce::Line<float> pointer (centre.getPointOnCircumference (6.0f, angle), centre.getPointOnCircumference (15.0f, angle));
        g.setColour (pgOrange);
        g.drawLine (pointer, 2.2f);
        g.setColour (pgText);
        g.setFont (bold (8.0f));
        const int centreValue = (minValue + maxValue + 1) / 2;
        const int shown = v - centreValue;
        g.drawText ((shown > 0 ? "+" : "") + juce::String (shown), getLocalBounds().removeFromBottom (12), juce::Justification::centred);
        return;
    }

    const auto t = trackArea();
    // Scale or stop names, left of the slot.
    g.setColour (pgText);
    g.setFont (bold (7.5f));
    if (style == Style::fader)
    {
        for (int i = 0; i <= 5; ++i)
        {
            const float y = t.getY() + 8.0f + (t.getHeight() - 16.0f) * (float) i / 5.0f;
            g.drawText (juce::String (10 - i * 2), juce::Rectangle<float> (t.getX() - 20.0f, y - 5.0f, 15.0f, 10.0f), juce::Justification::centredRight);
        }
    }
    else
    {
        for (int i = 0; i < options.size(); ++i)
        {
            const float y = t.getBottom() - 10.0f - (float) i * 13.0f;
            g.drawText (options[i], juce::Rectangle<float> (0.0f, y - 6.0f, t.getX() - 4.0f, 12.0f), juce::Justification::centredRight);
        }
    }
    // Slot.
    g.setColour (juce::Colour (0xff55575c));
    g.fillRoundedRectangle (t.expanded (2.0f), 3.0f);
    g.setColour (juce::Colour (0xff0b0b0c));
    g.fillRoundedRectangle (t, 2.0f);
    g.setColour (juce::Colours::black);
    g.fillRect (t.getCentreX() - 1.0f, t.getY() + 4.0f, 2.0f, t.getHeight() - 8.0f);
    // Cap.
    const float norm = (float) (v - minValue) / (float) juce::jmax (1, maxValue - minValue);
    const float capY = t.getBottom() - 16.0f - norm * (t.getHeight() - 16.0f);
    const juce::Rectangle<float> cap (t.getX() - 3.0f, capY, 20.0f, 16.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (cap.translated (0.0f, 2.0f), 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2c2e), cap.getX(), cap.getY(), juce::Colour (0xff0d0d0e), cap.getX(), cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 2.0f);
    g.setColour (pgOrange);
    g.fillRect (cap.getX() + 4.0f, cap.getCentreY() - 1.0f, cap.getWidth() - 8.0f, 2.0f);
}

int PgControl::valueAt (float y) const
{
    const auto t = trackArea();
    const float norm = juce::jlimit (0.0f, 1.0f, (t.getBottom() - 8.0f - y) / juce::jmax (1.0f, t.getHeight() - 16.0f));
    return minValue + juce::roundToInt (norm * (float) (maxValue - minValue));
}

void PgControl::change (int v)
{
    v = juce::jlimit (minValue, maxValue, v);
    if (get && v != get() && set)
    {
        set (v);
        repaint();
    }
}

void PgControl::mouseDown (const juce::MouseEvent& e)
{
    dragStartValue = get ? get() : 0;
    if (gesture) gesture (true);
    if (style == Style::toggle)
        change (valueAt ((float) e.y));   // a click on a stop name or on the slot jumps there
}

void PgControl::mouseDrag (const juce::MouseEvent& e)
{
    if (style == Style::toggle)
    {
        change (valueAt ((float) e.y));
        return;
    }
    const float pixelsPerStep = (style == Style::knob ? 140.0f : 118.0f) / (float) juce::jmax (1, maxValue - minValue);
    const float fine = e.mods.isShiftDown() ? 4.0f : 1.0f;
    change (dragStartValue + (int) (-(float) e.getDistanceFromDragStartY() / (pixelsPerStep * fine)));
}

void PgControl::mouseUp (const juce::MouseEvent&) { if (gesture) gesture (false); }

void PgControl::mouseDoubleClick (const juce::MouseEvent&)
{
    if (gesture) gesture (true);
    change (defaultValue);
    if (gesture) gesture (false);
}

void PgControl::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    wheelAccum += w.deltaY * (style == Style::toggle ? 4.0f : 12.0f);
    const int steps = (int) wheelAccum;
    if (steps != 0)
    {
        wheelAccum -= (float) steps;
        if (gesture) gesture (true);
        change ((get ? get() : 0) + steps);
        if (gesture) gesture (false);
    }
}

//==============================================================================
void LcdField::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (cellBack);
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);
    const int v = get ? get() : 0;
    g.setColour (lcdGreen);
    g.setFont (mono (12.5f));
    g.drawText (format ? format (v) : juce::String (v), getLocalBounds().reduced (6, 0), juce::Justification::centredRight);
}

void LcdField::change (int v)
{
    v = juce::jlimit (minValue, maxValue, v);
    if (get && v != get() && set)
    {
        set (v);
        repaint();
    }
}

void LcdField::mouseDown (const juce::MouseEvent&)
{
    dragStartValue = get ? get() : 0;
    if (gesture) gesture (true);
    if (maxValue - minValue == 1)
        change (dragStartValue == maxValue ? minValue : maxValue);   // on/off: a click flips it
}

void LcdField::mouseDrag (const juce::MouseEvent& e)
{
    if (maxValue - minValue == 1)
        return;
    const int range = maxValue - minValue;
    const float pixelsPerStep = range > 60 ? 1.5f : range > 20 ? 4.0f : 10.0f;
    change (dragStartValue + (int) (-(float) e.getDistanceFromDragStartY() / pixelsPerStep));
}

void LcdField::mouseUp (const juce::MouseEvent&) { if (gesture) gesture (false); }

void LcdField::mouseDoubleClick (const juce::MouseEvent&)
{
    if (gesture) gesture (true);
    change (defaultValue);
    if (gesture) gesture (false);
}

void LcdField::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    wheelAccum += w.deltaY * 8.0f;
    const int steps = (int) wheelAccum;
    if (steps != 0)
    {
        wheelAccum -= (float) steps;
        if (gesture) gesture (true);
        change ((get ? get() : 0) + steps);
        if (gesture) gesture (false);
    }
}

//==============================================================================
Mks70Panel::Mks70Panel (Mks70Processor& p) : proc (p), browser (p)
{
    setLookAndFeel (&lnf);
    using S = PgControl::Style;

    // Front keys: bank letters over patch numbers, then the function keys.
    for (int k = 0; k < 8; ++k)
    {
        bankKeys[(size_t) k] = { 752 + k * 52, 40, 46, 24 };
        numberKeys[(size_t) k] = { 752 + k * 52, 76, 46, 30 };
        functionKeys[(size_t) k] = { 1186 + (k % 4) * 68, 40 + (k / 4) * 38, 62, 30 };
    }

    // PG-800: top row.
    const int r1 = 252, r2 = 344, r3 = 434, r4 = 588;
    sections.push_back ({ "DCO-1", { 24, 222, 176, 462 } });
    addTone ("dco1Range", S::toggle, "RANGE", 32, r1);
    addTone ("dco1Wave", S::toggle, "WAVE FORM", 100, r1);
    addTone ("dco1Tune", S::knob, "TUNE", 82, r2);
    addTone ("dco1Lfo", S::fader, "LFO", 58, r3);
    addTone ("dco1Env", S::fader, "ENV", 114, r3);
    addTone ("dcoDyn", S::toggle, "DYNAMICS", 32, r4);
    addTone ("dcoEnvMode", S::toggle, "MODE", 100, r4);

    sections.push_back ({ "DCO-2", { 200, 222, 206, 462 } });
    addTone ("dco2Range", S::toggle, "RANGE", 206, r1);
    addTone ("dco2Wave", S::toggle, "WAVE FORM", 270, r1);
    addTone ("xmod", S::toggle, "CROSS MOD", 336, r1);
    addTone ("dco2Tune", S::knob, "TUNE", 236, r2);
    addTone ("dco2Fine", S::knob, "FINE TUNE", 306, r2);
    addTone ("dco2Lfo", S::fader, "LFO", 250, r3);
    addTone ("dco2Env", S::fader, "ENV", 310, r3);

    sections.push_back ({ "MIXER", { 406, 222, 140, 462 } });
    addTone ("mixDco1", S::fader, "DCO-1", 426, r1);
    addTone ("mixDco2", S::fader, "DCO-2", 482, r1);
    addTone ("mixEnv", S::fader, "ENV", 454, r3);
    addTone ("mixDyn", S::toggle, "DYNAMICS", 410, r4);
    addTone ("mixEnvMode", S::toggle, "MODE", 476, r4);

    sections.push_back ({ "VCF", { 546, 222, 180, 462 } });
    addTone ("hpf", S::toggle, "HPF", 548, r1 + 56);
    addTone ("cutoff", S::fader, "CUTOFF FREQ", 616, r1);
    addTone ("res", S::fader, "RES", 672, r1);
    addTone ("vcfLfo", S::fader, "LFO", 568, r3);
    addTone ("vcfEnv", S::fader, "ENV", 622, r3);
    addTone ("vcfKey", S::fader, "KEY FOLLOW", 676, r3);
    addTone ("vcfDyn", S::toggle, "DYNAMICS", 556, r4);
    addTone ("vcfEnvMode", S::toggle, "MODE", 630, r4);

    sections.push_back ({ "VCA", { 726, 222, 92, 462 } });
    addTone ("vcaLevel", S::fader, "LEVEL", 750, r1);
    addTone ("vcaEnvMode", S::toggle, "MODE", 742, r3 + 20);
    addTone ("vcaDyn", S::toggle, "DYNAMICS", 742, r4);

    // Bottom row.
    const int b1 = 716;
    sections.push_back ({ "LFO", { 24, 690, 160, 170 } });
    addTone ("lfoWave", S::toggle, "WAVE FORM", 30, b1 + 50);
    addTone ("lfoDelay", S::fader, "DELAY TIME", 92, b1);
    addTone ("lfoRate", S::fader, "RATE", 138, b1);
    sections.push_back ({ "ENVELOPE-1", { 184, 690, 260, 170 } });
    sections.push_back ({ "ENVELOPE-2", { 444, 690, 260, 170 } });
    for (int e = 0; e < 2; ++e)
    {
        const int x0 = 190 + e * 260;
        const juce::String n (e + 1);
        addTone (("env" + n + "A").toRawUTF8(), S::fader, "ATTACK", x0, b1);
        addTone (("env" + n + "D").toRawUTF8(), S::fader, "DECAY", x0 + 46, b1);
        addTone (("env" + n + "S").toRawUTF8(), S::fader, "SUSTAIN", x0 + 92, b1);
        addTone (("env" + n + "R").toRawUTF8(), S::fader, "RELEASE", x0 + 138, b1);
        addTone (("env" + n + "Key").toRawUTF8(), S::toggle, "KEY FOLLOW", x0 + 184, b1 + 56);
    }
    sections.push_back ({ "CHORUS", { 704, 690, 84, 170 } });
    addTone ("chorus", S::toggle, "MODE", 712, b1 + 64);
    sections.push_back ({ "FUNCTION", { 788, 690, 388, 170 } });
    manualKey = { 846, 744, 48, 40 };
    writeKey = { 930, 744, 48, 40 };

    // Logo area: tone name and the tone being edited.
    for (int t = 0; t < 3; ++t)
        targetKeys[(size_t) t] = { 836 + t * 110, 622, 102, 40 };
    addAndMakeVisible (toneNameEditor);
    toneNameEditor.setBounds (836, 540, 220, 30);
    toneNameEditor.setFont (mono (17.0f));
    toneNameEditor.setInputRestrictions (mks::toneNameLength);
    toneNameEditor.setTooltip ("Name of the tone being edited (10 characters)");
    toneNameEditor.onTextChange = [this]
    {
        const int t = proc.getTarget();
        for (int tone = 0; tone < 2; ++tone)
            if (t == 2 || t == tone)
                proc.setToneName (tone, toneNameEditor.getText());
    };

    // Patch column.
    const int lx = 1208, vx = 1388, vw = 148, hw = 72, row = 20;
    auto single = [&] (const char* key, const juce::String& text, int y)
    {
        rowLabel (text, { lx, y, 176, 18 });
        addPatchField (key, { vx, y, vw, 18 });
    };
    auto pair = [&] (const char* keyA, const char* keyB, const juce::String& text, int y)
    {
        rowLabel (text, { lx, y, 176, 18 });
        addPatchField (keyA, { vx, y, hw, 18 });
        addPatchField (keyB, { vx + hw + 4, y, hw, 18 });
    };
    sections.push_back ({ "PATCH", { 1196, 214, 350, 230 } });
    addAndMakeVisible (patchNameEditor);
    patchNameEditor.setBounds (1208, 244, 326, 28);
    patchNameEditor.setFont (mono (16.0f));
    patchNameEditor.setInputRestrictions (mks::patchNameLength);
    patchNameEditor.setTooltip ("Patch name (18 characters)");
    patchNameEditor.onTextChange = [this] { proc.setPatchName (patchNameEditor.getText()); };
    int y = 280;
    single ("keyMode", "Key mode", y); y += row;
    single ("balance", "A / B balance", y); y += row;
    single ("dualDetune", "Dual detune", y); y += row;
    pair ("splitA", "splitB", "Split point A / B", y); y += row;
    single ("portaTime", "Portamento time", y); y += row;
    single ("bendRange", "Bend range", y); y += row;
    single ("volume", "Total volume", y); y += row;

    sections.push_back ({ "TONES          A          B", { 1196, 452, 350, 206 } });
    y = 482;
    pair ("aTone", "bTone", "Tone number", y); y += row;
    pair ("aShift", "bShift", "Chromatic shift", y); y += row;
    pair ("aAssign", "bAssign", "Key assign", y); y += row;
    pair ("aUnison", "bUnison", "Unison detune", y); y += row;
    pair ("aLfo", "bLfo", "LFO mod depth", y); y += row;
    pair ("aHold", "bHold", "Hold", y); y += row;
    pair ("aPorta", "bPorta", "Portamento", y); y += row;
    pair ("aBender", "bBender", "Bender", y);

    sections.push_back ({ "AFTERTOUCH  /  CHASE", { 1196, 666, 350, 194 } });
    y = 696;
    single ("atVibrato", "AT vibrato", y); y += row;
    single ("atBrill", "AT brilliance", y); y += row;
    single ("atVolume", "AT volume", y); y += row;
    single ("chasePlay", "Chase play", y); y += row;
    single ("chaseMode", "Chase mode", y); y += row;
    single ("chaseLevel", "Chase level", y); y += row;
    single ("chaseTime", "Chase time", y);

    // Bottom bar of the front: ports, channels, actions.
    for (auto* b : { &outBox, &inBox, &chABox, &chBBox, &ctlBox })
        addAndMakeVisible (*b);
    for (int c = 1; c <= 16; ++c)
    {
        chABox.addItem (juce::String (c), c);
        chBBox.addItem (juce::String (c), c);
        ctlBox.addItem (juce::String (c), c);
    }
    chABox.setTooltip ("MIDI channel of tone A (MIDI menu 13)");
    chBBox.setTooltip ("MIDI channel of tone B (MIDI menu 14)");
    ctlBox.setTooltip ("Control channel (MIDI menu 15): every SysEx message and patch change uses it");
    chABox.onChange = [this] { proc.setChannel (0, chABox.getSelectedId()); };
    chBBox.onChange = [this] { proc.setChannel (1, chBBox.getSelectedId()); };
    ctlBox.onChange = [this] { proc.setChannel (2, ctlBox.getSelectedId()); };
    outBox.onChange = [this]
    {
        const int id = outBox.getSelectedId();
        if (id != 1000)
            proc.setOutputPort (id >= 2 ? outIds[id - 2] : juce::String());
    };
    inBox.onChange = [this]
    {
        const int id = inBox.getSelectedId();
        if (id != 1000)
            proc.setInputPort (id >= 2 ? inIds[id - 2] : juce::String());
    };
    outBox.setTooltip ("MIDI OUT of the Mac, to the MIDI IN of the MKS-70");
    inBox.setTooltip ("MIDI IN of the Mac, from the MIDI OUT of the MKS-70");
    refreshPortLists();

    for (auto* b : { &getButton, &sendButton, &presetsButton, &backupButton, &loadButton, &saveButton, &recallButton })
        addAndMakeVisible (*b);
    getButton.setButtonText ("GET FROM UNIT");
    getButton.setTooltip ("Selects the current patch on the MKS-70 again and reads it (menu 22 SYSEX APR must be ON). "
                          "Unsaved changes on the unit are replaced by the stored patch.");
    getButton.onClick = [this] { proc.requestGet(); };
    sendButton.setButtonText ("SEND TO UNIT");
    sendButton.setTooltip ("Sends the patch and both tones as shown here (edit buffer only, nothing is written to memory)");
    sendButton.onClick = [this] { proc.requestSendAll(); status = "Patch and tones sent"; };
    presetsButton.setButtonText ("PRESETS");
    presetsButton.onClick = [this] { toggleBrowser(); };
    presetsButton.setTooltip ("Opens the preset browser: backups of the unit, bank files and saved patches");
    browser.setComponentID ("browser");
    addChildComponent (browser);
    browser.setBounds (16, pgY, 1168, statusY - pgY - 4);
    browser.onStatus = [this] (const juce::String& m) { status = m; };
    browser.onClose = [this] { toggleBrowser(); };
    backupButton.setButtonText ("BACKUP");
    backupButton.setTooltip ("Listens for the bulk dump: then on the MKS-70 press WRITE, turn to MIDI BULK DUMP INTERNAL, ENTER");
    backupButton.onClick = [this] { proc.startBackup(); };
    loadButton.setButtonText ("LOAD .SYX");
    loadButton.onClick = [this] { loadFile(); };
    saveButton.setButtonText ("SAVE .SYX");
    saveButton.onClick = [this] { saveFile(); };
    recallButton.setButtonText ("RECALL");
    recallButton.setClickingTogglesState (true);
    recallButton.setToggleState ((bool) proc.apvts.state.getProperty (StateIDs::recallOnLoad, true), juce::dontSendNotification);
    recallButton.setTooltip ("When the project opens, send the saved sound to the MKS-70");
    recallButton.onClick = [this] { proc.apvts.state.setProperty (StateIDs::recallOnLoad, recallButton.getToggleState(), nullptr); };

    bank = (proc.getPatchNumber() & 63) / 8;
    startTimerHz (20);
}

Mks70Panel::~Mks70Panel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

juce::RangedAudioParameter* Mks70Panel::toneParam (int tone, const juce::String& key) const
{
    return proc.apvts.getParameter ((tone == 0 ? "a_" : "b_") + key);
}

juce::RangedAudioParameter* Mks70Panel::patchParam (const juce::String& key) const
{
    return proc.apvts.getParameter ("p_" + key);
}

int Mks70Panel::patchValue (const juce::String& key) const
{
    return juce::roundToInt (proc.apvts.getRawParameterValue ("p_" + key)->load());
}

void Mks70Panel::setPatchValue (const juce::String& key, int v)
{
    if (auto* p = patchParam (key))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) v));
        p->endChangeGesture();
    }
}

PgControl& Mks70Panel::addTone (const char* key, PgControl::Style style, const juce::String& label, int x, int y)
{
    auto c = std::make_unique<PgControl>();
    c->style = style;
    c->label = label;
    auto* paramA = toneParam (0, key);
    jassert (paramA != nullptr);
    const juce::String id (key);
    const auto range = paramA->getNormalisableRange();
    c->minValue = (int) range.start;
    c->maxValue = (int) range.end;
    c->defaultValue = juce::roundToInt (range.convertFrom0to1 (paramA->getDefaultValue()));
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (paramA))
        for (auto& o : choice->choices)
            c->options.add (o.toUpperCase());
    c->get = [this, id]
    {
        const int t = proc.getTarget() == 1 ? 1 : 0;
        return juce::roundToInt (proc.apvts.getRawParameterValue ((t == 0 ? "a_" : "b_") + id)->load());
    };
    c->set = [this, id, label] (int v)
    {
        const int t = proc.getTarget();
        for (int tone = 0; tone < 2; ++tone)
            if (t == 2 || t == tone)
                if (auto* p = toneParam (tone, id))
                    p->setValueNotifyingHost (p->convertTo0to1 ((float) v));
    };
    c->gesture = [this, id] (bool begin)
    {
        const int t = proc.getTarget();
        for (int tone = 0; tone < 2; ++tone)
            if (t == 2 || t == tone)
                if (auto* p = toneParam (tone, id))
                {
                    if (begin) p->beginChangeGesture();
                    else p->endChangeGesture();
                }
    };
    const int n = c->options.size();
    c->setBounds (x, y, PgControl::widthFor (style, n), PgControl::heightFor (style, n));
    c->setTooltip (paramA->getName (64).fromFirstOccurrenceOf ("A ", false, false));
    addAndMakeVisible (*c);
    controls.push_back (std::move (c));
    return *controls.back();
}

LcdField& Mks70Panel::addPatchField (const char* key, juce::Rectangle<int> bounds)
{
    auto f = std::make_unique<LcdField>();
    auto* param = patchParam (key);
    jassert (param != nullptr);
    const juce::String id (key);
    const auto range = param->getNormalisableRange();
    f->minValue = (int) range.start;
    f->maxValue = (int) range.end;
    f->defaultValue = juce::roundToInt (range.convertFrom0to1 (param->getDefaultValue()));
    f->get = [this, id] { return patchValue (id); };
    f->set = [param] (int v) { param->setValueNotifyingHost (param->convertTo0to1 ((float) v)); };
    f->gesture = [param] (bool begin) { if (begin) param->beginChangeGesture(); else param->endChangeGesture(); };
    if (id.startsWith ("split"))
        f->format = [] (int v) { return noteName (v); };
    else if (id.endsWith ("Shift"))
        f->format = [] (int v) { return (v > 0 ? "+" : "") + juce::String (v); };
    else if (id.endsWith ("Tone"))
        f->format = [] (int v) { return v < 50 ? "I-" + juce::String (v + 1).paddedLeft ('0', 2) : "P-" + juce::String (v - 49).paddedLeft ('0', 2); };
    else if (dynamic_cast<juce::AudioParameterChoice*> (param) != nullptr)
        f->format = [param] (int v) { return param->getText (param->convertTo0to1 ((float) v), 32).toUpperCase(); };
    f->setTooltip (param->getName (64));
    f->setBounds (bounds);
    addAndMakeVisible (*f);
    fields.push_back (std::move (f));
    return *fields.back();
}

void Mks70Panel::rowLabel (const juce::String& text, juce::Rectangle<int> area) { rowLabels.push_back ({ text, area }); }

//==============================================================================
void Mks70Panel::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.getPosition();
    for (int k = 0; k < 8; ++k)
    {
        if (bankKeys[(size_t) k].contains (pos))
        {
            bank = k;
            pressedKey = k;
            keyFlash = 4;
            repaint();
            return;
        }
        if (numberKeys[(size_t) k].contains (pos))
        {
            pressedKey = 8 + k;
            keyFlash = 4;
            proc.selectPatch (bank * 8 + k);
            repaint();
            return;
        }
        if (functionKeys[(size_t) k].contains (pos))
        {
            pressedKey = 16 + k;
            keyFlash = 4;
            const int n = proc.getPatchNumber();
            if (k == 1) proc.selectPatch ((n + 63) % 64);
            else if (k == 2) proc.selectPatch ((n + 1) % 64);
            else if (k == 4) setPatchValue ("chasePlay", 1 - patchValue ("chasePlay"));
            else if (k == 7) showWriteHelp();
            else status = "This key only works on the unit";
            bank = (proc.getPatchNumber() & 63) / 8;
            repaint();
            return;
        }
    }
    for (int t = 0; t < 3; ++t)
        if (targetKeys[(size_t) t].contains (pos))
        {
            proc.setTarget (t);
            toneNameEditor.setText (proc.getToneName (t == 1 ? 1 : 0), false);
            for (auto& c : controls) c->repaint();
            repaint();
            return;
        }
    if (manualKey.contains (pos))
    {
        pressedKey = 30;
        keyFlash = 4;
        proc.requestSendAll();
        status = "MANUAL: the patch and both tones as shown here were sent to the unit";
    }
    else if (writeKey.contains (pos))
    {
        pressedKey = 31;
        keyFlash = 4;
        showWriteHelp();
    }
}

void Mks70Panel::showWriteHelp()
{
    status = "To store: PROTECT OFF on the MKS-70, then WRITE, choose patch or tone and its number, ENTER. PROTECT back ON.";
}

void Mks70Panel::loadFile()
{
    proc.getDataFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Open an MKS-70 patch, tone or bulk dump", proc.getDataFolder(), "*.syx");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
    {
        const auto file = fc.getResult();
        juce::MemoryBlock data;
        if (file.existsAsFile() && file.loadFileAsData (data))
        {
            juce::String message;
            proc.importSysex (data, message, file.getFileNameWithoutExtension());
            status = message;
        }
    });
}

void Mks70Panel::saveFile()
{
    const auto name = proc.getPatchName().trim();
    const auto folder = proc.getDataFolder().getChildFile ("Patches");
    folder.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save the patch with its two tones", folder.getChildFile ((name.isEmpty() ? "patch" : name) + ".syx"), "*.syx");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
    {
        const auto file = fc.getResult();
        if (file != juce::File())
        {
            const auto data = proc.exportSysex();
            file.getParentDirectory().createDirectory();
            if (file.replaceWithData (data.getData(), data.getSize()))
                status = "Saved " + file.getFileName();
        }
    });
}

void Mks70Panel::toggleBrowser()
{
    if (browser.isVisible())
    {
        browser.setVisible (false);
        presetsButton.setToggleState (false, juce::dontSendNotification);
        return;
    }
    browser.refresh();
    browser.setVisible (true);
    browser.toFront (true);
    browser.grabKeyboardFocus();
    presetsButton.setToggleState (true, juce::dontSendNotification);
}

//==============================================================================
PresetBrowser::PresetBrowser (Mks70Processor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
}

void PresetBrowser::refresh()
{
    const auto previous = source >= 0 && source < (int) sources.size() ? sources[(size_t) source].title : juce::String();
    banks = proc.findBanks();
    patchFiles.clear();
    for (const auto& f : proc.getDataFolder().getChildFile ("Patches").findChildFiles (juce::File::findFiles, true, "*.syx"))
        patchFiles.push_back (f);
    std::sort (patchFiles.begin(), patchFiles.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareIgnoreCase (b.getFileName()) < 0; });

    sources.clear();
    auto header = [this] (const juce::String& t) { Source h; h.header = true; h.title = t; sources.push_back (h); };
    auto add = [this] (size_t b, const juce::String& title)
    {
        Source s;
        s.bank = (int) b;
        s.title = title;
        const int valid = (int) std::count (banks[b].patchValid.begin(), banks[b].patchValid.end(), true);
        s.detail = valid == 64 ? juce::String() : juce::String (valid) + "/64";
        sources.push_back (s);
    };
    // Backups first (newest first), then bank files grouped by their folder.
    const auto root = proc.getDataFolder();
    std::vector<size_t> files;
    bool backups = false;
    for (size_t b = 0; b < banks.size(); ++b)
    {
        if (! banks[b].name.startsWith ("MKS-70 Backup")) { files.push_back (b); continue; }
        if (! backups) { header ("BACKUPS OF THE UNIT"); backups = true; }
        add (b, banks[b].name.fromFirstOccurrenceOf ("MKS-70 Backup ", false, false));
    }
    auto folderOf = [&] (size_t b)
    {
        const auto parent = banks[b].file.getParentDirectory();
        return parent == root ? juce::String ("BANK FILES") : parent.getRelativePathFrom (root).toUpperCase();
    };
    std::stable_sort (files.begin(), files.end(), [&] (size_t a, size_t b)
    {
        const int c = folderOf (a).compareNatural (folderOf (b));
        return c != 0 ? c < 0 : banks[a].name.compareNatural (banks[b].name) < 0;
    });
    juce::String folder;
    for (auto b : files)
    {
        if (folderOf (b) != folder) { folder = folderOf (b); header (folder); }
        add (b, banks[b].name);
    }
    header ("SAVED PATCHES");
    Source saved;
    saved.files = true;
    saved.title = "Documents/MKS-70 Editor/Patches";
    saved.detail = juce::String ((int) patchFiles.size());
    sources.push_back (saved);

    int keep = -1;
    for (size_t i = 0; i < sources.size(); ++i)
        if (! sources[i].header && sources[i].title == previous) keep = (int) i;
    if (keep < 0)
        for (size_t i = 0; i < sources.size(); ++i)
            if (! sources[i].header) { keep = (int) i; break; }
    if (keep != source)
    {
        source = keep;
        item = -1;
        gridScroll = 0;
    }
    repaint();
}

void PresetBrowser::resized()
{
    const int w = getWidth(), h = getHeight();
    closeBox = { w - 96, 8, 84, 26 };
    rescanBox = { w - 190, 8, 88, 26 };
    nextBox = { w - 274, 8, 78, 26 };
    prevBox = { w - 358, 8, 78, 26 };
    saveBox = { w - 500, 8, 136, 26 };
    listArea = { 10, 44, 292, h - 54 };
    gridArea = { 314, 78, w - 324, h - 88 };
    patchesTab = { 314, 44, 110, 26 };
    tonesTab = { 428, 44, 110, 26 };
    targetA = { w - 120, 44, 50, 26 };
    targetB = { w - 64, 44, 50, 26 };
}

int PresetBrowser::itemCount() const
{
    if (source < 0 || source >= (int) sources.size()) return 0;
    const auto& s = sources[(size_t) source];
    if (s.files) return (int) patchFiles.size();
    return view == View::patches ? 64 : 50;
}

int PresetBrowser::columns() const
{
    if (source >= 0 && sources[(size_t) source].files) return 3;
    return view == View::patches ? 8 : 10;
}

int PresetBrowser::rowsVisible() const
{
    if (source >= 0 && sources[(size_t) source].files) return gridArea.getHeight() / 30;
    return view == View::patches ? 8 : 5;
}

juce::Rectangle<int> PresetBrowser::cellBounds (int index) const
{
    const int cols = columns(), row = index / cols - gridScroll, col = index % cols;
    if (row < 0 || row >= rowsVisible()) return {};
    const bool bankGrid = source >= 0 && ! sources[(size_t) source].files && view == View::patches;
    const int left = gridArea.getX() + (bankGrid ? 26 : 0);
    const int cw = (gridArea.getRight() - left) / cols;
    const int ch = gridArea.getHeight() / rowsVisible();
    return juce::Rectangle<int> (left + col * cw, gridArea.getY() + row * ch, cw, ch).reduced (3);
}

void PresetBrowser::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1a1b1d));
    g.setColour (pgOrange);
    g.drawRect (getLocalBounds(), 2);

    g.setColour (pgText);
    g.setFont (bold (15.0f));
    g.drawText ("PRESETS", 16, 8, 200, 26, juce::Justification::centredLeft);
    g.setColour (textDim);
    g.setFont (juce::FontOptions (11.5f));
    g.drawText ("Click = load and send.  Arrows = previous / next.  Tab = patches / tones.  Esc = close.", 120, 8, 520, 26, juce::Justification::centredLeft);

    auto button = [&g] (juce::Rectangle<int> r, const juce::String& text, bool on)
    {
        g.setColour (on ? juce::Colour (0xff5a3a1a) : juce::Colour (0xff2a2b2f));
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
        g.setColour (on ? pgOrange : juce::Colour (0xff55575c));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 3.0f, 1.0f);
        g.setColour (pgText);
        g.setFont (bold (11.0f));
        g.drawText (text, r, juce::Justification::centred);
    };
    button (saveBox, "SAVE CURRENT SOUND", true);
    button (prevBox, "< PREV", false);
    button (nextBox, "NEXT >", false);
    button (rescanBox, "RESCAN", false);
    button (closeBox, "CLOSE", false);

    // Sources.
    g.setColour (juce::Colour (0xff111214));
    g.fillRect (listArea);
    const int rowH = 24;
    for (int i = listScroll, y = listArea.getY(); i < (int) sources.size() && y + rowH <= listArea.getBottom(); ++i, y += rowH)
    {
        const auto& s = sources[(size_t) i];
        const juce::Rectangle<int> r (listArea.getX(), y, listArea.getWidth(), rowH);
        if (s.header)
        {
            g.setColour (pgOrange);
            g.setFont (bold (10.5f));
            g.drawText (s.title, r.withTrimmedLeft (8), juce::Justification::bottomLeft);
            continue;
        }
        if (i == source)
        {
            g.setColour (juce::Colour (0xff5a3a1a));
            g.fillRect (r);
        }
        g.setColour (i == source ? juce::Colours::white : juce::Colour (0xffd8d8d4));
        g.setFont (juce::FontOptions (12.5f));
        g.drawText (s.title, r.withTrimmedLeft (16).withTrimmedRight (52), juce::Justification::centredLeft);
        g.setColour (textDim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (s.detail, r.withTrimmedRight (8), juce::Justification::centredRight);
    }

    if (source < 0 || source >= (int) sources.size())
        return;
    const auto& src = sources[(size_t) source];
    const Mks70Processor::Bank* bank = src.bank >= 0 && src.bank < (int) banks.size() ? &banks[(size_t) src.bank] : nullptr;

    if (bank != nullptr)
    {
        button (patchesTab, "PATCHES", view == View::patches);
        button (tonesTab, "TONES", view == View::tones);
        if (view == View::tones)
        {
            g.setColour (textDim);
            g.setFont (bold (10.5f));
            g.drawText ("LOAD INTO", targetA.getX() - 80, targetA.getY(), 74, targetA.getHeight(), juce::Justification::centredRight);
            button (targetA, "A", toneTarget == 0);
            button (targetB, "B", toneTarget == 1);
        }
    }
    else
    {
        g.setColour (pgText);
        g.setFont (bold (12.0f));
        g.drawText (patchFiles.empty() ? "No saved patches yet: SAVE .SYX writes them to Documents/MKS-70 Editor/Patches"
                                       : "Saved patches", patchesTab.withWidth (700), juce::Justification::centredLeft);
    }

    const bool bankGrid = bank != nullptr && view == View::patches;
    if (bankGrid)
    {
        g.setColour (textDim);
        g.setFont (bold (13.0f));
        for (int row = 0; row < 8; ++row)
        {
            const auto c = cellBounds (row * 8);
            g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + row)), gridArea.getX(), c.getY(), 22, c.getHeight(), juce::Justification::centred);
        }
    }

    for (int i = 0; i < itemCount(); ++i)
    {
        const auto r = cellBounds (i);
        if (r.isEmpty()) continue;
        juce::String key, name;
        bool valid = true;
        if (bank != nullptr && view == View::patches)
        {
            key = juce::String::charToString ((juce::juce_wchar) ('A' + i / 8)) + juce::String (i % 8 + 1);
            valid = bank->patchValid[(size_t) i];
            if (valid)
            {
                char text[32];
                mks::getName (bank->patches[(size_t) i].data(), mks::patchNameLength, text);
                name = juce::String (text).trim();
            }
        }
        else if (bank != nullptr)
        {
            key = juce::String (i + 1);
            valid = bank->toneValid[(size_t) i];
            if (valid)
            {
                char text[16];
                mks::getName (bank->tones[(size_t) i].data(), mks::toneNameLength, text);
                name = juce::String (text).trim();
            }
        }
        else
            name = patchFiles[(size_t) i].getFileNameWithoutExtension();

        const bool selected = i == item;
        g.setColour (selected ? juce::Colour (0xff3a2a14) : (valid ? cellBack : juce::Colour (0xff1d1e20)));
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
        g.setColour (selected ? pgOrange : juce::Colour (0xff34363a));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 3.0f, selected ? 2.0f : 1.0f);
        if (key.isNotEmpty())
        {
            g.setColour (selected ? pgOrange : textDim);
            g.setFont (bold (10.0f));
            g.drawText (key, r.reduced (6, 3).withHeight (14), juce::Justification::topLeft);
        }
        g.setColour (valid ? (selected ? juce::Colours::white : lcdGreen) : juce::Colour (0xff55575c));
        g.setFont (mono (bankGrid ? 12.5f : 12.0f));
        const auto textArea = key.isNotEmpty() ? r.reduced (6, 3).withTrimmedTop (14) : r.reduced (8, 2);
        g.drawFittedText (valid ? name : juce::String ("(missing)"), textArea,
                          key.isNotEmpty() ? juce::Justification::centredLeft : juce::Justification::centredLeft, 2, 1.0f);
    }
}

void PresetBrowser::selectSource (int s)
{
    if (s < 0 || s >= (int) sources.size() || sources[(size_t) s].header)
        return;
    if (s != source)
    {
        source = s;
        item = -1;
        gridScroll = 0;
    }
    repaint();
}

void PresetBrowser::load (int index)
{
    if (source < 0 || index < 0 || index >= itemCount())
        return;
    const auto& src = sources[(size_t) source];
    juce::String message;
    if (src.files)
    {
        juce::MemoryBlock data;
        if (patchFiles[(size_t) index].loadFileAsData (data))
            proc.importSysex (data, message, patchFiles[(size_t) index].getFileNameWithoutExtension());
    }
    else if (src.bank >= 0 && src.bank < (int) banks.size())
    {
        const auto& bank = banks[(size_t) src.bank];
        if (view == View::patches)
        {
            if (! bank.patchValid[(size_t) index]) return;
            message = proc.loadBankPatch (bank, index);
        }
        else
        {
            if (! bank.toneValid[(size_t) index]) return;
            proc.applyTone (toneTarget, bank.tones[(size_t) index], proc.isOutputOpen());
            message = "Tone " + juce::String (index + 1) + " \"" + proc.getToneName (toneTarget) + "\" loaded into "
                    + (toneTarget == 0 ? "A" : "B") + (proc.isOutputOpen() ? " and sent" : "");
        }
    }
    item = index;
    const int row = index / columns();
    if (row < gridScroll) gridScroll = row;
    if (row >= gridScroll + rowsVisible()) gridScroll = row - rowsVisible() + 1;
    if (onStatus && message.isNotEmpty()) onStatus (message);
    repaint();
}

void PresetBrowser::step (int delta)
{
    const int n = itemCount();
    if (n == 0) return;
    int i = item < 0 ? (delta > 0 ? -1 : n) : item;
    for (int tries = 0; tries < n; ++tries)
    {
        i += delta;
        if (i < 0 || i >= n) return;
        const auto& src = sources[(size_t) source];
        if (src.bank >= 0)
        {
            const auto& bank = banks[(size_t) src.bank];
            if ((view == View::patches ? bank.patchValid[(size_t) i] : bank.toneValid[(size_t) i]) == false)
                continue;
        }
        load (i);
        return;
    }
}

void PresetBrowser::saveCurrent()
{
    auto name = juce::File::createLegalFileName (proc.getPatchName().trim());
    if (name.isEmpty()) name = "Patch";
    const auto folder = proc.getDataFolder().getChildFile ("Patches");
    folder.createDirectory();
    auto file = folder.getChildFile (name + ".syx");
    for (int n = 2; file.exists(); ++n)
        file = folder.getChildFile (name + " " + juce::String (n) + ".syx");
    const auto data = proc.exportSysex();
    if (! file.replaceWithData (data.getData(), data.getSize()))
    {
        if (onStatus) onStatus ("Could not write " + file.getFullPathName());
        return;
    }
    refresh();
    for (size_t i = 0; i < sources.size(); ++i)
        if (sources[i].files) selectSource ((int) i);
    for (size_t i = 0; i < patchFiles.size(); ++i)
        if (patchFiles[i] == file)
        {
            item = (int) i;
            const int row = item / columns();
            if (row >= gridScroll + rowsVisible()) gridScroll = row - rowsVisible() + 1;
        }
    if (onStatus) onStatus ("Saved \"" + file.getFileNameWithoutExtension() + "\" (patch and both tones) in Documents/MKS-70 Editor/Patches");
    repaint();
}

void PresetBrowser::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    if (closeBox.contains (p)) { if (onClose) onClose(); return; }
    if (rescanBox.contains (p)) { refresh(); return; }
    if (saveBox.contains (p)) { saveCurrent(); return; }
    if (prevBox.contains (p)) { step (-1); return; }
    if (nextBox.contains (p)) { step (1); return; }
    const bool isBank = source >= 0 && source < (int) sources.size() && sources[(size_t) source].bank >= 0;
    if (isBank && patchesTab.contains (p)) { view = View::patches; item = -1; gridScroll = 0; repaint(); return; }
    if (isBank && tonesTab.contains (p)) { view = View::tones; item = -1; gridScroll = 0; repaint(); return; }
    if (isBank && view == View::tones && targetA.contains (p)) { toneTarget = 0; repaint(); return; }
    if (isBank && view == View::tones && targetB.contains (p)) { toneTarget = 1; repaint(); return; }
    if (listArea.contains (p))
    {
        selectSource (listScroll + (p.y - listArea.getY()) / 24);
        return;
    }
    for (int i = 0; i < itemCount(); ++i)
        if (cellBounds (i).contains (p)) { load (i); return; }
}

void PresetBrowser::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int dir = w.deltaY < 0 ? 1 : -1;
    if (listArea.contains (e.getPosition()))
    {
        const int maxScroll = juce::jmax (0, (int) sources.size() - listArea.getHeight() / 24);
        listScroll = juce::jlimit (0, maxScroll, listScroll + dir * 2);
    }
    else
    {
        const int rows = (itemCount() + columns() - 1) / columns();
        gridScroll = juce::jlimit (0, juce::jmax (0, rows - rowsVisible()), gridScroll + dir);
    }
    repaint();
}

bool PresetBrowser::keyPressed (const juce::KeyPress& k)
{
    const int cols = columns();
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    if (k == juce::KeyPress::tabKey && source >= 0 && sources[(size_t) source].bank >= 0)
    {
        view = view == View::patches ? View::tones : View::patches;
        item = -1;
        gridScroll = 0;
        repaint();
        return true;
    }
    if (k == juce::KeyPress::rightKey) { step (1); return true; }
    if (k == juce::KeyPress::leftKey) { step (-1); return true; }
    if (k == juce::KeyPress::downKey && item + cols < itemCount()) { load (juce::jmax (0, item) + (item < 0 ? 0 : cols)); return true; }
    if (k == juce::KeyPress::upKey && item - cols >= 0) { load (item - cols); return true; }
    return false;
}

void Mks70Panel::refreshPortLists()
{
    auto fill = [] (juce::ComboBox& box, juce::StringArray& ids, const juce::Array<juce::MidiDeviceInfo>& devices,
                    const juce::String& currentId, const juce::String& savedName)
    {
        box.clear (juce::dontSendNotification);
        ids.clear();
        box.addItem ("(none)", 1);
        int selected = 1;
        for (const auto& d : devices)
        {
            ids.add (d.identifier);
            box.addItem (d.name, ids.size() + 1);
            if (d.identifier == currentId)
                selected = ids.size() + 1;
        }
        if (selected == 1 && savedName.isNotEmpty())
        {
            box.addItem (savedName + " (not connected)", 1000);
            selected = 1000;
        }
        box.setSelectedId (selected, juce::dontSendNotification);
    };
    const auto& s = proc.apvts.state;
    fill (outBox, outIds, juce::MidiOutput::getAvailableDevices(),
          proc.isOutputOpen() ? s.getProperty (StateIDs::outPort).toString() : juce::String(), s.getProperty (StateIDs::outPortName).toString());
    fill (inBox, inIds, juce::MidiInput::getAvailableDevices(),
          proc.isInputOpen() ? s.getProperty (StateIDs::inPort).toString() : juce::String(), s.getProperty (StateIDs::inPortName).toString());
}

void Mks70Panel::timerCallback()
{
    if (const auto s = proc.takeStatus(); s.isNotEmpty())
        status = s;
    if (! toneNameEditor.hasKeyboardFocus (true))
    {
        const auto name = proc.getToneName (proc.getTarget() == 1 ? 1 : 0);
        if (name != toneNameEditor.getText())
            toneNameEditor.setText (name, false);
    }
    if (! patchNameEditor.hasKeyboardFocus (true))
    {
        const auto name = proc.getPatchName();
        if (name != patchNameEditor.getText())
            patchNameEditor.setText (name, false);
    }
    if (keyFlash > 0 && --keyFlash == 0) pressedKey = -1;

    if (--portRefreshCountdown <= 0)
    {
        portRefreshCountdown = 40;
        if (! outBox.isPopupActive() && ! inBox.isPopupActive()
            && (juce::MidiOutput::getAvailableDevices().size() != outIds.size()
                || juce::MidiInput::getAvailableDevices().size() != inIds.size()))
            refreshPortLists();
    }
    chABox.setSelectedId (proc.getChannel (0), juce::dontSendNotification);
    chBBox.setSelectedId (proc.getChannel (1), juce::dontSendNotification);
    ctlBox.setSelectedId (proc.getChannel (2), juce::dontSendNotification);
    backupButton.setButtonText (proc.isBackupListening() ? "LISTENING..." : "BACKUP");
    for (auto& c : controls) c->repaint();
    for (auto& f : fields) f->repaint();
    repaint();
}

//==============================================================================
// Painting

void Mks70Panel::drawFront (juce::Graphics& g) const
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b1c1f), 0.0f, 0.0f, juce::Colour (0xff111214), 0.0f, (float) frontH, false));
    g.fillRect (0, 0, designWidth, frontH);
    g.setColour (juce::Colours::black);
    g.fillRect (0, frontH - 2, designWidth, 2);
    // Rack ears.
    for (int x : { 14, designWidth - 28 })
        for (int y : { 22, 104 })
        {
            g.setColour (juce::Colour (0xff060607));
            g.fillRoundedRectangle ((float) x, (float) y, 14.0f, 22.0f, 7.0f);
        }

    // Logo.
    g.setColour (pgText);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("Roland", 54, 26, 200, 30, juce::Justification::centredLeft);
    const juce::Rectangle<float> a (54.0f, 66.0f, 150.0f, 26.0f), m (204.0f, 66.0f, 44.0f, 26.0f), b (248.0f, 66.0f, 96.0f, 26.0f);
    g.setColour (superBlue);
    g.fillRect (a);
    g.setGradientFill (juce::ColourGradient (superBlue, m.getX(), 0.0f, juce::Colour (0xff7fa9f0), m.getRight(), 0.0f, false));
    g.fillRect (m);
    g.setColour (juce::Colour (0xff0b0b0c));
    g.fillRect (b);
    g.setColour (superBlue);
    g.drawRect (b, 2.0f);
    g.setFont (juce::FontOptions (19.0f, juce::Font::bold | juce::Font::italic));
    g.setColour (juce::Colours::white);
    g.drawText ("SUPER JX", a.reduced (8.0f, 0.0f), juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xff9cc0ff));
    g.drawText ("MKS-70", b, juce::Justification::centred);
    g.setColour (textDim);
    g.setFont (bold (10.0f));
    g.drawText ("VECOVEN 3.24 FIRMWARE  -  EDITOR", 54, 100, 300, 14, juce::Justification::centredLeft);

    // Display.
    const juce::Rectangle<float> lcd (358.0f, 36.0f, 370.0f, 74.0f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (lcd.expanded (3.0f), 4.0f);
    g.setColour (lcdBack);
    g.fillRoundedRectangle (lcd, 3.0f);
    g.setColour (lcdGreen);
    g.setFont (mono (22.0f));
    const auto line1 = "P" + patchLabel (proc.getPatchNumber()).substring (1) + " " + proc.getPatchName();
    auto line2 = "A:" + proc.getToneName (0).paddedRight (' ', 10).substring (0, 10) + " B:" + proc.getToneName (1);
    g.drawText (line1.substring (0, 22), lcd.reduced (14.0f, 6.0f).removeFromTop (30.0f), juce::Justification::centredLeft);
    g.drawText (line2.substring (0, 24), lcd.reduced (14.0f, 6.0f).removeFromBottom (30.0f), juce::Justification::centredLeft);

    // Keys.
    auto key = [&g] (juce::Rectangle<int> r, bool light, bool down, const juce::String& text, juce::Colour textColour)
    {
        auto f = r.toFloat();
        if (down) f = f.translated (0.0f, 1.0f);
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (r.toFloat().translated (0.0f, 2.0f), 3.0f);
        if (light)
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe9e9e4), f.getX(), f.getY(), juce::Colour (0xffb5b5af), f.getX(), f.getBottom(), false));
        else
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3b40), f.getX(), f.getY(), juce::Colour (0xff1f2023), f.getX(), f.getBottom(), false));
        g.fillRoundedRectangle (f, 3.0f);
        g.setColour (textColour);
        g.setFont (bold (9.5f));
        g.drawFittedText (text, f.toNearestInt(), juce::Justification::centred, 2, 0.9f);
    };
    const int current = proc.getPatchNumber() & 63;
    for (int k = 0; k < 8; ++k)
    {
        key (bankKeys[(size_t) k], false, pressedKey == k, juce::String::charToString ((juce::juce_wchar) ('A' + k)),
             k == bank ? pgOrange : juce::Colour (0xffdddddd));
        key (numberKeys[(size_t) k], true, pressedKey == 8 + k, juce::String (k + 1), juce::Colour (0xff222222));
        if (current / 8 == bank && current % 8 == k)
        {
            g.setColour (juce::Colour (0xffff3a2a));
            g.fillEllipse ((float) numberKeys[(size_t) k].getCentreX() - 3.0f, (float) numberKeys[(size_t) k].getBottom() + 4.0f, 6.0f, 6.0f);
        }
        key (functionKeys[(size_t) k], false, pressedKey == 16 + k, functionKeyNames[k],
             k == 7 ? juce::Colour (0xffff8a7a) : k == 4 && patchValue ("chasePlay") != 0 ? pgOrange : juce::Colour (0xffeeeeee));
    }
    // Protect switch (drawn only: it is on the unit).
    g.setColour (textDim);
    g.setFont (bold (9.0f));
    g.drawText ("PROTECT", 1470, 30, 70, 12, juce::Justification::centred);
    g.setColour (juce::Colour (0xff050505));
    g.fillRoundedRectangle (1497.0f, 48.0f, 16.0f, 30.0f, 3.0f);
    g.setColour (juce::Colour (0xffbbbbbb));
    g.fillRoundedRectangle (1500.0f, 51.0f, 10.0f, 12.0f, 2.0f);

    // MIDI activity.
    g.setColour (proc.midiOutActivity.exchange (false) ? lcdGreen : juce::Colour (0xff2a3418));
    g.fillEllipse (1470.0f, 96.0f, 8.0f, 8.0f);
    g.setColour (proc.midiInActivity.exchange (false) ? pgOrange : juce::Colour (0xff3a2a18));
    g.fillEllipse (1470.0f, 112.0f, 8.0f, 8.0f);
    g.setColour (textDim);
    g.setFont (bold (8.5f));
    g.drawText ("OUT", 1482, 93, 40, 14, juce::Justification::centredLeft);
    g.drawText ("IN", 1482, 109, 40, 14, juce::Justification::centredLeft);
}

void Mks70Panel::drawPg (juce::Graphics& g) const
{
    // Programmer case.
    const juce::Rectangle<float> pg (14.0f, (float) pgY, 1172.0f, 652.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (pg.translated (0.0f, 4.0f), 6.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4c50), 0.0f, pg.getY(), juce::Colour (0xff3e4044), 0.0f, pg.getBottom(), false));
    g.fillRoundedRectangle (pg, 6.0f);
    g.setColour (juce::Colour (0xff2b2c2f));
    g.drawRoundedRectangle (pg.reduced (1.0f), 6.0f, 2.0f);

    for (const auto& s : sections)
    {
        if (s.area.getX() >= 1196)
            continue;
        g.setColour (pgFrame);
        g.drawRect (s.area, 2);
        g.setColour (pgText);
        g.setFont (bold (12.0f));
        g.drawText (s.title, s.area.withHeight (26), juce::Justification::centred);
    }
    // Logo area (right of VCA).
    const juce::Rectangle<int> logo (818, 222, 358, 462);
    g.setColour (pgFrame);
    g.drawRect (logo, 2);
    g.setColour (pgText);
    g.drawRect (838, 246, 16, 16, 2);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("R", 838, 246, 16, 16, juce::Justification::centred);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("Roland", 860, 242, 120, 24, juce::Justification::centredLeft);
    juce::Path pgText800;
    juce::GlyphArrangement ga;
    ga.addLineOfText (juce::Font (juce::FontOptions (58.0f, juce::Font::bold | juce::Font::italic)), "PG-800", 836.0f, 330.0f);
    ga.createPath (pgText800);
    g.setColour (pgText);
    g.strokePath (pgText800, juce::PathStrokeType (1.8f));
    g.setColour (pgRed);
    g.setFont (bold (10.5f));
    g.drawText ("SYNTHESIZER PROGRAMMER  -  MKS-70 EDITOR", 838, 344, 330, 16, juce::Justification::centredLeft);
    g.setColour (pgText);
    g.setFont (bold (9.0f));
    g.drawText ("TONE NAME", 836, 522, 200, 14, juce::Justification::centredLeft);
    g.drawText ("EDITING", 836, 604, 200, 14, juce::Justification::centredLeft);
    const char* targets[3] = { "TONE A", "TONE B", "A + B" };
    for (int t = 0; t < 3; ++t)
    {
        const auto r = targetKeys[(size_t) t].toFloat();
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff232325), r.getX(), r.getY(), juce::Colour (0xff0c0c0d), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 2.0f);
        const bool on = proc.getTarget() == t;
        if (on)
        {
            g.setColour (pgOrange);
            g.fillRect (r.getX() + 6.0f, r.getBottom() - 5.0f, r.getWidth() - 12.0f, 3.0f);
        }
        g.setColour (on ? juce::Colours::white : juce::Colour (0xffaaaaaa));
        g.setFont (bold (11.0f));
        g.drawText (targets[t], r, juce::Justification::centred);
    }
    g.setColour (textDim.brighter (0.4f));
    g.setFont (juce::FontOptions (10.5f));
    g.drawFittedText ("Every move goes to the MKS-70 at once as SysEx (IPR) on the control channel. "
                      "Nothing is stored until you use WRITE on the unit.",
                      juce::Rectangle<int> (836, 380, 320, 40), juce::Justification::topLeft, 3);

    // FUNCTION keys.
    for (const auto& [r, text, id] : { std::tuple { manualKey, "MANUAL", 30 }, std::tuple { writeKey, "WRITE", 31 } })
    {
        auto f = r.toFloat();
        if (pressedKey == id) f = f.translated (0.0f, 1.0f);
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (r.toFloat().translated (0.0f, 2.0f), 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff232325), f.getX(), f.getY(), juce::Colour (0xff0a0a0b), f.getX(), f.getBottom(), false));
        g.fillRoundedRectangle (f, 2.0f);
        g.setColour (pgText);
        g.setFont (bold (9.0f));
        g.drawText (text, r.getX() - 20, r.getBottom() + 6, r.getWidth() + 40, 12, juce::Justification::centred);
    }
    g.setColour (textDim.brighter (0.4f));
    g.setFont (juce::FontOptions (10.0f));
    g.drawFittedText ("MANUAL sends the whole panel (patch and both tones). WRITE shows how to store on the unit.",
                      juce::Rectangle<int> (1000, 744, 166, 64), juce::Justification::topLeft, 4);
}

void Mks70Panel::paint (juce::Graphics& g)
{
    g.fillAll (bodyBack);
    drawFront (g);

    // Bar under the front.
    g.setColour (barBack);
    g.fillRect (0, barY, designWidth, barH);
    g.setColour (textDim);
    g.setFont (bold (9.5f));
    g.drawText ("OUT", 14, barY + 14, 30, 28, juce::Justification::centredLeft);
    g.drawText ("IN", 220, barY + 14, 20, 28, juce::Justification::centredLeft);
    g.drawText ("CH A", 414, barY + 14, 34, 28, juce::Justification::centredLeft);
    g.drawText ("B", 508, barY + 14, 12, 28, juce::Justification::centredLeft);
    g.drawText ("CTRL", 580, barY + 14, 34, 28, juce::Justification::centredLeft);

    drawPg (g);

    // Patch column.
    for (const auto& s : sections)
    {
        if (s.area.getX() < 1196)
            continue;
        g.setColour (juce::Colour (0xff26272b));
        g.fillRoundedRectangle (s.area.toFloat(), 4.0f);
        g.setColour (juce::Colour (0xff44464c));
        g.drawRoundedRectangle (s.area.toFloat().reduced (0.5f), 4.0f, 1.0f);
        g.setColour (juce::Colour (0xff3e4044));
        g.fillRoundedRectangle (s.area.withHeight (24).toFloat(), 4.0f);
        g.setColour (pgOrange);
        g.fillRect (s.area.getX(), s.area.getY() + 22, s.area.getWidth(), 2);
        g.setColour (pgText);
        g.setFont (bold (11.0f));
        g.drawText (s.title == "PATCH" ? "PATCH  " + patchLabel (proc.getPatchNumber()) : s.title,
                    s.area.withHeight (22).withTrimmedLeft (10), juce::Justification::centredLeft);
    }
    g.setColour (juce::Colour (0xffd8d8d4));
    g.setFont (juce::FontOptions (12.0f));
    for (const auto& l : rowLabels)
        g.drawText (l.text, l.area, juce::Justification::centredLeft);

    // Status line.
    g.setColour (barBack);
    g.fillRect (0, statusY, designWidth, designHeight - statusY);
    g.setColour (status.isEmpty() ? textDim : juce::Colour (0xffe6e6e2));
    g.setFont (juce::FontOptions (12.0f));
    const auto idle = juce::String ("MKS-70 Editor for the Vecoven 3.x firmware. MIDI menus 21, 22, 23 must be ON. ")
                    + (proc.unitAnswered ? "The unit is talking." : "Nothing received from the unit yet.");
    g.drawText (status.isEmpty() ? idle : status, 16, statusY, designWidth - 32, designHeight - statusY, juce::Justification::centredLeft);
}

void Mks70Panel::resized()
{
    const int y = barY + 14, h = 28;
    outBox.setBounds (46, y, 164, h);
    inBox.setBounds (240, y, 164, h);
    chABox.setBounds (448, y, 54, h);
    chBBox.setBounds (520, y, 54, h);
    ctlBox.setBounds (614, y, 54, h);
    getButton.setBounds (688, y, 112, h);
    sendButton.setBounds (806, y, 112, h);
    presetsButton.setBounds (924, y, 86, h);
    backupButton.setBounds (1016, y, 106, h);
    loadButton.setBounds (1128, y, 84, h);
    saveButton.setBounds (1218, y, 84, h);
    recallButton.setBounds (1308, y, 96, h);
}

//==============================================================================
Mks70Editor::Mks70Editor (Mks70Processor& p) : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, Mks70Panel::designWidth, Mks70Panel::designHeight);
    const double aspect = (double) Mks70Panel::designWidth / Mks70Panel::designHeight;
    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (aspect);
        c->setSizeLimits (900, (int) (900 / aspect), 2400, (int) (2400 / aspect));
    }
    setSize (1300, juce::roundToInt (1300 / aspect));
}

void Mks70Editor::paint (juce::Graphics& g) { g.fillAll (juce::Colours::black); }

void Mks70Editor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) Mks70Panel::designWidth));
}
