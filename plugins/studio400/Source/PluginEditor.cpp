#include "PluginEditor.h"

using namespace s400ui;

//==============================================================================
Studio400LookAndFeel::Studio400LookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff111113));
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff3a3a3e));
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, green);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1b1b1e));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff2c4a33));
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, lcdInk);
    setColour (juce::Slider::textBoxTextColourId, green);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff111113));
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff3a3a3e));
    setColour (juce::Label::textColourId, text);
}

void Studio400LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    if (s.getComponentID() == "wheel")
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff555558), c.x - r * 0.4f, c.y - r * 0.5f, juce::Colour (0xff0d0d0e), c.x, c.y + r, true));
        g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
        g.setColour (juce::Colours::black);
        g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 1.5f);
        const float a = (float) (s.getValue() * 0.02);
        const auto dimple = c.getPointOnCircumference (r * 0.62f, a);
        g.setColour (juce::Colour (0xff0a0a0b));
        g.fillEllipse (dimple.x - r * 0.22f, dimple.y - r * 0.22f, r * 0.44f, r * 0.44f);
        return;
    }
    // Scale: 11 ticks around the knob.
    g.setColour (juce::Colour (0xff9a9a9a));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (end - start) * (float) i / 10.0f;
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (r * 0.86f, a), c.getPointOnCircumference (r, a)), 1.0f);
    }
    // Knurled skirt with a drop shadow.
    const float skirt = r * 0.78f;
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.fillEllipse (c.x - skirt, c.y - skirt + 2.5f, 2 * skirt, 2 * skirt);
    g.setColour (juce::Colour (0xff0e0e10));
    g.fillEllipse (c.x - skirt, c.y - skirt, 2 * skirt, 2 * skirt);
    g.setColour (juce::Colour (0xff2c2c30));
    for (int i = 0; i < 36; ++i)
    {
        juce::Path wedge;
        const float a = juce::MathConstants<float>::twoPi * (float) i / 36.0f;
        wedge.addPieSegment (c.x - skirt, c.y - skirt, 2 * skirt, 2 * skirt, a, a + juce::MathConstants<float>::twoPi / 72.0f, 0.0f);
        g.fillPath (wedge);
    }
    // Cap with a soft metallic highlight.
    const float cap = r * 0.6f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6a6a6e), c.x - cap * 0.35f, c.y - cap * 0.45f,
                                             juce::Colour (0xff151517), c.x + cap * 0.3f, c.y + cap, true));
    g.fillEllipse (c.x - cap, c.y - cap, 2 * cap, 2 * cap);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawEllipse (c.x - cap + 0.5f, c.y - cap + 0.5f, 2 * cap - 1.0f, 2 * cap - 1.0f, 1.0f);
    // Pointer.
    const float angle = start + pos * (end - start);
    juce::Path p;
    p.addRoundedRectangle (-1.3f, -cap + 1.0f, 2.6f, cap * 0.62f, 1.0f);
    g.setColour (juce::Colour (0xffe9f6ea));
    g.fillPath (p, juce::AffineTransform::rotation (angle).translated (c));
    juce::ignoreUnused (s);
}

void Studio400LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    juce::Colour top = on ? juce::Colour (0xff8fd29a) : juce::Colour (0xff3a3a3e);
    juce::Colour bottom = on ? juce::Colour (0xff5fae6e) : juce::Colour (0xff242428);
    if (! b.isEnabled()) { top = top.withMultipliedAlpha (0.4f); bottom = bottom.withMultipliedAlpha (0.4f); }
    if (over) { top = top.brighter (0.08f); bottom = bottom.brighter (0.08f); }
    if (down) r.translate (0.0f, 1.0f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 3.0f);
    g.setGradientFill (juce::ColourGradient (top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}

//==============================================================================
ParamKnob::ParamKnob()
{
    knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knob.setRange (0.0, 255.0, 1.0);
    knob.setMouseDragSensitivity (300);
    knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    knob.onValueChange = [this] { if (onChange) onChange ((int) knob.getValue()); repaint(); };
    knob.addMouseListener (this, false);   // right-click on the knob opens the automation menu
    knob.setPopupMenuEnabled (false);
    knob.setTooltip ("Drag to change. Right-click: control this parameter from Logic (Auto 1-8)");
    addAndMakeVisible (knob);
    list.onChange = [this] { if (list.getSelectedId() > 0) knob.setValue (list.getSelectedId() - 1 + knob.getMinimum(), juce::sendNotificationSync); };
    addChildComponent (list);
}

bool ParamKnob::isListKind (s400::ValueKind kind)
{
    using K = s400::ValueKind;
    return kind == K::inMode || kind == K::outMode || kind == K::phase || kind == K::xoverType || kind == K::lpfType || kind == K::gateType || kind == K::reverbType
        || kind == K::wave || kind == K::lfoSelect;
}

void ParamKnob::set (const juce::String& n, int value, s400::ValueKind k, int maxValue, int slot)
{
    autoSlot = slot;
    name = n;
    kind = k;
    auto r = s400::rangeOf (k);
    if (k == s400::ValueKind::ms16 && maxValue > 0) r.hi = maxValue;
    if ((int) knob.getMinimum() != r.lo || (int) knob.getMaximum() != r.hi)
        knob.setRange (r.lo, r.hi, 1.0);
    knob.setValue (value, juce::dontSendNotification);
    const bool showList = isList();
    knob.setVisible (! showList);
    list.setVisible (showList);
    if (showList)
    {
        if (list.getNumItems() != r.hi - r.lo + 1)
        {
            list.clear (juce::dontSendNotification);
            for (int v = r.lo; v <= r.hi; ++v)
                list.addItem (s400::formatValue (k, v), v - r.lo + 1);
        }
        list.setSelectedId (value - r.lo + 1, juce::dontSendNotification);
    }
    repaint();
}

void ParamKnob::resized()
{
    knob.setBounds ((getWidth() - 58) / 2, 2, 58, 58);
    list.setBounds (2, 18, getWidth() - 4, 26);
}

void ParamKnob::paint (juce::Graphics& g)
{
    using namespace s400ui;
    if (autoSlot >= 0)
    {
        g.setColour (amber);
        g.drawEllipse (knob.getBounds().toFloat().reduced (1.0f), 2.2f);
        auto pill = juce::Rectangle<float> ((float) getWidth() - 30.0f, 0.0f, 28.0f, 15.0f);
        g.fillRoundedRectangle (pill, 7.0f);
        g.setColour (juce::Colours::black);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("A" + juce::String (autoSlot + 1), pill, juce::Justification::centred);
    }
    g.setColour (label);
    g.setFont (juce::FontOptions (12.5f));
    g.drawFittedText (name, 2, 60, getWidth() - 4, 28, juce::Justification::centredTop, 2, 0.85f);
    if (isList()) return;   // the list shows the value
    g.setColour (autoSlot >= 0 ? amber : green);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 15.0f, juce::Font::bold));
    g.drawText (juce::String (s400::formatValue (kind, (int) knob.getValue())), 0, 88, getWidth(), 18, juce::Justification::centred);
}

void ParamKnob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && onAssignMenu) onAssignMenu();
}

//==============================================================================
void Studio400Panel::GroupArea::paint (juce::Graphics& g)
{
    for (const auto& c : cards)
    {
        g.setColour (s400ui::card);
        g.fillRoundedRectangle (c.bounds.toFloat(), 5.0f);
        g.setColour (juce::Colour (0xff34343a));
        g.drawRoundedRectangle (c.bounds.toFloat().reduced (0.5f), 5.0f, 1.0f);
        g.setColour (s400ui::green);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (c.title, c.bounds.getX() + 12, c.bounds.getY() + 7, c.bounds.getWidth() - 20, 16, juce::Justification::left);
    }
}

namespace
{
constexpr int headerH = 92, leftW = 250, statusH = 28;

juce::String twoHex (int v) { return juce::String::toHexString (v).paddedLeft ('0', 2).toUpperCase(); }

juce::String shortTitle (const Studio400Processor::ModuleState& m)
{
    if (m.classId >= 0x07 && m.classId <= 0x0a) return "INPUT";
    if (m.classId >= 0x02 && m.classId <= 0x06) return "OUTPUT";
    return m.title();
}
} // namespace

//==============================================================================
PresetsPanel::PresetsPanel (Studio400Processor& p) : proc (p)
{
    list.setModel (this);
    list.setRowHeight (26);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff111113));
    addAndMakeVisible (list);
    search.setTextToShowWhenEmpty ("Search by name or effect", dim);
    search.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff111113));
    search.onTextChange = [this] { applyFilter(); };
    addAndMakeVisible (search);
    recallButton.onClick = [this] { recallSelected(); };
    recallButton.setTooltip ("Sends the preset to the unit's edit buffer. If it has other effects, its User program is loaded first. Nothing is stored on the unit.");
    finderButton.onClick = [this] { proc.getProgramsFolder().createDirectory(); proc.getProgramsFolder().startAsProcess(); };
    closeButton.onClick = [this] { if (onClose) onClose(); };
    for (auto* sl : { &fromBox, &toBox })
    {
        sl->setSliderStyle (juce::Slider::IncDecButtons);
        sl->setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 26);
        sl->setRange (1.0, 100.0, 1.0);
        addAndMakeVisible (sl);
    }
    fromBox.setValue (1.0, juce::dontSendNotification);
    toBox.setValue (100.0, juce::dontSendNotification);
    importButton.onClick = [this]
    {
        if (proc.isImporting()) proc.cancelImport();
        else proc.startImport ((int) fromBox.getValue() - 1, (int) toBox.getValue() - 1, factoryImport.getToggleState() ? 1 : 0);
        updateImportState();
    };
    importButton.setTooltip ("Loads each User program on the unit (LOAD + GET) and saves it here. It changes the program in use, never the unit's memory.");
    for (auto* b : { &userImport, &factoryImport })
    {
        b->setRadioGroupId (4711);
        b->setClickingTogglesState (true);
        addAndMakeVisible (b);
    }
    userImport.setToggleState (true, juce::dontSendNotification);
    auto setBank = [this] (bool factory)
    {
        const double top = factory ? 191.0 : 100.0;
        fromBox.setRange (1.0, top, 1.0);
        toBox.setRange (1.0, top, 1.0);
        fromBox.setValue (1.0, juce::dontSendNotification);
        toBox.setValue (top, juce::dontSendNotification);
    };
    userImport.onClick = [setBank] { setBank (false); };
    factoryImport.onClick = [setBank] { setBank (true); };
    importLabel.setColour (juce::Label::textColourId, dim);
    importLabel.setFont (juce::FontOptions (12.5f));
    for (auto* c : std::initializer_list<juce::Component*> { &recallButton, &finderButton, &closeButton, &importButton, &importLabel })
        addAndMakeVisible (c);
    const char* filterNames[] = { "STEREO", "100% WET", "REVERB", "DELAY", "MOD", "PITCH", "EQ", "DYN" };
    const char* filterTips[] = { "Stereo effects or a stereo output mode", "Every active effect with Dry Level at 0% (for sends and aux returns)",
                                 "Reverbs and PreDelay", "Delays", "Chorus, flanger, phaser, rotary, tremolo, autopan", "Pitch, detune, harmony",
                                 "Graphic and parametric EQ", "Noise gate, compressor" };
    for (int i = 0; i < 8; ++i)
    {
        auto* b = filters.add (new juce::TextButton (filterNames[i]));
        b->setClickingTogglesState (true);
        b->setTooltip (juce::String ("Show only: ") + filterTips[i]);
        b->onClick = [this] { applyFilter(); };
        addAndMakeVisible (b);
    }
    updateImportState();
}

void PresetsPanel::refresh()
{
    all = proc.listPresets();
    applyFilter();
}

void PresetsPanel::applyFilter()
{
    const auto q = search.getText().trim();
    shown.clear();
    int need = 0;
    for (int i = 2; i < filters.size(); ++i)
        if (filters[i]->getToggleState()) need |= 1 << (i - 2);
    for (const auto& p : all)
    {
        if (! (q.isEmpty() || p.name.containsIgnoreCase (q) || p.effects.containsIgnoreCase (q) || p.file.getParentDirectory().getFileName().containsIgnoreCase (q)))
            continue;
        if (filters[0]->getToggleState() && ! p.stereo) continue;
        if (filters[1]->getToggleState() && ! p.wet) continue;
        if ((p.families & need) != need) continue;   // every chosen family must be in the program
        shown.push_back (p);
    }
    list.updateContent();
    list.repaint();
}

void PresetsPanel::updateImportState()
{
    const bool on = proc.isImporting();
    importButton.setButtonText (on ? "STOP" : "IMPORT");
    importLabel.setText (on ? "Reading " + juce::String (juce::jmin (proc.getImportDone() + 1, proc.getImportTotal())) + " of " + juce::String (proc.getImportTotal())
                                  + " from the unit. Do not touch its panel."
                            : "Import programs from the unit, from / to:",
                         juce::dontSendNotification);
    if (! on) refresh();
}

void PresetsPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) shown.size()) return;
    const auto& p = shown[(size_t) row];
    if (selected) { g.setColour (juce::Colour (0xff2c4a33)); g.fillRect (0, 0, w, h); }
    const auto mono = juce::Font::getDefaultMonospacedFontName();
    g.setFont (juce::FontOptions (mono, 13.0f, juce::Font::bold));
    g.setColour (green);
    g.drawText (p.bank < 0 ? juce::String ("  -") : (p.bank == 0 ? "U" : "F") + juce::String (p.number + 1).paddedLeft ('0', 3), 8, 0, 50, h, juce::Justification::left);
    g.setColour (text);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (p.name, 64, 0, (int) (w * 0.30f) - 70, h, juce::Justification::left);
    const int fxX = (int) (w * 0.30f), tagX = (int) (w * 0.56f), ioX = (int) (w * 0.80f);
    g.setColour (dim);
    g.setFont (juce::FontOptions (12.5f));
    g.drawText (p.effects, fxX, 0, tagX - fxX - 6, h, juce::Justification::left);
    // Badges: family, stereo, 100% wet.
    struct Tag { const char* text; juce::uint32 colour; };
    std::vector<Tag> tags;
    const Tag fam[] = { { "RVB", 0xff5b8fd9 }, { "DLY", 0xff4fb38a }, { "MOD", 0xffb07fd6 }, { "PITCH", 0xffd9a24f }, { "EQ", 0xff8f9aa6 }, { "DYN", 0xffd96b5b } };
    for (int i = 0; i < 6; ++i)
        if (p.families & (1 << i)) tags.push_back (fam[i]);
    if (p.stereo) tags.push_back ({ "ST", 0xffe0e0e0 });
    if (p.wet) tags.push_back ({ "WET", 0xff6fd3e8 });
    float x = (float) tagX;
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    for (const auto& t : tags)
    {
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t.text) + 10.0f;
        if (x + tw > ioX - 4) break;
        const juce::Rectangle<float> b (x, h * 0.5f - 8.0f, tw, 16.0f);
        g.setColour (juce::Colour (t.colour).withAlpha (0.18f));
        g.fillRoundedRectangle (b, 3.0f);
        g.setColour (juce::Colour (t.colour));
        g.drawRoundedRectangle (b, 3.0f, 1.0f);
        g.drawText (t.text, b, juce::Justification::centred);
        x += tw + 4.0f;
    }
    g.setColour (dim);
    g.setFont (juce::FontOptions (11.5f));
    g.drawText (p.inOut.isNotEmpty() ? p.inOut : p.file.getParentDirectory().getFileName(), ioX, 0, w - ioX - 8, h, juce::Justification::right);
}

void PresetsPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    list.selectRow (row);
    recallSelected();
}

void PresetsPanel::recallSelected()
{
    const int row = list.getSelectedRow();
    if (row >= 0 && row < (int) shown.size())
        proc.recallPreset (shown[(size_t) row].file);
}

void PresetsPanel::paint (juce::Graphics& g)
{
    g.fillAll (panel);
    g.setColour (text);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawText ("PRESETS", 12, 8, 200, 30, juce::Justification::left);
    g.setColour (dim);
    g.setFont (juce::FontOptions (12.5f));
    g.drawText ("Double-click a preset to send it to the unit (edit buffer, nothing stored). SAVE on the left adds the current program.",
                12, 44, getWidth() - 24, 16, juce::Justification::left);
}

void PresetsPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto top = r.removeFromTop (30);
    closeButton.setBounds (top.removeFromRight (90));
    top.removeFromRight (8);
    finderButton.setBounds (top.removeFromRight (140));
    top.removeFromRight (8);
    recallButton.setBounds (top.removeFromRight (100));
    top.removeFromRight (8);
    search.setBounds (top.removeFromRight (240));
    r.removeFromTop (28);
    auto row = r.removeFromTop (26);
    const int fw = (row.getWidth() - 7 * 6) / 8;
    for (auto* b : filters)
    {
        b->setBounds (row.removeFromLeft (fw));
        row.removeFromLeft (6);
    }
    r.removeFromTop (8);
    auto bottom = r.removeFromBottom (30);
    importButton.setBounds (bottom.removeFromRight (90));
    bottom.removeFromRight (8);
    toBox.setBounds (bottom.removeFromRight (110));
    bottom.removeFromRight (6);
    fromBox.setBounds (bottom.removeFromRight (110));
    bottom.removeFromRight (8);
    factoryImport.setBounds (bottom.removeFromRight (90));
    bottom.removeFromRight (4);
    userImport.setBounds (bottom.removeFromRight (70));
    bottom.removeFromRight (8);
    importLabel.setBounds (bottom);
    r.removeFromBottom (8);
    list.setBounds (r);
}

Studio400Panel::Studio400Panel (Studio400Processor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    bypassKey.onClick = [this] { proc.pressKey (s400::sysex::key::bypass); };
    bypassKey.setTooltip ("Presses BYPASS on the unit. Lit while the unit is in bypass (pressing it on the unit's panel is not seen here)");
    compareKey.onClick = [this] { proc.pressKey (s400::sysex::key::compare); };
    compareKey.setTooltip ("Presses PROGRAM on the unit: compare with the stored program");
    addAndMakeVisible (bypassKey);
    addAndMakeVisible (compareKey);

    // left column
    for (auto* c : { &outPort, &inPort, &sysexCh })
        addAndMakeVisible (c);
    outPort.onChange = [this] { const int i = outPort.getSelectedItemIndex() - 1; proc.setOutputPort (i >= 0 && i < outDevices.size() ? outDevices[i].identifier : juce::String()); };
    inPort.onChange = [this] { const int i = inPort.getSelectedItemIndex() - 1; proc.setInputPort (i >= 0 && i < inDevices.size() ? inDevices[i].identifier : juce::String()); };
    for (int ch = 1; ch <= 16; ++ch)
        sysexCh.addItem ("SysEx ch " + juce::String (ch), ch);
    sysexCh.setSelectedId (proc.getSysexChannel(), juce::dontSendNotification);
    sysexCh.onChange = [this] { proc.setSysexChannel (sysexCh.getSelectedId()); };
    sysexCh.setTooltip ("UTILITY page 3 on the unit: SysEx DevChnl");

    for (auto* b : { &userBank, &factoryBank })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (400);
        addAndMakeVisible (b);
    }
    (proc.getProgramBank() == 1 ? factoryBank : userBank).setToggleState (true, juce::dontSendNotification);
    auto updateRange = [this] { programNumber.setRange (1.0, factoryBank.getToggleState() ? 191.0 : 100.0, 1.0); };
    userBank.onClick = updateRange;
    factoryBank.onClick = updateRange;
    programNumber.setSliderStyle (juce::Slider::IncDecButtons);
    programNumber.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 60, 26);
    updateRange();
    programNumber.setValue (juce::jmax (1, proc.getProgramNumber() + 1), juce::dontSendNotification);
    addAndMakeVisible (programNumber);
    loadButton.onClick = [this] { proc.selectProgram (factoryBank.getToggleState() ? 1 : 0, (int) programNumber.getValue() - 1); };
    loadButton.setTooltip ("Selects this program on the unit and reads it");
    addAndMakeVisible (loadButton);

    getButton.onClick = [this] { proc.requestGet(); };
    getButton.setTooltip ("Reads the unit's current program: effects and every value");
    sendButton.onClick = [this] { proc.sendAllValues(); };
    sendButton.setTooltip ("Sends every value shown here to the unit's current program (not stored on the unit)");
    undoButton.onClick = [this] { proc.requestUndo(); };
    undoButton.setTooltip ("The unit reloads the stored program: edits not stored are lost");
    backupButton.onClick = [this] { proc.requestBackup(); };
    backupButton.setTooltip ("Saves the 100 User programs and the utility settings to Documents/Studio 400 Editor");
    logButton.onClick = [this]
    {
        juce::File f;
        statusLabel.setText (proc.saveLog (f) ? "Log saved: " + f.getFileName() : "Nothing received yet", juce::dontSendNotification);
    };
    logButton.setTooltip ("Saves every SysEx received in this session as a .syx (for decoding)");
    saveButton.onClick = [this]
    {
        auto folder = proc.getProgramsFolder();
        folder.createDirectory();
        const auto name = juce::File::createLegalFileName (proc.suggestedPresetName());
        chooser = std::make_unique<juce::FileChooser> ("Save the program on the Mac", folder.getChildFile (name + ".syx"), "*.syx");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& c)
                              {
                                  const auto f = c.getResult();
                                  if (f == juce::File()) return;
                                  statusLabel.setText (proc.saveProgramFile (f.withFileExtension ("syx")) ? "Saved on the Mac: " + f.getFileName()
                                                                                                          : "Nothing to save: press GET first",
                                                       juce::dontSendNotification);
                                  if (presets.isVisible()) presets.refresh();
                              });
    };
    saveButton.setTooltip ("Saves the current program (effects and values) in Documents/Studio 400 Editor/Programs");
    openButton.onClick = [this]
    {
        auto folder = proc.getProgramsFolder();
        folder.createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Open a program saved on the Mac", folder, "*.syx");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& c)
                              {
                                  const auto f = c.getResult();
                                  if (f == juce::File()) return;
                                  if (! proc.openProgramFile (f))
                                      statusLabel.setText ("Not a Studio 400 Editor program: " + f.getFileName(), juce::dontSendNotification);
                              });
    };
    openButton.setTooltip ("Opens a program saved on the Mac and sends its values to the unit (not stored on the unit)");
    presetsButton.onClick = [this]
    {
        const bool show = ! presets.isVisible();
        presets.setVisible (show);
        presetsButton.setToggleState (show, juce::dontSendNotification);
        if (show) { presets.refresh(); presets.toFront (false); }
    };
    presetsButton.setTooltip ("The preset library on the Mac: recall, and import from the unit");
    presets.onClose = [this] { presets.setVisible (false); presetsButton.setToggleState (false, juce::dontSendNotification); };
    addChildComponent (presets);
    for (auto* b : { &getButton, &sendButton, &undoButton, &backupButton, &saveButton, &openButton, &logButton, &presetsButton })
        addAndMakeVisible (b);
    getButton.setToggleState (true, juce::dontSendNotification);
    getButton.setClickingTogglesState (false);

    for (int i = 0; i < Studio400Processor::numAutoSlots; ++i)
    {
        auto& row = autoRows[(size_t) i];
        row.setTooltip ("Automate \"Auto " + juce::String (i + 1) + "\" in Logic. Right-click a knob to assign it; click here to show its module");
        row.onClick = [this, i] { const auto a = proc.getAutoSlot (i); if (a.module >= 0 && a.module < (int) proc.getModules().size()) selectModule (a.module); };
        addAndMakeVisible (row);
    }

    statusLabel.setFont (juce::FontOptions (13.0f));
    statusLabel.setColour (juce::Label::textColourId, juce::Colour (0xffbbbbbb));
    addAndMakeVisible (statusLabel);

    // module header and groups
    defaultBox.onChange = [this]
    {
        const int idx = defaultBox.getSelectedId() - 1;
        if (idx < 0) return;
        // Loads the library preset on the unit (edit buffer only), then reads every value back.
        proc.setValue (selectedModule, 2, idx);
        statusLabel.setText ("Default " + defaultBox.getText() + " sent: reading the values back", juce::dontSendNotification);
    };
    // FX Type codes found on the unit on 6/12 (slot 1 of a 4 x Mute program, 18h on parameter 1).
    // Delay lengths depend on the slot size, so the delays are listed without them.
    {
        struct T { int code; const char* name; };
        const std::pair<const char*, std::vector<T>> sections[] = {
            { "EQ",        { { 0x00, "GEQ 8" }, { 0x01, "GEQ 15" }, { 0x02, "St GEQ 8" }, { 0x03, "St PEQ 3" }, { 0x04, "PEQ 6" }, { 0x05, "St PEQ 6" } } },
            { "Modulation",{ { 0x06, "Dual Chorus" }, { 0x07, "Quad Chorus" }, { 0x08, "St Dual Chorus" }, { 0x09, "Dual Flange" }, { 0x0a, "Stereo Flange" },
                             { 0x0b, "Dual Phaser" }, { 0x0c, "Stereo Phaser" }, { 0x0d, "Rotary Speaker" }, { 0x0e, "St Tremolo" }, { 0x0f, "AutoPanner" } } },
            { "Pitch",     { { 0x10, "Dual Detune" }, { 0x11, "Quad Detune" }, { 0x12, "St Dual Detune" }, { 0x13, "Dual Pitch" }, { 0x14, "Quad Pitch" },
                             { 0x15, "Stereo Pitch" }, { 0x16, "St Dual Pitch" } } },
            { "Delay",     { { 0x17, "Delay" }, { 0x18, "Dual Delay" }, { 0x19, "Quad Delay" }, { 0x1a, "Stereo Delay" }, { 0x1b, "St Dual Delay" },
                             { 0x1c, "Analog Delay" }, { 0x1d, "St Analog Delay" }, { 0x1e, "Chorus/Delay" }, { 0x1f, "Flange/Delay" } } },
            { "Reverb",    { { 0x20, "PreDelay" }, { 0x21, "Reverb" }, { 0x22, "Dual Reverb" }, { 0x23, "St Dual Reverb" }, { 0x24, "Gated Reverb" } } },
            { "Other",     { { 0x25, "Noise Gate" }, { 0x26, "Compressor (?)" }, { 0x27, "Mute" }, { 0x28, "Thru" } } } };
        for (const auto& [title, items] : sections)
        {
            typeBox.addSectionHeading (title);
            for (const auto& t : items)
                typeBox.addItem (t.name, t.code + 1);
        }
    }
    typeBox.onChange = [this]
    {
        const int code = typeBox.getSelectedId() - 1;
        if (code < 0 || selectedModule < 0 || selectedModule >= (int) proc.getModules().size()) return;
        if (proc.getValue (selectedModule, 1) == code) return;
        // Changes the effect in this slot (edit buffer only); the unit loads it, then everything is read again.
        pendingTypeModule = selectedModule;
        pendingTypeValue = code;
        pendingTypeMs = juce::Time::getMillisecondCounterHiRes();
        proc.setValue (selectedModule, 1, code);
        statusLabel.setText ("FX Type " + typeBox.getText() + " sent to slot " + juce::String (selectedModule + 1) + ": the unit loads it, then reading back",
                             juce::dontSendNotification);
    };
    for (int d = 0; d < Studio400Processor::numDivisions; ++d)
        syncBox.addItem (d == 0 ? juce::String ("Sync off") : "Sync " + juce::String (Studio400Processor::divisions[d].name), d + 1);
    syncBox.onChange = [this]
    {
        const int d = syncBox.getSelectedId() - 1;
        if (d < 0) return;
        proc.setSyncDivision (selectedModule, d);
        const double bpm = proc.getHostBpm();
        statusLabel.setText (d == 0 ? "Sync off: Delay Time is free again"
                                    : bpm > 0.0 ? "Delay Time follows the song: " + juce::String (Studio400Processor::divisions[d].name) + " at " + juce::String (bpm, 1) + " BPM"
                                                : "Sync set: Delay Time follows the song as soon as Logic plays or the track is selected",
                             juce::dontSendNotification);
        refreshValues();
    };
    syncBox.setTooltip ("Delay Time locked to the song tempo (dotted . and triplet T too). It follows tempo changes. Edit buffer only");
    addAndMakeVisible (syncBox);
    typeBox.setTooltip ("Effect in this slot (page 1, FX Type on the unit). Edit buffer only: STORE on the unit to keep it");
    addAndMakeVisible (typeBox);
    defaultBox.setTooltip ("Library preset of this effect (page 1, Default on the unit). Custom = edited. Not stored on the unit");
    addAndMakeVisible (defaultBox);
    viewport.setViewedComponent (&groupArea, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    setSize (designWidth, designHeight);
    refreshPorts();
    rebuild();
    proc.addChangeListener (this);
    startTimerHz (10);
}

Studio400Panel::~Studio400Panel()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

//==============================================================================
std::vector<Studio400Panel::Param> Studio400Panel::paramsOf (int module) const
{
    std::vector<Param> out;
    const auto& mods = proc.getModules();
    if (module < 0 || module >= (int) mods.size())
        return out;
    const auto& m = mods[(size_t) module];
    if (const auto* f = m.fx())
        for (int i = 0; i < f->numParams; ++i)
            out.push_back ({ f->params[i].number, f->params[i].name, s400::groupOf (f->params[i].name) });
    // Parameters the table does not name (Modifiers, In/Out modes, or more values than documented),
    // addressed by their byte position in the block.
    const int used = m.fx() != nullptr ? s400::bytesUsed (m.fx(), m.values.size()) : 0;
    for (int i = used; i < (int) m.values.size(); ++i)
    {
        const juce::String named (m.classId == 0x01 && m.values.size() == 64 ? juce::String (s400::modifierParamName (i))
                                                                              : juce::String (s400::ioParamName (m.classId, i)));
        const auto name = named.isNotEmpty() ? named : "Byte " + juce::String (i);
        out.push_back ({ i, name, named.isNotEmpty() ? s400::groupOf (name.toRawUTF8()) : s400::Group::other });
    }
    return out;
}

juce::String Studio400Panel::paramName (int module, int number) const
{
    for (const auto& p : paramsOf (module))
        if (p.number == number) return p.name;
    return "P" + juce::String (number);
}

void Studio400Panel::selectModule (int m)
{
    selectedModule = m;
    lastLayoutSignature = -1;
    viewport.setViewPosition (0, 0);
    rebuild();
}

void Studio400Panel::showAssignMenu (int module, int number)
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Control from Logic: " + paramName (module, number));
    const int current = proc.autoSlotOf (module, number);
    for (int i = 0; i < Studio400Processor::numAutoSlots; ++i)
    {
        const auto a = proc.getAutoSlot (i);
        juce::String text = "Auto " + juce::String (i + 1);
        if (a.module >= 0 && i != current)
            text << "  (now: " << paramName (a.module, a.parameter) << ", module " << (a.module + 1) << ")";
        menu.addItem (i + 1, text, true, i == current);
    }
    menu.addSeparator();
    menu.addItem (100, "No automation", current >= 0);
    menu.showMenuAsync (juce::PopupMenu::Options(), [this, module, number, current] (int r)
    {
        if (r >= 1 && r <= Studio400Processor::numAutoSlots)
            proc.assignAuto (r - 1, module, number);
        else if (r == 100 && current >= 0)
            proc.assignAuto (current, -1, -1);
        refreshValues();
    });
}

void Studio400Panel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    const auto s = proc.takeStatus();
    if (s.isNotEmpty())
        statusLabel.setText (s, juce::dontSendNotification);
    rebuild();   // after the status: it may report an FX Type change
    bypassKey.setToggleState (proc.bypassOn, juce::dontSendNotification);
    compareKey.setToggleState (proc.compareOn, juce::dontSendNotification);
    if (presets.isVisible()) presets.updateImportState();
    if (proc.getProgramNumber() >= 0)
    {
        (proc.getProgramBank() == 1 ? factoryBank : userBank).setToggleState (true, juce::dontSendNotification);
        programNumber.setRange (1.0, proc.getProgramBank() == 1 ? 191.0 : 100.0, 1.0);
        programNumber.setValue (proc.getProgramNumber() + 1, juce::dontSendNotification);
    }
}

void Studio400Panel::timerCallback()
{
    if (proc.midiInActivity.exchange (false) || proc.midiOutActivity.exchange (false))
        repaint (0, getHeight() - statusH, 20, statusH);
    static int tick = 0;
    if (++tick % 30 == 0)
        refreshPorts();
    if (pendingTypeModule >= 0 && tick % 5 == 0)
        refreshValues();   // to report the FX Type change, or that the unit did not take it
}

void Studio400Panel::refreshPorts()
{
    const auto outs = juce::MidiOutput::getAvailableDevices();
    const auto ins = juce::MidiInput::getAvailableDevices();
    if (outs == outDevices && ins == inDevices && outPort.getNumItems() > 0)
        return;
    outDevices = outs;
    inDevices = ins;
    auto fill = [] (juce::ComboBox& box, const juce::Array<juce::MidiDeviceInfo>& devices, const juce::String& current, const char* none)
    {
        box.clear (juce::dontSendNotification);
        box.addItem (none, 1);
        int selected = 1;
        for (int i = 0; i < devices.size(); ++i)
        {
            box.addItem (devices[i].name, i + 2);
            if (devices[i].name == current) selected = i + 2;
        }
        box.setSelectedId (selected, juce::dontSendNotification);
    };
    fill (outPort, outDevices, proc.getOutputPortName(), "MIDI OUT: none");
    fill (inPort, inDevices, proc.getInputPortName(), "MIDI IN: none");
    outPort.setTooltip ("Port to the Studio 400 MIDI IN (USB Uno OUT)");
    inPort.setTooltip ("Port from the Studio 400 MIDI OUT (USB Uno IN)");
}

void Studio400Panel::rebuild()
{
    const auto& mods = proc.getModules();
    if (selectedModule >= (int) mods.size())
        selectedModule = 0;

    int signature = (int) mods.size() * 1000 + selectedModule;
    for (const auto& m : mods) signature = signature * 31 + m.classId * 256 + m.effectId + (int) m.values.size();
    if (signature != lastLayoutSignature)
    {
        lastLayoutSignature = signature;
        moduleTabs.clear();
        onOffKeys.clear();
        int fxIndex = 0;
        for (int i = 0; i < (int) mods.size(); ++i)
        {
            const auto& m = mods[(size_t) i];
            auto* b = moduleTabs.add (new juce::TextButton (m.isEffect() ? juce::String (++fxIndex) + "  " + m.title() : shortTitle (m)));
            b->setTooltip (juce::String ("Module ") + juce::String (i + 1) + ": class " + s400::sysex::className (m.classId)
                           + ", ID " + twoHex (m.effectId) + "h");
            b->onClick = [this, i] { selectModule (i); };
            addAndMakeVisible (b);
            auto* k = onOffKeys.add (new juce::TextButton ("ON"));
            k->setClickingTogglesState (true);
            k->setTooltip ("Switches this effect on or off on the unit");
            k->onClick = [this, i, k]
            {
                proc.setValue (i, 0, k->getToggleState() ? 1 : 0);
                touchedModule = i;
                touchedParam = 0;
                refreshValues();
            };
            k->setVisible (m.isEffect());
            if (m.isEffect()) addAndMakeVisible (k);
        }
        // Default list of the selected module.
        defaultBox.clear (juce::dontSendNotification);
        if (selectedModule < (int) mods.size() && mods[(size_t) selectedModule].isEffect())
        {
            const auto names = s400::defaultsOf (mods[(size_t) selectedModule].effectId);
            for (size_t n = 0; n < names.size(); ++n)
                defaultBox.addItem (names[n], (int) n + 1);
        }

        knobs.clear();
        shownParams.clear();
        auto params = paramsOf (selectedModule);
        // Function order; inside a group the unit's order.
        std::stable_sort (params.begin(), params.end(), [] (const Param& a, const Param& b) { return (int) a.group < (int) b.group; });
        for (const auto& p : params)
        {
            if (p.group == s400::Group::hidden)
                continue;
            shownParams.push_back (p);
            auto* k = knobs.add (new ParamKnob());
            const int number = p.number;
            k->onChange = [this, number] (int v)
            {
                proc.setValue (selectedModule, number, v);
                touchedModule = selectedModule;
                touchedParam = number;
                repaint (0, 0, getWidth(), headerH);
            };
            k->onAssignMenu = [this, number] { showAssignMenu (selectedModule, number); };
            groupArea.addAndMakeVisible (k);
        }
        resized();
    }
    refreshValues();
}

void Studio400Panel::refreshValues()
{
    const auto& mods = proc.getModules();
    const bool haveModule = ! mods.empty() && selectedModule < (int) mods.size();
    if (haveModule)
    {
        const auto& m = mods[(size_t) selectedModule];
        for (size_t i = 0; i < shownParams.size() && i < (size_t) knobs.size(); ++i)
        {
            const int n = shownParams[i].number;
            knobs[(int) i]->set (shownParams[i].name, proc.getValue (selectedModule, n), proc.getKind (selectedModule, n),
                                 s400::maxDelayMs (m.fx()), proc.autoSlotOf (selectedModule, n));
        }
        const bool canSync = proc.delayTimeParam (selectedModule) >= 0;
        syncBox.setVisible (canSync);
        if (canSync) syncBox.setSelectedId (proc.getSyncDivision (selectedModule) + 1, juce::dontSendNotification);
        const int type = m.isEffect() && m.values.size() > 1 ? proc.getValue (selectedModule, 1) : -1;
        typeBox.setVisible (m.isEffect() && type >= 0);
        if (type >= 0 && typeBox.indexOfItemId (type + 1) >= 0) typeBox.setSelectedId (type + 1, juce::dontSendNotification);
        else if (type >= 0) typeBox.setText ("Type " + juce::String::toHexString (type), juce::dontSendNotification);
        if (pendingTypeModule >= 0)
        {
            const auto now = juce::Time::getMillisecondCounterHiRes();
            if (pendingTypeModule < (int) mods.size() && now - pendingTypeMs > 1500.0
                && proc.getValue (pendingTypeModule, 1) == pendingTypeValue && ! mods[(size_t) pendingTypeModule].values.empty()
                && mods[(size_t) pendingTypeModule].title().isNotEmpty())
            {
                statusLabel.setText ("Slot " + juce::String (pendingTypeModule + 1) + " now: " + mods[(size_t) pendingTypeModule].title()
                                         + " (edit buffer: STORE on the unit to keep it)", juce::dontSendNotification);
                pendingTypeModule = -1;
            }
            else if (now - pendingTypeMs > 6000.0)
            {
                statusLabel.setText ("The unit did not take that effect in slot " + juce::String (pendingTypeModule + 1)
                                         + " (maybe not enough DSP in this configuration): press GET", juce::dontSendNotification);
                pendingTypeModule = -1;
            }
        }
        const int def = m.isEffect() && m.values.size() > 2 ? proc.getValue (selectedModule, 2) : -1;
        defaultBox.setVisible (m.isEffect() && defaultBox.getNumItems() > 0);
        if (def == 0xff) defaultBox.setText ("Custom", juce::dontSendNotification);
        else if (def >= 0) defaultBox.setSelectedId (def + 1, juce::dontSendNotification);
    }
    else
    {
        defaultBox.setVisible (false);
        typeBox.setVisible (false);
        syncBox.setVisible (false);
    }
    for (int i = 0; i < moduleTabs.size(); ++i)
    {
        moduleTabs[i]->setToggleState (i == selectedModule, juce::dontSendNotification);
        const auto& m = mods[(size_t) i];
        const bool on = ! m.values.empty() && proc.getValue (i, 0) != 0;
        moduleTabs[i]->setAlpha (m.isEffect() && ! m.values.empty() && ! on ? 0.55f : 1.0f);
        if (i < onOffKeys.size())
        {
            // No values read for this module (GET not answered): show it as unknown and do not send.
            const bool known = ! m.values.empty();
            onOffKeys[i]->setEnabled (known);
            onOffKeys[i]->setToggleState (on, juce::dontSendNotification);
            onOffKeys[i]->setButtonText (! known ? "--" : on ? "ON" : "OFF");
        }
    }

    for (int i = 0; i < Studio400Processor::numAutoSlots; ++i)
    {
        const auto a = proc.getAutoSlot (i);
        juce::String t = "Auto " + juce::String (i + 1) + "   ";
        if (a.module >= 0 && a.module < (int) mods.size())
            t << juce::String (a.module + 1) << " " << shortTitle (mods[(size_t) a.module]).substring (0, 10) << " · " << paramName (a.module, a.parameter);
        else if (a.module >= 0)
            t << "module " << (a.module + 1) << " (not in this program)";
        else
            t << "-";
        autoRows[(size_t) i].setButtonText (t);
        autoRows[(size_t) i].setToggleState (a.module >= 0 && a.module == selectedModule, juce::dontSendNotification);
    }
    repaint();
}

juce::String Studio400Panel::routingText() const
{
    const auto& mods = proc.getModules();
    juce::String in, out;
    for (int i = 0; i < (int) mods.size(); ++i)
    {
        const auto& m = mods[(size_t) i];
        if (m.values.empty()) continue;
        if (m.classId >= 0x07 && m.classId <= 0x0a) in = s400::formatValue (s400::ValueKind::inMode, m.values[0]);
        if (m.classId >= 0x02 && m.classId <= 0x06) out = s400::formatValue (s400::ValueKind::outMode, m.values[0]);
    }
    if (in.isEmpty() && out.isEmpty()) return {};
    juce::String t = "Inputs: " + (in.isNotEmpty() ? in : juce::String ("?"));
    if (in == "7 Quad Mono")
    {
        // Seen on the unit's display 5/12: in Quad Mono every input feeds only its own effect.
        t << "  (";
        int fx = 0;
        for (const auto& m : mods)
            if (m.isEffect() && fx < 4) { t << (fx > 0 ? ", " : "") << "IN " << (fx + 1) << " > " << (fx + 1); ++fx; }
        t << ")";
    }
    t << "     Outputs: " << (out.isNotEmpty() ? out : juce::String ("?"));
    return t;
}

//==============================================================================
void Studio400Panel::layoutModuleTabs()
{
    if (moduleTabs.isEmpty())
        return;
    auto area = juce::Rectangle<int> (leftW + 12, headerH + 10, getWidth() - leftW - 24, 36);
    const int gap = 6;
    int total = 0;
    std::vector<int> widths;
    for (auto* b : moduleTabs)
    {
        const int w = juce::jmax (90, juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (14.0f), b->getButtonText()) + 28)
                      + (onOffKeys.size() > (int) widths.size() && onOffKeys[(int) widths.size()]->isVisible() ? 48 : 0);
        widths.push_back (w);
        total += w + gap;
    }
    const float scale = total > area.getWidth() ? (float) area.getWidth() / (float) total : 1.0f;
    for (int i = 0; i < moduleTabs.size(); ++i)
    {
        auto r = area.removeFromLeft ((int) (widths[(size_t) i] * scale));
        if (i < onOffKeys.size() && onOffKeys[i]->isVisible())
            onOffKeys[i]->setBounds (r.removeFromRight ((int) (46 * scale)).withTrimmedLeft (2));
        moduleTabs[i]->setBounds (r);
        area.removeFromLeft ((int) (gap * scale));
    }
}

void Studio400Panel::resized()
{
    const int W = getWidth();
    compareKey.setBounds (W - 204, 25, 92, 30);
    bypassKey.setBounds (W - 104, 25, 92, 30);

    // left column
    auto left = juce::Rectangle<int> (12, headerH + 26, leftW - 24, getHeight() - headerH - statusH - 30);
    outPort.setBounds (left.removeFromTop (26)); left.removeFromTop (5);
    inPort.setBounds (left.removeFromTop (26)); left.removeFromTop (5);
    sysexCh.setBounds (left.removeFromTop (26)); left.removeFromTop (28);
    auto banks = left.removeFromTop (28);
    userBank.setBounds (banks.removeFromLeft (banks.getWidth() / 2 - 3));
    factoryBank.setBounds (banks.removeFromRight (banks.getWidth() - 6));
    left.removeFromTop (6);
    auto row = left.removeFromTop (28);
    loadButton.setBounds (row.removeFromRight (70));
    programNumber.setBounds (row.withTrimmedRight (8));
    left.removeFromTop (28);
    auto pair = [&left] (juce::Button& a, juce::Button& b)
    {
        auto r = left.removeFromTop (30);
        a.setBounds (r.removeFromLeft (r.getWidth() / 2 - 4));
        b.setBounds (r.removeFromRight (r.getWidth() - 8));
        left.removeFromTop (6);
    };
    pair (getButton, sendButton);
    pair (undoButton, backupButton);
    left.removeFromTop (22);
    pair (saveButton, openButton);
    {
        auto r = left.removeFromTop (24);
        logButton.setBounds (r.removeFromLeft (r.getWidth() / 2 - 4));
        presetsButton.setBounds (r.removeFromRight (r.getWidth() - 8));
    }
    left.removeFromTop (28);
    for (auto& r : autoRows)
    {
        r.setBounds (left.removeFromTop (20));
        left.removeFromTop (2);
    }
    statusLabel.setBounds (24, getHeight() - statusH, W - 30, statusH);

    // modules
    layoutModuleTabs();
    const int rightX = leftW + 12, rightW = W - leftW - 24;
    defaultBox.setBounds (rightX + rightW - 230, headerH + 76, 230, 30);
    typeBox.setBounds (rightX, headerH + 76, 250, 30);
    syncBox.setBounds (rightX + 260, headerH + 76, 130, 30);
    viewport.setBounds (rightX, headerH + 116, rightW, getHeight() - headerH - statusH - 122);
    presets.setBounds (leftW, headerH, getWidth() - leftW, getHeight() - headerH - statusH);

    // group cards, flowing left to right
    const int areaW = viewport.getWidth() - 12, gap = 10;
    const int maxRowW = juce::jmax (ParamKnob::cellW * 2, areaW - 16);
    groupArea.cards.clear();
    int x = 0, y = 0, rowH = 0;
    size_t i = 0;
    while (i < shownParams.size())
    {
        const auto g = shownParams[i].group;
        size_t end = i;
        while (end < shownParams.size() && shownParams[end].group == g) ++end;
        // place items inside the card: list values (names) take two cells
        std::vector<juce::Rectangle<int>> cells;
        int cx = 0, cy = 0, cardW = 0;
        for (size_t k = i; k < end; ++k)
        {
            const int cw = ParamKnob::isListKind (proc.getKind (selectedModule, shownParams[k].number)) ? ParamKnob::cellW * 2 : ParamKnob::cellW;
            if (cx > 0 && cx + cw > maxRowW) { cx = 0; cy += ParamKnob::cellH; }
            cells.push_back ({ cx, cy, cw, ParamKnob::cellH });
            cx += cw;
            cardW = juce::jmax (cardW, cx);
        }
        const int w = 16 + cardW, h = 32 + cy + ParamKnob::cellH;
        if (x > 0 && x + w > areaW) { x = 0; y += rowH + gap; rowH = 0; }
        groupArea.cards.push_back ({ { x, y, w, h }, s400::groupTitle (g) });
        for (size_t k = i; k < end; ++k)
            knobs[(int) k]->setBounds (cells[k - i].translated (x + 8, y + 28));
        x += w + gap;
        rowH = juce::jmax (rowH, h);
        i = end;
    }
    groupArea.setSize (areaW, juce::jmax (y + rowH + 4, 10));
    repaint();
}

//==============================================================================
void Studio400Panel::paint (juce::Graphics& g)
{
    using namespace s400ui;
    g.fillAll (panel);
    paintHeader (g);

    // left column captions
    auto caption = [&g] (const juce::String& t, int y)
    {
        g.setColour (green);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText (t, 12, y, leftW - 24, 16, juce::Justification::left);
    };
    caption ("MIDI", headerH + 8);
    caption ("PROGRAM ON THE UNIT", userBank.getY() - 20);
    caption ("UNIT (EDIT BUFFER)", getButton.getY() - 20);
    caption ("PROGRAMS ON THE MAC", saveButton.getY() - 20);
    caption ("LOGIC AUTOMATION", autoRows[0].getY() - 20);
    g.setColour (juce::Colours::black);
    g.fillRect (leftW - 1, headerH, 1, getHeight() - headerH - statusH);

    // module header
    const auto& mods = proc.getModules();
    const int rightX = leftW + 12, rightW = getWidth() - leftW - 24;
    if (mods.empty())
    {
        g.setColour (label);
        g.setFont (juce::FontOptions (15.0f));
        g.drawFittedText ("Press GET to read the program that is on the unit now,\nor choose a program on the left and press LOAD.",
                          rightX + 8, headerH + 70, rightW - 16, 60, juce::Justification::topLeft, 3);
    }
    else
    {
        g.setColour (dim);
        g.setFont (juce::FontOptions (12.5f));
        g.drawText (routingText(), rightX + 2, headerH + 50, rightW, 18, juce::Justification::left);

        const auto& m = mods[(size_t) juce::jlimit (0, (int) mods.size() - 1, selectedModule)];
        g.setColour (text);
        g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
        const juce::String title = m.isEffect() ? m.title() : shortTitle (m) + (m.classId == 0x01 ? "  (LFO and dynamics: links not shown)" : "");
        if (! m.isEffect() || m.values.size() < 2)   // effects: the FX Type menu shows the name
            g.drawText (title, rightX + 2, headerH + 76, rightW - 420, 30, juce::Justification::left);
        if (m.isEffect())
        {
            g.setColour (dim);
            g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawText (juce::String (s400::sizeLabel (m.classId)) + "   DEFAULT", rightX + rightW - 400, headerH + 76, 160, 30, juce::Justification::right);
        }
    }

    // status line
    g.setColour (juce::Colour (0xff0f0f11));
    g.fillRect (0, getHeight() - statusH, getWidth(), statusH);
    g.setColour (proc.isInputOpen() && proc.isOutputOpen() ? green : amber);
    g.fillEllipse (9.0f, (float) getHeight() - statusH / 2.0f - 4.0f, 8.0f, 8.0f);
}

void Studio400Panel::paintHeader (juce::Graphics& g)
{
    using namespace s400ui;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff26262a), 0, 0, juce::Colour (0xff121214), 0, (float) headerH, false));
    g.fillRect (0, 0, getWidth(), headerH);
    g.setColour (juce::Colours::black);
    g.fillRect (0, headerH - 2, getWidth(), 2);
    g.setColour (juce::Colour (0xffe8e8e8));
    g.setFont (juce::FontOptions (juce::Font::getDefaultSerifFontName(), 25.0f, juce::Font::italic));
    g.drawText ("Quad 400", 22, 16, 140, 30, juce::Justification::left);
    g.setColour (dim);
    g.setFont (juce::FontOptions (10.0f));
    g.drawText ("STUDIO 400 EDITOR  v1.0", 24, 46, 150, 14, juce::Justification::left);

    // LCD strip
    const auto r = juce::Rectangle<float> (176.0f, 10.0f, (float) getWidth() - 176.0f - 222.0f, (float) headerH - 22.0f);
    g.setColour (juce::Colour (0xff050505));
    g.fillRoundedRectangle (r.expanded (3.0f), 4.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffa4dcac), r.getX(), r.getY(), lcd.darker (0.08f), r.getX(), r.getBottom(), false));
    g.fillRect (r);
    g.setColour (lcdInk);
    const auto mono = juce::Font::getDefaultMonospacedFontName();
    const int bank = proc.getProgramBank(), number = proc.getProgramNumber();
    const int x0 = (int) r.getX() + 10, y0 = (int) r.getY();
    g.setFont (juce::FontOptions (mono, 34.0f, juce::Font::bold));
    g.drawText (number >= 0 ? juce::String (number + 1) : juce::String ("--"), x0, y0 + 6, 84, 38, juce::Justification::left);
    g.setFont (juce::FontOptions (mono, 9.5f, juce::Font::bold));
    g.drawText (number < 0 ? "PROGRAM ?" : bank == 1 ? "FACTORY PRG" : "USER PRG", x0, y0 + 48, 84, 12, juce::Justification::left);

    // Line 1 as on the unit's main screen: "1:Rvb 2:GtRv 3:Dly 4:Cho".
    const auto& mods = proc.getModules();
    juce::String line1;
    int fx = 0;
    for (const auto& m : mods)
        if (m.isEffect()) line1 << (fx > 0 ? " " : "") << ++fx << ":" << s400::shortFxName (m.effectId);
    const int textW = (int) r.getWidth() - 456;
    g.setFont (juce::FontOptions (mono, 19.0f, juce::Font::bold));
    g.drawText (line1.isNotEmpty() ? line1 : juce::String ("Not read yet: press GET"), x0 + 92, y0 + 3, textW, 24, juce::Justification::left);

    // Line 2: program name (the number and name come from LOAD or a Program Change; GET alone does not give them).
    juce::String name = proc.getProgramName();
    if (number < 0)
        name = mods.empty() ? "" : "Name: choose the program, press LOAD";
    else if (name.isEmpty())
        name = "(name not read)";
    g.setFont (juce::FontOptions (mono, 13.0f, juce::Font::bold));
    g.drawText (name, x0 + 92, y0 + 29, textW, 18, juce::Justification::left);

    // Line 3: last value touched.
    juce::String touched = "Turn a knob: its value shows here";
    if (touchedModule >= 0 && touchedModule < (int) mods.size())
        touched = juce::String (touchedModule + 1) + " " + shortTitle (mods[(size_t) touchedModule]) + " > " + paramName (touchedModule, touchedParam)
                  + "  " + juce::String (s400::formatValue (proc.getKind (touchedModule, touchedParam), proc.getValue (touchedModule, touchedParam)));
    g.setFont (juce::FontOptions (mono, 13.0f, juce::Font::plain));
    g.drawText (touched, x0 + 92, y0 + 48, textW, 18, juce::Justification::left);

    // input levels
    const auto levels = proc.getInputLevels();
    g.setFont (juce::FontOptions (mono, 9.5f, juce::Font::bold));
    for (int i = 0; i < 4; ++i)
    {
        const float bx = r.getRight() - 352.0f, by = r.getY() + 10.0f + i * 14.0f;
        g.drawText ("GAIN" + juce::String (i + 1), (int) bx, (int) by - 2, 34, 10, juce::Justification::left);
        const auto bar = juce::Rectangle<float> (bx + 34.0f, by, 50.0f, 6.0f);
        g.drawRect (bar, 1.0f);
        g.fillRect (bar.withWidth (50.0f * juce::jlimit (0, 100, levels[(size_t) i]) / 100.0f));
    }
    paintRouting (g, { r.getRight() - 258.0f, r.getY() + 4.0f, 252.0f, r.getHeight() - 8.0f });
}

namespace
{
    // Which jacks a mode uses and which of them are stereo pairs, as drawn by the unit's
    // Effect Routing Matrix (photos 5/12). Index = raw value. Pair p = jacks p and p+1.
    struct Jacks { int used; int pairs; };   // bit masks, bit 0 = jack 1
    const Jacks inJacks[9]  = { {1,0}, {3,0}, {3,0}, {3,1}, {7,2}, {7,1}, {15,0}, {15,1}, {15,5} };
    const Jacks outJacks[9] = { {1,0}, {3,0}, {3,0}, {3,1}, {7,2}, {15,0}, {15,1}, {15,5}, {15,5} };
}

void Studio400Panel::paintRouting (juce::Graphics& g, juce::Rectangle<float> r) const
{
    using namespace s400ui;
    const auto& mods = proc.getModules();
    int in = -1, out = -1;
    std::vector<const Studio400Processor::ModuleState*> fx;
    for (const auto& m : mods)
    {
        if (m.isEffect()) fx.push_back (&m);
        if (m.values.empty()) continue;
        if (m.classId >= 0x07 && m.classId <= 0x0a) in = m.values[0];
        if (m.classId >= 0x02 && m.classId <= 0x06) out = m.values[0];
    }
    const auto mono = juce::Font::getDefaultMonospacedFontName();
    const float rowH = (r.getHeight() - 4.0f) / 4.0f;
    auto rowY = [&] (int i) { return r.getY() + 2.0f + rowH * (i + 0.5f); };
    const float inL = r.getX() + 24.0f, inR = r.getX() + 74.0f, boxL = inR + 4.0f, boxR = boxL + 54.0f, outL = boxR + 4.0f, outR = r.getRight() - 34.0f;
    const auto faint = lcdInk.withAlpha (0.16f);
    auto line = [&] (float x1, float x2, float y, bool on)
    {
        g.setColour (on ? lcdInk : faint);
        if (on) { const float dash[] = { 5.0f, 2.5f }; g.drawDashedLine ({ x1, y, x2, y }, dash, 2, 1.6f); }
        else g.drawLine (x1, y, x2, y, 1.0f);
    };
    g.setFont (juce::FontOptions (mono, 9.0f, juce::Font::bold));
    const Jacks ij = in >= 0 && in < 9 ? inJacks[in] : Jacks { 0, 0 };
    const Jacks oj = out >= 0 && out < 9 ? outJacks[out] : Jacks { 0, 0 };
    for (int i = 0; i < 4; ++i)
    {
        const float y = rowY (i);
        const bool inOn = (ij.used >> i) & 1, outOn = (oj.used >> i) & 1;
        g.setColour (inOn ? lcdInk : faint);
        g.drawText ("IN" + juce::String (i + 1), (int) r.getX(), (int) y - 6, 24, 12, juce::Justification::left);
        line (inL, inR, y, inOn);
        g.setColour (outOn ? lcdInk : faint);
        g.drawText ("OUT" + juce::String (i + 1), (int) outR + 2, (int) y - 6, 32, 12, juce::Justification::right);
        line (outL, outR, y, outOn);
        // stereo pairs: a bar joining the two jacks, as on the unit
        g.setColour (lcdInk);
        if ((ij.pairs >> i) & 1) g.fillRect (inL - 1.0f, y, 2.0f, rowH);
        if ((oj.pairs >> i) & 1) g.fillRect (outR - 1.0f, y, 2.0f, rowH);
    }
    // effect modules, top to bottom; crossed out when off (like the unit's matrix)
    for (int i = 0; i < 4; ++i)
    {
        const auto box = juce::Rectangle<float> (boxL, rowY (i) - rowH * 0.42f, boxR - boxL, rowH * 0.84f);
        if (i >= (int) fx.size()) { g.setColour (faint); g.drawRoundedRectangle (box, 3.0f, 1.0f); continue; }
        const auto& m = *fx[(size_t) i];
        const bool on = ! m.values.empty() && m.values[0] != 0;
        g.setColour (lcdInk);
        g.drawRoundedRectangle (box, 3.0f, 1.4f);
        g.drawText (juce::String (i + 1) + ":" + s400::shortFxName (m.effectId), box.toNearestInt(), juce::Justification::centred);
        if (! on) g.drawLine (box.getX() + 2.0f, box.getCentreY(), box.getRight() - 2.0f, box.getCentreY(), 1.4f);
    }
}

//==============================================================================
Studio400Editor::Studio400Editor (Studio400Processor& p) : AudioProcessorEditor (&p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, Studio400Panel::designWidth, Studio400Panel::designHeight);
    const double aspect = (double) Studio400Panel::designWidth / Studio400Panel::designHeight;
    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (aspect);
        c->setSizeLimits (800, juce::roundToInt (800 / aspect), 2400, juce::roundToInt (2400 / aspect));
    }
    const int w = juce::jlimit (800, 2400, p.getEditorWidth());
    setSize (w, juce::roundToInt (w / aspect));
}

void Studio400Editor::paint (juce::Graphics& g) { g.fillAll (juce::Colours::black); }

void Studio400Editor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) Studio400Panel::designWidth));
    if (auto* p = dynamic_cast<Studio400Processor*> (getAudioProcessor()))
        p->setEditorWidth (getWidth());
}
