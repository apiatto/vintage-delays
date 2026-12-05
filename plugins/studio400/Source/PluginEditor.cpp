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
    knob.onDragStart = [this] { if (onSelect) onSelect(); };
    knob.addMouseListener (this, false);   // right-click on the knob opens the automation menu
    knob.setPopupMenuEnabled (false);
    knob.setTooltip ("Right-click: control this parameter from Logic (Auto 1-8)");
    addAndMakeVisible (knob);
}

void ParamKnob::set (const juce::String& n, int value, bool sel, s400::ValueKind k, int maxValue, int slot)
{
    autoSlot = slot;
    name = n;
    selected = sel;
    kind = k;
    auto r = s400::rangeOf (k);
    if (k == s400::ValueKind::ms16 && maxValue > 0) r.hi = maxValue;
    if ((int) knob.getMinimum() != r.lo || (int) knob.getMaximum() != r.hi)
        knob.setRange (r.lo, r.hi, 1.0);
    knob.setValue (value, juce::dontSendNotification);
    repaint();
}

void ParamKnob::resized() { knob.setBounds (getLocalBounds().withHeight (50).withSizeKeepingCentre (50, 50).withY (0)); }

void ParamKnob::paint (juce::Graphics& g)
{
    if (selected)
    {
        g.setColour (amber);
        g.drawEllipse (knob.getBounds().toFloat().reduced (7.0f), 1.8f);
    }
    g.setColour (juce::Colour (0xffaaaaaa));
    g.setFont (juce::FontOptions (10.5f));
    g.drawFittedText (name, 0, 48, getWidth(), 14, juce::Justification::centred, 1);
    g.setColour (green);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain));
    g.drawText (juce::String (s400::formatValue (kind, (int) knob.getValue())), 0, 62, getWidth(), 14, juce::Justification::centred);
    if (autoSlot >= 0)
    {
        g.setColour (amber);
        g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
        g.drawText ("A" + juce::String (autoSlot + 1), getWidth() - 20, 0, 20, 10, juce::Justification::right);
    }
}

void ParamKnob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { if (onAssignMenu) onAssignMenu(); return; }
    if (e.eventComponent == this && onSelect) onSelect();
}

//==============================================================================
namespace
{
constexpr int faceH = 150, leftW = 250, statusH = 26;

juce::String twoHex (int v) { return juce::String::toHexString (v).paddedLeft ('0', 2).toUpperCase(); }
} // namespace

Studio400Editor::Studio400Editor (Studio400Processor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);

    for (auto* b : { &programKey, &fxEditKey, &prevKey, &nextKey, &storeKey, &utilityKey, &inLevelsKey, &bypassKey })
        addAndMakeVisible (b);
    programKey.setClickingTogglesState (false);
    programKey.setToggleState (true, juce::dontSendNotification);
    programKey.onClick = [this] { programNumber.grabKeyboardFocus(); };
    programKey.setTooltip ("Choose a program on the left, then LOAD");
    fxEditKey.onClick = [this] { if (! proc.getModules().empty()) selectModule ((selectedModule + 1) % (int) proc.getModules().size()); };
    prevKey.onClick = [this] { lcdPage = juce::jmax (1, lcdPage - 1); lcdSlot = 1; refreshValues(); };
    nextKey.onClick = [this] { lcdPage = juce::jmin (pagesOf (selectedModule), lcdPage + 1); lcdSlot = 1; refreshValues(); };
    storeKey.setEnabled (false);
    storeKey.setTooltip ("STORE from the editor comes after the first tests: for now store on the unit");
    utilityKey.setEnabled (false);
    inLevelsKey.onClick = [this] { proc.requestGet(); };
    inLevelsKey.setTooltip ("Reads the input levels again (shown in the status line)");
    bypassKey.onClick = [this] { proc.pressKey (s400::sysex::key::bypass); };
    bypassKey.setTooltip ("Presses BYPASS on the unit");
    for (int i = 0; i < 4; ++i)
    {
        slotKeys[(size_t) i].setButtonText (juce::String (i + 1));
        slotKeys[(size_t) i].onClick = [this, i] { lcdSlot = i + 1; refreshValues(); };
        addAndMakeVisible (slotKeys[(size_t) i]);
    }
    wheel.setComponentID ("wheel");
    wheel.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    wheel.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    wheel.setRange (-100000.0, 100000.0, 1.0);
    wheel.setValue (0.0, juce::dontSendNotification);
    wheel.setMouseDragSensitivity (600);
    wheel.onValueChange = [this]
    {
        const double v = wheel.getValue();
        const int steps = (int) std::floor (v - lastWheel);
        if (steps != 0) { lastWheel += steps; nudgeSelected (steps); }
    };
    wheel.setTooltip ("Changes the selected value (amber ring)");
    addAndMakeVisible (wheel);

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
    programNumber.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 70, 26);
    updateRange();
    programNumber.setValue (juce::jmax (1, proc.getProgramNumber() + 1), juce::dontSendNotification);
    addAndMakeVisible (programNumber);
    loadButton.onClick = [this] { proc.selectProgram (factoryBank.getToggleState() ? 1 : 0, (int) programNumber.getValue() - 1); };
    loadButton.setTooltip ("Selects the program on the unit and reads it");
    addAndMakeVisible (loadButton);

    getButton.onClick = [this] { proc.requestGet(); };
    getButton.setTooltip ("Reads the unit's current program: modules and every value");
    undoButton.onClick = [this] { proc.requestUndo(); };
    undoButton.setTooltip ("The unit reloads the stored program: edits not stored are lost");
    compareButton.onClick = [this] { proc.pressKey (s400::sysex::key::compare); };
    compareButton.setTooltip ("Presses PROGRAM on the unit (compare with the stored program)");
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
        const auto name = proc.getProgramName().isNotEmpty() ? proc.getProgramName() : juce::String ("Program");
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
                              });
    };
    saveButton.setTooltip ("Saves the current program (effects and values) as a file in Documents/Studio 400 Editor/Programs");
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
    sendButton.onClick = [this] { proc.sendAllValues(); };
    sendButton.setTooltip ("Sends every value shown here to the unit's current program (not stored on the unit)");
    for (auto* b : { &getButton, &undoButton, &compareButton, &backupButton, &logButton, &saveButton, &openButton, &sendButton })
        addAndMakeVisible (b);
    getButton.setToggleState (true, juce::dontSendNotification);
    getButton.setClickingTogglesState (false);

    statusLabel.setFont (juce::FontOptions (11.5f));
    statusLabel.setColour (juce::Label::textColourId, juce::Colour (0xff999999));
    addAndMakeVisible (statusLabel);

    // module header and pages
    int index = 1;
    for (int i = 0; i < s400::numFxTypes; ++i)
        fxType.addItem (juce::String (s400::fxTypes[i].name) + "  (" + twoHex (s400::fxTypes[i].id) + "h)", index++);
    // The module's effect comes from 26h. Parameter 1 (FX Type) holds the variation shown next to the effect
    // name on the unit (22h = BrightHall on Dual Reverb), not the effect ID, so the list is read-only for now.
    fxType.setEnabled (false);
    fxType.setTooltip ("Effect of the module, as reported by the unit");
    addAndMakeVisible (fxType);
    viewport.setViewedComponent (&pageArea, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    setSize (designWidth, designHeight);
    refreshPorts();
    rebuild();
    proc.addChangeListener (this);
    startTimerHz (10);
}

Studio400Editor::~Studio400Editor()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

//==============================================================================
std::vector<Studio400Editor::Param> Studio400Editor::paramsOf (int module) const
{
    std::vector<Param> out;
    const auto& mods = proc.getModules();
    if (module < 0 || module >= (int) mods.size())
        return out;
    const auto& m = mods[(size_t) module];
    int known = 0;
    if (const auto* f = m.fx())
    {
        for (int i = 0; i < f->numParams; ++i)
            out.push_back ({ f->params[i].number, f->params[i].page, f->params[i].name });
        known = f->numParams;
    }
    // Parameters the table does not name (Modifiers, In/Out modes, or more values than documented),
    // addressed by their byte position in the block.
    const int used = m.fx() != nullptr ? s400::bytesUsed (m.fx(), m.values.size()) : 0;
    for (int i = used; i < (int) m.values.size(); ++i)
    {
        const int lastPage = known > 0 ? out[(size_t) known - 1].page : 0;
        const juce::String named (m.classId == 0x01 && m.values.size() == 64 ? juce::String (s400::modifierParamName (i))
                                                                              : juce::String (s400::ioParamName (m.classId, i)));
        out.push_back ({ i, lastPage + (i - used) / 4 + 1, named.isNotEmpty() ? named : "P" + twoHex (i) });
    }
    if (known == 0)
        for (auto& p : out)
            p.page = p.number / 4 + 1;
    return out;
}

juce::String Studio400Editor::paramName (int module, int number) const
{
    for (const auto& p : paramsOf (module))
        if (p.number == number) return p.name;
    return "P" + juce::String (number);
}

int Studio400Editor::pagesOf (int module) const
{
    int pages = 1;
    for (const auto& p : paramsOf (module))
        pages = juce::jmax (pages, p.page);
    return pages;
}

void Studio400Editor::selectModule (int m)
{
    selectedModule = m;
    lcdPage = 1;
    lcdSlot = 1;
    lastLayoutSignature = -1;
    rebuild();
}

void Studio400Editor::nudgeSelected (int delta)
{
    const auto params = paramsOf (selectedModule);
    std::vector<Param> page;
    for (const auto& p : params)
        if (p.page == lcdPage) page.push_back (p);
    if (lcdSlot < 1 || lcdSlot > (int) page.size())
        return;
    const int n = page[(size_t) lcdSlot - 1].number;
    proc.setValue (selectedModule, n, proc.getValue (selectedModule, n) + delta);
    refreshValues();
}

void Studio400Editor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    rebuild();
    const auto s = proc.takeStatus();
    if (s.isNotEmpty())
        statusLabel.setText (s, juce::dontSendNotification);
}

void Studio400Editor::timerCallback()
{
    if (proc.midiInActivity.exchange (false) || proc.midiOutActivity.exchange (false))
        repaint (0, getHeight() - statusH, 20, statusH);
    static int tick = 0;
    if (++tick % 30 == 0)
        refreshPorts();
}

void Studio400Editor::refreshPorts()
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

void Studio400Editor::rebuild()
{
    const auto& mods = proc.getModules();
    if (selectedModule >= (int) mods.size())
        selectedModule = 0;

    // Tabs follow the module list.
    int signature = (int) mods.size() * 1000 + selectedModule;
    for (const auto& m : mods) signature = signature * 31 + m.classId * 256 + m.effectId + (int) m.values.size();
    if (signature != lastLayoutSignature)
    {
        lastLayoutSignature = signature;
        moduleTabs.clear();
        int fxIndex = 0;
        for (int i = 0; i < (int) mods.size(); ++i)
        {
            const auto& m = mods[(size_t) i];
            juce::String label = m.isEffect() ? juce::String (++fxIndex) + " " + m.title() : m.title();
            auto* b = moduleTabs.add (new juce::TextButton (label));
            b->setToggleState (i == selectedModule, juce::dontSendNotification);
            b->setTooltip (juce::String ("Module ") + juce::String (i) + ": class " + s400::sysex::className (m.classId)
                           + ", ID " + twoHex (m.effectId) + "h");
            b->onClick = [this, i] { selectModule (i); };
            addAndMakeVisible (b);
        }
        layoutModuleTabs();

        // Pages of the selected module.
        knobs.clear();
        shownParams.clear();
        const auto params = paramsOf (selectedModule);
        for (const auto& p : params)
        {
            shownParams.push_back (p);
            auto* k = knobs.add (new ParamKnob());
            const int number = p.number;
            const int page = p.page;
            k->onChange = [this, number] (int v) { proc.setValue (selectedModule, number, v); repaint(); };
            k->onAssignMenu = [this, number]
            {
                juce::PopupMenu menu;
                const int current = proc.autoSlotOf (selectedModule, number);
                for (int i = 0; i < Studio400Processor::numAutoSlots; ++i)
                {
                    const auto a = proc.getAutoSlot (i);
                    juce::String label = "Auto " + juce::String (i + 1);
                    if (a.module >= 0 && i != current)
                        label << "  (now M" << (a.module + 1) << " " << paramName (a.module, a.parameter) << ")";
                    menu.addItem (i + 1, label, true, i == current);
                }
                menu.addSeparator();
                menu.addItem (100, "No automation", current >= 0);
                const int module = selectedModule;
                menu.showMenuAsync (juce::PopupMenu::Options(), [this, module, number, current] (int r)
                {
                    if (r >= 1 && r <= Studio400Processor::numAutoSlots)
                        proc.assignAuto (r - 1, module, number);
                    else if (r == 100 && current >= 0)
                        proc.assignAuto (current, -1, -1);
                    refreshValues();
                });
            };
            k->onSelect = [this, number, page]
            {
                lcdPage = page;
                int slot = 0;
                for (const auto& q : paramsOf (selectedModule))
                    if (q.page == page) { ++slot; if (q.number == number) break; }
                lcdSlot = slot;
                refreshValues();
            };
            pageArea.addAndMakeVisible (k);
        }
        fxType.setVisible (! mods.empty() && mods[(size_t) selectedModule].isEffect());
        resized();
    }
    refreshValues();
}

void Studio400Editor::refreshValues()
{
    const auto& mods = proc.getModules();
    if (! mods.empty() && selectedModule < (int) mods.size())
    {
        const auto& m = mods[(size_t) selectedModule];
        std::vector<Param> page;
        for (const auto& p : paramsOf (selectedModule))
            if (p.page == lcdPage) page.push_back (p);
        const int selectedNumber = lcdSlot >= 1 && lcdSlot <= (int) page.size() ? page[(size_t) lcdSlot - 1].number : -1;
        for (size_t i = 0; i < shownParams.size() && i < (size_t) knobs.size(); ++i)
        {
            const int n = shownParams[i].number;
            knobs[(int) i]->set (shownParams[i].name, proc.getValue (selectedModule, n), n == selectedNumber,
                                 proc.getKind (selectedModule, n), s400::maxDelayMs (m.fx()),
                                 proc.autoSlotOf (selectedModule, n));
        }
        if (m.isEffect())
            for (int i = 0; i < s400::numFxTypes; ++i)
                if (s400::fxTypes[i].id == m.effectId)
                    fxType.setSelectedItemIndex (i, juce::dontSendNotification);
    }
    for (int i = 0; i < 4; ++i)
        slotKeys[(size_t) i].setToggleState (lcdSlot == i + 1, juce::dontSendNotification);
    repaint();
}

//==============================================================================
void Studio400Editor::layoutModuleTabs()
{
    if (moduleTabs.isEmpty())
        return;
    auto area = juce::Rectangle<int> (leftW + 12, faceH + 12, getWidth() - leftW - 24, 40);
    const int w = juce::jmin (150, (area.getWidth() - (moduleTabs.size() - 1) * 5) / moduleTabs.size());
    for (auto* b : moduleTabs)
    {
        b->setBounds (area.removeFromLeft (w));
        area.removeFromLeft (5);
    }
}

void Studio400Editor::resized()
{
    // faceplate
    programKey.setBounds (600, 38, 72, 26);
    fxEditKey.setBounds (600, 84, 72, 26);
    for (int i = 0; i < 4; ++i)
        slotKeys[(size_t) i].setBounds (686 + i * 42, 38, 34, 72);
    prevKey.setBounds (860, 38, 70, 26);
    nextKey.setBounds (934, 38, 70, 26);
    inLevelsKey.setBounds (1008, 38, 70, 26);
    storeKey.setBounds (860, 84, 70, 26);
    utilityKey.setBounds (934, 84, 70, 26);
    bypassKey.setBounds (1008, 84, 70, 26);
    wheel.setBounds (1090, 36, 72, 72);

    // left column
    auto left = juce::Rectangle<int> (10, faceH + 12, leftW - 20, getHeight() - faceH - statusH - 20);
    outPort.setBounds (left.removeFromTop (26)); left.removeFromTop (6);
    inPort.setBounds (left.removeFromTop (26)); left.removeFromTop (6);
    sysexCh.setBounds (left.removeFromTop (26)); left.removeFromTop (22);
    auto banks = left.removeFromTop (28);
    userBank.setBounds (banks.removeFromLeft (banks.getWidth() / 2 - 3));
    factoryBank.setBounds (banks.removeFromRight (banks.getWidth() - 6));
    left.removeFromTop (8);
    auto row = left.removeFromTop (28);
    loadButton.setBounds (row.removeFromRight (70));
    programNumber.setBounds (row.withTrimmedRight (8));
    left.removeFromTop (22);
    auto grid = left.removeFromTop (4 * 30 + 3 * 8);
    auto cell = [&grid] (int i) { const int w = (grid.getWidth() - 8) / 2; return juce::Rectangle<int> (grid.getX() + (i % 2) * (w + 8), grid.getY() + (i / 2) * 38, w, 30); };
    getButton.setBounds (cell (0));
    sendButton.setBounds (cell (1));
    saveButton.setBounds (cell (2));
    openButton.setBounds (cell (3));
    undoButton.setBounds (cell (4));
    compareButton.setBounds (cell (5));
    backupButton.setBounds (cell (6));
    logButton.setBounds (cell (7));
    statusLabel.setBounds (22, getHeight() - statusH, getWidth() - 30, statusH);

    // modules
    layoutModuleTabs();
    fxType.setBounds (leftW + 120, faceH + 62, 260, 28);
    viewport.setBounds (leftW + 12, faceH + 100, getWidth() - leftW - 24, getHeight() - faceH - statusH - 108);

    // page cards: 4 per row, 4 knobs per card row
    const int cols = 4, gap = 10;
    const int cardW = (viewport.getWidth() - 14 - (cols - 1) * gap) / cols;
    std::vector<std::vector<int>> pages;   // knob indices per page
    std::vector<int> pageNumbers;
    for (size_t i = 0; i < shownParams.size(); ++i)
    {
        const int pg = shownParams[i].page;
        auto it = std::find (pageNumbers.begin(), pageNumbers.end(), pg);
        if (it == pageNumbers.end()) { pageNumbers.push_back (pg); pages.emplace_back(); it = pageNumbers.end() - 1; }
        pages[(size_t) (it - pageNumbers.begin())].push_back ((int) i);
    }
    int y = 0, rowH = 0;
    for (size_t pi = 0; pi < pages.size(); ++pi)
    {
        const int col = (int) pi % cols;
        if (col == 0 && pi > 0) { y += rowH + gap; rowH = 0; }
        const int rows = ((int) pages[pi].size() + 3) / 4;
        const int h = 26 + rows * 84;
        rowH = juce::jmax (rowH, h);
        const int x = col * (cardW + gap);
        for (size_t k = 0; k < pages[pi].size(); ++k)
        {
            const int kx = x + 6 + (int) (k % 4) * ((cardW - 12) / 4);
            const int ky = y + 22 + (int) (k / 4) * 84;
            knobs[pages[pi][k]]->setBounds (kx, ky, (cardW - 12) / 4, 80);
        }
    }
    pageArea.setSize (viewport.getWidth() - 14, juce::jmax (y + rowH + 4, 10));
    pageArea.getProperties().set ("cardW", cardW);
    repaint();
}

//==============================================================================
void Studio400Editor::paint (juce::Graphics& g)
{
    g.fillAll (panel);

    // faceplate
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff232326), 0, 0, juce::Colour (0xff121214), 0, (float) faceH, false));
    g.fillRect (0, 0, getWidth(), faceH);
    g.setColour (juce::Colour (0xff0c0c0d));
    g.fillRect (0, 0, 12, faceH);
    g.fillRect (getWidth() - 12, 0, 12, faceH);
    g.setColour (juce::Colours::black);
    g.fillRect (0, faceH - 2, getWidth(), 2);
    g.setColour (juce::Colour (0xffe8e8e8));
    g.setFont (juce::FontOptions (juce::Font::getDefaultSerifFontName(), 26.0f, juce::Font::italic));
    g.drawText ("Quad 400", 26, 46, 130, 32, juce::Justification::left);
    g.setColour (juce::Colour (0xff888888));
    g.setFont (juce::FontOptions (8.5f));
    g.drawText ("4 IN  4 OUT  EDITOR", 28, 80, 130, 12, juce::Justification::left);
    g.setFont (juce::FontOptions (8.0f));
    g.drawText ("COMPARE", 600, 24, 70, 12, juce::Justification::centred);
    g.drawText ("AUTO LEVELS", 1008, 24, 70, 12, juce::Justification::centred);
    for (int i = 0; i < 4; ++i)
        g.drawText (juce::String (i + 5), 686 + i * 42, 112, 34, 12, juce::Justification::centred);

    paintLcd (g, { 160.0f, 18.0f, 440.0f, 114.0f });

    // left column captions
    g.setColour (green);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText ("PROGRAM", 10, faceH + 12 + 3 * 32 + 4, 200, 14, juce::Justification::left);
    g.setColour (juce::Colours::black);
    g.fillRect (leftW - 1, faceH, 1, getHeight() - faceH - statusH);

    // module header
    const auto& mods = proc.getModules();
    g.setColour (text);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    if (mods.empty())
    {
        g.setColour (dim);
        g.setFont (juce::FontOptions (13.0f));
        g.drawFittedText ("Press GET to read the program on the unit, or LOAD to select one.\n"
                          "Values are raw numbers (0-255) until their coding is confirmed on the unit.",
                          leftW + 20, faceH + 60, getWidth() - leftW - 40, 60, juce::Justification::topLeft, 3);
    }
    else
    {
        const auto& m = mods[(size_t) juce::jlimit (0, (int) mods.size() - 1, selectedModule)];
        g.drawText ("Module " + juce::String (selectedModule + 1), leftW + 14, faceH + 62, 100, 28, juce::Justification::left);
        g.setColour (dim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (juce::String (s400::sysex::className (m.classId)) + " - " + juce::String ((int) m.values.size()) + " values - "
                        + juce::String (pagesOf (selectedModule)) + " pages" + (proc.isLayoutConfirmed() ? "" : "  (layout not confirmed)"),
                    leftW + 400, faceH + 62, getWidth() - leftW - 420, 28, juce::Justification::right);
    }

    // page cards (drawn behind the knobs, in the viewport's coordinates)
    if (! shownParams.empty())
    {
        const auto vp = viewport.getBounds();
        g.saveState();
        g.reduceClipRegion (vp);
        const int cols = 4, gap = 10;
        const int cardW = (int) pageArea.getProperties()["cardW"];
        const auto origin = vp.getPosition() - viewport.getViewPosition();
        std::vector<int> pageNumbers;
        for (const auto& p : shownParams)
            if (std::find (pageNumbers.begin(), pageNumbers.end(), p.page) == pageNumbers.end())
                pageNumbers.push_back (p.page);
        for (size_t pi = 0; pi < pageNumbers.size(); ++pi)
        {
            juce::Rectangle<int> bounds;
            for (size_t i = 0; i < shownParams.size(); ++i)
                if (shownParams[i].page == pageNumbers[pi])
                    bounds = bounds.isEmpty() ? knobs[(int) i]->getBounds() : bounds.getUnion (knobs[(int) i]->getBounds());
            const int col = (int) pi % cols;
            auto card = juce::Rectangle<int> (col * (cardW + gap), bounds.getY() - 22, cardW, bounds.getHeight() + 26) + origin;
            g.setColour (s400ui::card);
            g.fillRoundedRectangle (card.toFloat(), 3.0f);
            g.setColour (juce::Colours::black);
            g.drawRoundedRectangle (card.toFloat(), 3.0f, 1.0f);
            g.setColour (pageNumbers[pi] == lcdPage ? green : juce::Colour (0xff666666));
            g.setFont (juce::FontOptions (9.5f));
            g.drawText ("PAGE " + juce::String (pageNumbers[pi]), card.getX() + 8, card.getY() + 4, 100, 12, juce::Justification::left);
        }
        g.restoreState();
    }

    // status line
    g.setColour (juce::Colour (0xff0f0f11));
    g.fillRect (0, getHeight() - statusH, getWidth(), statusH);
    g.setColour (proc.isInputOpen() && proc.isOutputOpen() ? green : amber);
    g.fillEllipse (8.0f, (float) getHeight() - statusH / 2.0f - 4.0f, 8.0f, 8.0f);
}

void Studio400Editor::paintLcd (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (juce::Colour (0xff050505));
    g.fillRoundedRectangle (r.expanded (3.0f), 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff9fd6a8), r.getX(), r.getY(), lcd.darker (0.08f), r.getX(), r.getBottom(), false));
    g.fillRect (r);
    g.setColour (lcdInk);
    const auto mono = juce::Font::getDefaultMonospacedFontName();

    const auto& mods = proc.getModules();
    const int bank = proc.getProgramBank(), number = proc.getProgramNumber();
    g.setFont (juce::FontOptions (mono, 38.0f, juce::Font::bold));
    g.drawText (number >= 0 ? juce::String (number + 1) : juce::String ("---"), (int) r.getX() + 8, (int) r.getY() + 4, 80, 44, juce::Justification::left);
    g.setFont (juce::FontOptions (mono, 8.0f, juce::Font::plain));
    g.drawText (bank == 1 ? "FACTORY PRG" : bank == 0 ? "USER PRG" : "", (int) r.getX() + 10, (int) r.getY() + 50, 80, 10, juce::Justification::left);

    juce::String info = proc.getProgramName();
    std::vector<Param> page;
    if (! mods.empty())
    {
        for (const auto& p : paramsOf (selectedModule))
            if (p.page == lcdPage) page.push_back (p);
        // Top line: the module, as the unit shows "Fx:DualReverb"; the names go above each value.
        info = "M" + juce::String (selectedModule + 1) + ":" + mods[(size_t) selectedModule].title();
    }
    g.setFont (juce::FontOptions (mono, 15.0f, juce::Font::bold));
    g.drawText (info.isEmpty() ? juce::String ("Studio 400 editor") : info.substring (0, 24), (int) r.getX() + 92, (int) r.getY() + 6, 340, 20, juce::Justification::left);

    for (int i = 0; i < 4; ++i)
    {
        const int x = (int) r.getX() + 92 + i * 84;
        g.setFont (juce::FontOptions (mono, 9.0f, juce::Font::plain));
        g.drawText (juce::String (i + 1), x, (int) r.getY() + 30, 20, 10, juce::Justification::left);
        if (i < (int) page.size())
            g.drawFittedText (page[(size_t) i].name, x + 10, (int) r.getY() + 28, 72, 12, juce::Justification::left, 1, 0.7f);
        if (i < (int) page.size())
        {
            const int n = page[(size_t) i].number;
            const auto& mm = mods[(size_t) selectedModule];
            g.setFont (juce::FontOptions (mono, 19.0f, juce::Font::bold));
            const auto t = mm.values.empty() ? juce::String ("--")
                         : juce::String (s400::formatValue (proc.getKind (selectedModule, n), proc.getValue (selectedModule, n)));
            g.drawText (t, x, (int) r.getY() + 42, 80, 24, juce::Justification::left);
            if (lcdSlot == i + 1)
                g.fillRect (x, (int) r.getY() + 66, 60, 2);
        }
    }

    // page dots and routing matrix
    g.setFont (juce::FontOptions (mono, 8.0f, juce::Font::plain));
    g.drawText ("PAGE", (int) r.getX() + 10, (int) r.getBottom() - 16, 30, 10, juce::Justification::left);
    const int pages = mods.empty() ? 0 : juce::jmin (10, pagesOf (selectedModule));
    for (int i = 0; i < pages; ++i)
    {
        const auto box = juce::Rectangle<float> (r.getX() + 38 + i * 11.0f, r.getBottom() - 17, i == 9 ? 14.0f : 10.0f, 11);
        if (i + 1 == lcdPage) { g.fillRect (box); g.setColour (lcd); }
        g.drawText (juce::String (i + 1), box.toNearestInt(), juce::Justification::centred);
        g.setColour (lcdInk);
    }
    int x = (int) r.getRight() - 12;
    for (int i = (int) mods.size() - 1; i >= 0; --i)
    {
        const auto& m = mods[(size_t) i];
        if (! m.isEffect()) continue;
        const juce::String s = m.classId == 0x0d ? "F" : m.classId == 0x0c ? "H" : "4";
        x -= 14;
        auto box = juce::Rectangle<float> ((float) x, r.getBottom() - 18, 12, 12);
        if (i == selectedModule) { g.fillRect (box); g.setColour (lcd); }
        else g.drawRect (box, 1.2f);
        g.drawText (s, box.toNearestInt(), juce::Justification::centred);
        g.setColour (lcdInk);
    }
    g.drawText ("OUT", (int) r.getRight() - 30 + 4, (int) r.getBottom() - 30, 30, 10, juce::Justification::left);
    g.drawText ("IN", x - 16, (int) r.getBottom() - 17, 14, 10, juce::Justification::left);

    // input levels
    const auto levels = proc.getInputLevels();
    for (int i = 0; i < 4; ++i)
    {
        const auto bar = juce::Rectangle<float> (r.getX() + 160 + i * 40.0f, r.getBottom() - 14, 34, 5);
        g.drawRect (bar, 1.0f);
        g.fillRect (bar.withWidth (34.0f * juce::jlimit (0, 100, levels[(size_t) i]) / 100.0f));
    }
}
