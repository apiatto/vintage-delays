#include "PluginEditor.h"

using namespace stepwork;
using namespace stepwork::ui::colours;

namespace
{
constexpr int editorW = 1280, editorH = 720;
constexpr int topH = 84;
constexpr int sideX = 1000;

juce::Font uiFont (float size, bool bold = false, bool italic = false, float kerning = 0.0f)
{
    int style = juce::Font::plain;
    if (bold) style |= juce::Font::bold;
    if (italic) style |= juce::Font::italic;
    return juce::Font (juce::FontOptions (size, style)).withExtraKerningFactor (kerning);
}

const char* levelNames[] = { "Piano", "Medio", "Forte" };

juce::String noteName (int n)
{
    return n < 0 ? juce::String ("--") : juce::MidiMessage::getMidiNoteName (n, true, true, 3);
}

const KitDef& kitOf (const StepworkProcessor& p) { return *kits[(size_t) p.currentSettings().kit]; }
} // namespace

//==============================================================================
namespace stepwork::ui
{
juce::Colour groupColour (int step)
{
    switch (step / 4)
    {
        case 0:  return red;
        case 1:  return orange;
        case 2:  return yellow;
        default: return warm;
    }
}

FlatLookAndFeel::FlatLookAndFeel()
{
    setColour (juce::ComboBox::textColourId, ink);
    setColour (juce::ComboBox::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::arrowColourId, red);
    setColour (juce::PopupMenu::backgroundColourId, bg);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::headerTextColourId, dim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, ink);
    setColour (juce::PopupMenu::highlightedTextColourId, bg);
    setColour (juce::ToggleButton::textColourId, ink);
    setColour (juce::ToggleButton::tickColourId, red);
    setColour (juce::ToggleButton::tickDisabledColourId, dim);
    setColour (juce::Slider::textBoxTextColourId, dim);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TooltipWindow::backgroundColourId, ink);
    setColour (juce::TooltipWindow::textColourId, bg);
}

void FlatLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&)
{
    const float r = juce::jmin (w, h) * 0.5f - 2.0f;
    const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre();
    g.setColour (juce::Colour (0xfffaf8f3));
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour (ink);
    g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 1.5f);
    const float a = a0 + pos * (a1 - a0);
    g.drawLine ({ c.getPointOnCircumference (r * 0.25f, a), c.getPointOnCircumference (r - 3.0f, a) }, 2.0f);
}

void FlatLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    g.setColour (ink);
    g.fillRect (0.0f, (float) h - 1.5f, (float) w, 1.5f);
    juce::Path arrow;
    const float ax = (float) w - 10.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (red);
    g.fillPath (arrow);
}

void FlatLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (0, 0, box.getWidth() - 18, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

juce::Font FlatLookAndFeel::getComboBoxFont (juce::ComboBox&) { return uiFont (14.0f, true); }
juce::Font FlatLookAndFeel::getPopupMenuFont() { return uiFont (13.0f); }

void FlatLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.75f);
    const bool redStyle = b.getProperties()["red"];
    const bool quiet = b.getProperties()["quiet"];
    if (b.getToggleState() || down)
    {
        g.setColour (redStyle ? red : ink);
        g.fillRoundedRectangle (r, 3.0f);
        return;
    }
    g.setColour (quiet ? line : ink);
    g.drawRoundedRectangle (r, 3.0f, 1.5f);
    if (over)
    {
        g.setColour (ink.withAlpha (0.06f));
        g.fillRoundedRectangle (r, 3.0f);
    }
}

void FlatLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    const bool quiet = b.getProperties()["quiet"];
    g.setColour (b.getToggleState() || down ? juce::Colours::white : (quiet ? faint : ink));
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

juce::Font FlatLookAndFeel::getTextButtonFont (juce::TextButton&, int h) { return uiFont (juce::jmin (12.0f, h * 0.45f), true, false, 0.08f); }
} // namespace stepwork::ui

//==============================================================================
StepGrid::StepGrid (StepworkProcessor& p) : proc (p) {}

int StepGrid::numRows() const { return kitOf (proc).numRows; }

float StepGrid::rowHeight() const { return juce::jmin (34.0f, (getHeight() - 34.0f) / (float) juce::jmax (1, numRows())); }

juce::Rectangle<float> StepGrid::cellBounds (int row, int step) const
{
    constexpr float gap = 6.0f, groupGap = 10.0f;
    const float avail = (float) getWidth() - labelWidth;
    const float w = (avail - 15 * gap - 3 * groupGap) / 16.0f;
    const float x = labelWidth + step * (w + gap) + (step / 4) * groupGap;
    const float rh = rowHeight();
    return { x, row * rh + 3.0f, w, rh - 6.0f };
}

int StepGrid::rowAt (float y) const
{
    const int r = (int) std::floor (y / rowHeight());
    return r >= 0 && r < numRows() ? r : -1;
}

int StepGrid::stepAt (float x) const
{
    for (int s = 0; s < numSteps; ++s)
    {
        auto b = cellBounds (0, s);
        if (x >= b.getX() - 3.0f && x < b.getRight() + 3.0f)
            return s;
    }
    return -1;
}

juce::String StepGrid::notesText (int row) const
{
    const auto st = proc.currentSettings();
    const int n1 = noteFor (proc.store, st, row, 1), n2 = noteFor (proc.store, st, row, 2), n3 = noteFor (proc.store, st, row, 3);
    if (n1 == n2 && n2 == n3)
        return noteName (n3);
    return noteName (n1) + " " + noteName (n2) + " " + noteName (n3);
}

void StepGrid::paint (juce::Graphics& g)
{
    const auto st = proc.currentSettings();
    const auto& kit = *kits[(size_t) st.kit];
    const int slot = proc.currentSlot.load(), var = proc.editVariation.load();
    const bool running = proc.hostPlaying.load() || proc.internalRunning.load();
    const int playStep = running ? proc.playStep.load() : -1;
    const bool playHeadHere = running && proc.playVariation.load() == var;
    const float rh = rowHeight();

    for (int r = 0; r < kit.numRows; ++r)
    {
        const float cy = r * rh + rh * 0.5f;
        const bool muted = proc.store.isMuted (r);
        auto dot = juce::Rectangle<float> (4.0f, cy - 4.0f, 8.0f, 8.0f);
        if (muted)
        {
            g.setColour (red);
            g.fillEllipse (dot);
        }
        else
        {
            g.setColour (juce::Colour (0xffb9b3a6));
            g.drawEllipse (dot, 1.5f);
        }

        g.setColour (muted ? faint : ink);
        g.setFont (uiFont (11.5f, true, false, 0.12f));
        g.drawText (juce::String::fromUTF8 (kit.rows[(size_t) r].name), 20, (int) (cy - 8), 108, 16, juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (uiFont (10.0f));
        g.drawText (notesText (r), 112, (int) (cy - 8), labelWidth - 116, 16, juce::Justification::centredLeft);

        for (int s = 0; s < numSteps; ++s)
        {
            auto b = cellBounds (r, s);
            const auto cell = proc.store.getCell (slot, var, r, s);
            const int level = cell & levelMask;
            const float active = s < st.steps ? 1.0f : 0.35f;
            const auto col = ui::groupColour (s);

            if (level == 0)
            {
                g.setColour (cellOff.withMultipliedAlpha (active));
                g.fillRoundedRectangle (b, 3.0f);
                g.setColour (col.withMultipliedAlpha (active));
                g.fillRect (b.getX(), b.getBottom() - 3.0f, b.getWidth(), 3.0f);
            }
            else
            {
                static constexpr float alphas[] = { 0.0f, 0.45f, 0.72f, 1.0f };
                g.setColour (col.withAlpha (alphas[level] * active));
                g.fillRoundedRectangle (b, 3.0f);
                g.setColour (juce::Colours::white.withAlpha (muted ? 0.5f : 1.0f));
                g.fillEllipse (b.getCentreX() - 3.0f, b.getCentreY() - 3.0f, 6.0f, 6.0f);
                if ((cell & flamBit) != 0)
                {
                    g.setColour (ink);
                    g.setFont (uiFont (9.0f, true));
                    g.drawText ("F", b.reduced (3.0f, 1.0f), juce::Justification::bottomRight);
                }
            }

            if (playHeadHere && s == playStep)
            {
                g.setColour (ink.withAlpha (0.55f));
                g.drawRoundedRectangle (b.expanded (2.0f), 4.0f, 1.5f);
            }
        }
    }

    // Step numbers and play head line.
    const float ny = kit.numRows * rh + 6.0f;
    for (int s = 0; s < numSteps; ++s)
    {
        auto b = cellBounds (0, s);
        g.setColour (s % 4 == 0 ? ink : dim);
        g.setFont (uiFont (10.5f, s % 4 == 0));
        g.drawText (juce::String (s + 1), (int) b.getX(), (int) ny, (int) b.getWidth(), 14, juce::Justification::centred);
        const bool here = playHeadHere && s == playStep;
        g.setColour (here ? red : line);
        g.fillRect (b.getX(), ny + 18.0f, b.getWidth(), here ? 3.0f : 2.0f);
    }
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    dragRow = -1;
    const int r = rowAt ((float) e.y);
    if (r < 0)
        return;

    const int slot = proc.currentSlot.load(), var = proc.editVariation.load();

    if (e.x < labelWidth)
    {
        if (e.mods.isPopupMenu())
            showRowMenu (r);
        else
            proc.store.setMuted (r, ! proc.store.isMuted (r));
        repaint();
        return;
    }

    const int s = stepAt ((float) e.x);
    if (s < 0)
        return;

    const auto cell = proc.store.getCell (slot, var, r, s);
    const int level = cell & levelMask;
    uint8_t v;
    if (e.mods.isPopupMenu())
        v = 0;
    else if (e.mods.isAltDown())
        v = level == 0 ? (uint8_t) (3 | flamBit) : (uint8_t) (cell ^ flamBit);
    else if (e.mods.isShiftDown())
        v = (uint8_t) (3 | (cell & flamBit));
    else
        v = level == 3 ? 0 : (uint8_t) ((level + 1) | (cell & flamBit));

    proc.store.setCell (slot, var, r, s, v);
    paintValue = v;
    dragRow = r;
    lastStep = s;
    repaint();
}

void StepGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (dragRow < 0)
        return;
    const int s = stepAt ((float) e.x);
    if (s < 0 || s == lastStep)
        return;
    proc.store.setCell (proc.currentSlot.load(), proc.editVariation.load(), dragRow, s, paintValue);
    lastStep = s;
    repaint();
}

void StepGrid::mouseUp (const juce::MouseEvent&) { dragRow = -1; }

void StepGrid::showRowMenu (int row)
{
    const auto st = proc.currentSettings();
    const auto& kit = *kits[(size_t) st.kit];
    juce::PopupMenu menu;
    menu.addSectionHeader (juce::String::fromUTF8 (kit.rows[(size_t) row].name));

    auto noteMenu = [&] (int base, int current)
    {
        juce::PopupMenu m;
        m.addItem (base + 1, "Nessuna", true, current < 0);
        for (int octaveStart = 24; octaveStart < 96; octaveStart += 12)
        {
            juce::PopupMenu oct;
            for (int n = octaveStart; n < octaveStart + 12; ++n)
                oct.addItem (base + 2 + n, noteName (n) + "  (" + juce::String (n) + ")", true, n == current);
            m.addSubMenu (noteName (octaveStart) + " - " + noteName (octaveStart + 11), oct, true, nullptr, current >= octaveStart && current < octaveStart + 12);
        }
        return m;
    };

    if (kit.usesVelocity)
    {
        menu.addSubMenu ("Nota: " + noteName (proc.store.getNote (st.kit, row, 3)), noteMenu (1000, proc.store.getNote (st.kit, row, 3)));
    }
    else
    {
        // Levels as the user sees them; the stored level depends on "variant 1 = loud".
        for (int l = 3; l >= 1; --l)
        {
            const int n = noteFor (proc.store, st, row, l);
            menu.addSubMenu (juce::String (levelNames[l - 1]) + ": " + noteName (n), noteMenu (1000 * (l + 1), n));
        }
    }
    menu.addSeparator();
    menu.addItem (1, "Ripristina le note del kit");

    juce::Component::SafePointer<StepGrid> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
        [safe, row, st, kitIndex = st.kit, usesVel = kit.usesVelocity] (int result)
        {
            if (safe == nullptr || result <= 0)
                return;
            auto& store = safe->proc.store;
            if (result == 1)
            {
                store.resetNotes (kitIndex);
            }
            else
            {
                const int group = result / 1000;           // 1 = all levels, 2..4 = level 1..3
                const int idx = result % 1000;
                const int note = idx == 1 ? -1 : idx - 2;
                if (usesVel || group == 1)
                {
                    for (int l = 1; l <= numLevels; ++l)
                        store.setNote (kitIndex, row, l, note);
                }
                else
                {
                    int l = group - 1;
                    if (! st.loudIsOne)
                        l = numLevels + 1 - l;
                    store.setNote (kitIndex, row, l, note);
                }
            }
            safe->repaint();
        });
}

//==============================================================================
DragTile::DragTile (StepworkProcessor& p) : proc (p)
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTooltip ("Trascina su una traccia di Logic. Un clic salva il file .mid.");
}

void DragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    juce::Path border;
    border.addRoundedRectangle (r, 5.0f);
    juce::Path dashed;
    const float dashes[] = { 5.0f, 4.0f };
    juce::PathStrokeType (1.5f).createDashedStroke (dashed, border, dashes, 2);
    g.setColour (ink);
    g.fillPath (dashed);

    auto icon = juce::Rectangle<float> (16.0f, r.getCentreY() - 22.0f, 36.0f, 44.0f);
    g.drawRoundedRectangle (icon, 3.0f, 1.5f);
    const float sw = (icon.getWidth() - 10.0f) / 4.0f;
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (ui::groupColour (i * 4));
        g.fillRect (icon.getX() + 5.0f + i * sw, icon.getY() + 7.0f, sw, 5.0f);
    }
    g.setColour (ink);
    g.setFont (uiFont (9.0f, true));
    g.drawText (".mid", icon.withTrimmedTop (24.0f), juce::Justification::centred);

    g.setFont (uiFont (13.0f, true));
    g.drawText ("Trascina in Logic", 64, (int) r.getY() + 12, 170, 18, juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (uiFont (10.0f));
    g.drawText ("battute:", 64, (int) r.getY() + 38, 60, 16, juce::Justification::centredLeft);
}

void DragTile::mouseDown (const juce::MouseEvent&) { dragStarted = false; }

void DragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 5)
        return;
    dragStarted = true;
    const int bars = StepworkProcessor::exportBarChoices[juce::jlimit (0, 3, (int) proc.params.getRawParameterValue (ids::exportBars)->load())];
    const auto file = proc.writeMidiForDrag (bars);
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

void DragTile::mouseUp (const juce::MouseEvent& e)
{
    if (dragStarted || e.mouseWasDraggedSinceMouseDown())
        return;
    const int bars = StepworkProcessor::exportBarChoices[juce::jlimit (0, 3, (int) proc.params.getRawParameterValue (ids::exportBars)->load())];
    const auto temp = proc.writeMidiForDrag (bars);
    chooser = std::make_unique<juce::FileChooser> ("Salva il pattern come MIDI",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (temp.getFileName()), "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [temp] (const juce::FileChooser& fc)
        {
            const auto dest = fc.getResult();
            if (dest != juce::File())
                temp.copyFileTo (dest.withFileExtension ("mid"));
        });
}

//==============================================================================
StepworkEditor::StepworkEditor (StepworkProcessor& p)
    : AudioProcessorEditor (p), proc (p), grid (p), dragTile (p)
{
    setLookAndFeel (&lnf);

    setupCombo (kitBox, ids::kit);
    setupCombo (channelBox, ids::channel);
    setupCombo (scaleBox, ids::scale);
    setupCombo (stepsBox, ids::steps);
    setupCombo (playBox, ids::playMode);
    setupCombo (fillBox, ids::fillEvery);
    setupCombo (barsBox, ids::exportBars);
    setupKnob (swingKnob, ids::swing);
    setupKnob (accentKnob, ids::accent);
    setupKnob (flamKnob, ids::flam);

    startButton.getProperties().set ("red", true);
    startButton.onClick = [this] { proc.internalRunning = true; };
    stopButton.onClick = [this] { proc.internalRunning = false; };
    addAndMakeVisible (startButton);
    addAndMakeVisible (stopButton);

    for (int v = 0; v < 3; ++v)
    {
        varButtons[v].onClick = [this, v] { proc.editVariation = v; grid.repaint(); refreshButtons(); };
        addAndMakeVisible (varButtons[v]);
    }
    varButtons[2].getProperties().set ("red", true);

    for (int s = 0; s < numSlots; ++s)
    {
        slotButtons[s].setButtonText (juce::String (s + 1));
        slotButtons[s].onClick = [this, s] { proc.currentSlot = s; grid.repaint(); refreshButtons(); };
        addAndMakeVisible (slotButtons[s]);
    }

    copyButton.onClick = [this] { clipboardSlot = proc.currentSlot.load(); refreshButtons(); };
    pasteButton.onClick = [this]
    {
        if (clipboardSlot >= 0 && clipboardSlot != proc.currentSlot.load())
            proc.store.copySlot (clipboardSlot, proc.currentSlot.load());
        grid.repaint();
        refreshButtons();
    };
    clearButton.onClick = [this]
    {
        proc.store.clearVariation (proc.currentSlot.load(), proc.editVariation.load());
        grid.repaint();
        refreshButtons();
    };
    saveButton.onClick = [this] { saveBank(); };
    loadButton.onClick = [this] { loadBank(); };
    for (auto* b : { &copyButton, &pasteButton, &clearButton, &saveButton, &loadButton })
        addAndMakeVisible (*b);

    loudAttachment = std::make_unique<ButtonAttachment> (proc.params, ids::loudIsOne, loudIsOneToggle);
    loudIsOneToggle.setTooltip ("DMX: Bass 1, Snare 1... sono le varianti forti. Togli la spunta se sulla tua unità è il contrario.");
    addChildComponent (loudIsOneToggle);

    addAndMakeVisible (grid);
    addAndMakeVisible (dragTile);
    barsBox.toFront (false);

    setSize (editorW, editorH);
    refreshButtons();
    startTimerHz (30);
}

StepworkEditor::~StepworkEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void StepworkEditor::setupCombo (juce::ComboBox& box, const juce::String& paramId)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (proc.params.getParameter (paramId)))
        box.addItemList (choice->choices, 1);
    addAndMakeVisible (box);
    comboAttachments.push_back (std::make_unique<ComboAttachment> (proc.params, paramId, box));
}

void StepworkEditor::setupKnob (juce::Slider& knob, const juce::String& paramId)
{
    knob.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knob.setPopupDisplayEnabled (true, true, this);
    addAndMakeVisible (knob);
    sliderAttachments.push_back (std::make_unique<SliderAttachment> (proc.params, paramId, knob));
}

void StepworkEditor::resized()
{
    // Top bar.
    kitBox.setBounds (210, 22, 190, 26);
    channelBox.setBounds (420, 22, 54, 26);
    swingKnob.setBounds (640, 14, 36, 36);
    accentKnob.setBounds (712, 14, 36, 36);
    flamKnob.setBounds (784, 14, 36, 36);
    scaleBox.setBounds (850, 22, 70, 26);
    stepsBox.setBounds (940, 22, 54, 26);
    startButton.setBounds (1066, 24, 92, 32);
    stopButton.setBounds (1168, 24, 92, 32);

    // Grid.
    grid.setBounds (24, topH + 22, sideX - 44, editorH - topH - 22 - 30);

    // Side column.
    const int x = sideX + 22, w = editorW - x - 20;
    int y = topH + 40;
    const int bw = (w - 16) / 3;
    for (int v = 0; v < 3; ++v)
        varButtons[v].setBounds (x + v * (bw + 8), y, bw, 32);

    y += 70;
    playBox.setBounds (x, y, (w - 16) / 2, 24);
    fillBox.setBounds (x + (w - 16) / 2 + 16, y, (w - 16) / 2, 24);

    y += 60;
    const int sw = (w - 18) / 4;
    for (int s = 0; s < numSlots; ++s)
        slotButtons[s].setBounds (x + (s % 4) * (sw + 6), y + (s / 4) * 32, sw, 26);
    y += 4 * 32 + 4;
    const int ab = (w - 16) / 3;
    copyButton.setBounds (x, y, ab, 26);
    pasteButton.setBounds (x + ab + 8, y, ab, 26);
    clearButton.setBounds (x + 2 * (ab + 8), y, ab, 26);
    y += 34;
    saveButton.setBounds (x, y, (w - 8) / 2, 26);
    loadButton.setBounds (x + (w - 8) / 2 + 8, y, (w - 8) / 2, 26);

    y += 44;
    loudIsOneToggle.setBounds (x - 4, y, w, 22);

    dragTile.setBounds (x, editorH - 30 - 84, w, 76);
    barsBox.setBounds (x + 112, editorH - 30 - 84 + 34, 60, 22);
}

void StepworkEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);

    // Brand.
    g.setColour (ink);
    g.setFont (uiFont (30.0f, true, true, -0.02f));
    g.drawText ("STEPWORK", 24, 16, 180, 34, juce::Justification::centredLeft);
    g.setColour (red);
    g.setFont (uiFont (9.5f, true, false, 0.3f));
    g.drawText ("RHYTHM WRITER SW-16", 24, 52, 180, 14, juce::Justification::centredLeft);

    auto label = [&g] (const juce::String& t, int cx, int y)
    {
        g.setColour (dim);
        g.setFont (uiFont (9.0f, true, false, 0.2f));
        g.drawText (t, cx - 50, y, 100, 12, juce::Justification::centred);
    };
    label ("KIT", kitBox.getBounds().getCentreX(), 54);
    label ("CH", channelBox.getBounds().getCentreX(), 54);
    label ("SHUFFLE", swingKnob.getBounds().getCentreX(), 54);
    label ("ACCENT", accentKnob.getBounds().getCentreX(), 54);
    label ("FLAM", flamKnob.getBounds().getCentreX(), 54);
    label ("SCALE", scaleBox.getBounds().getCentreX(), 54);
    label ("STEPS", stepsBox.getBounds().getCentreX(), 54);

    // Tempo display.
    auto disp = juce::Rectangle<int> (500, 18, 112, 34);
    g.setColour (display);
    g.fillRoundedRectangle (disp.toFloat(), 3.0f);
    g.setColour (juce::Colour (0xffff3a22));
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 24.0f, juce::Font::plain)));
    g.drawText (juce::String (proc.hostBpm.load(), 1), disp, juce::Justification::centred);
    label (proc.hostPlaying.load() ? juce::String::fromUTF8 ("TEMPO · HOST") : juce::String ("TEMPO"), disp.getCentreX(), 54);

    // Colour stripe.
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (ui::groupColour (i * 4));
        g.fillRect (i * editorW / 4, topH, editorW / 4, 3);
    }

    // Side column.
    g.setColour (line);
    g.fillRect (sideX, topH + 3, 1, editorH - topH - 3 - 26);
    const int x = sideX + 22;
    auto header = [&g, x] (const juce::String& t, int y)
    {
        g.setColour (dim);
        g.setFont (uiFont (9.0f, true, false, 0.2f));
        g.drawText (t, x, y, 240, 12, juce::Justification::centredLeft);
    };
    header ("VARIAZIONE IN MODIFICA", topH + 22);
    header (juce::String::fromUTF8 ("RIPRODUZIONE  ·  FILL"), topH + 92);
    header ("PATTERN " + juce::String (proc.currentSlot.load() + 1), topH + 152);

    // Footer.
    g.setColour (line);
    g.fillRect (0, editorH - 26, editorW, 1);
    g.setColour (dim);
    g.setFont (uiFont (10.0f, false, false, 0.05f));
    g.drawText ("CLIC = piano > medio > forte > spento   SHIFT+CLIC = forte   ALT+CLIC = flam   CLIC DESTRO = cancella   "
                "TRASCINA = dipingi la riga   CLIC SUL NOME = mute   CLIC DESTRO SUL NOME = note",
                24, editorH - 22, editorW - 48, 18, juce::Justification::centredLeft);
}

void StepworkEditor::refreshButtons()
{
    const int slot = proc.currentSlot.load(), var = proc.editVariation.load();
    for (int v = 0; v < 3; ++v)
        varButtons[v].setToggleState (v == var, juce::dontSendNotification);
    for (int s = 0; s < numSlots; ++s)
    {
        slotButtons[s].setToggleState (s == slot, juce::dontSendNotification);
        const bool quiet = ! proc.store.slotHasData (s);
        if ((bool) slotButtons[s].getProperties()["quiet"] != quiet)
        {
            slotButtons[s].getProperties().set ("quiet", quiet);
            slotButtons[s].repaint();
        }
    }
    pasteButton.setEnabled (clipboardSlot >= 0);
    startButton.setToggleState (proc.internalRunning.load() || proc.hostPlaying.load(), juce::dontSendNotification);
}

void StepworkEditor::timerCallback()
{
    const int kit = proc.currentSettings().kit;
    if (kit != lastKit)
    {
        lastKit = kit;
        loudIsOneToggle.setVisible (! kits[(size_t) kit]->usesVelocity);
    }
    refreshButtons();
    grid.repaint();
    repaint (500, 14, 120, 54);
}

void StepworkEditor::saveBank()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Stepwork");
    dir.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Salva la libreria di pattern", dir.getChildFile ("Libreria.stepwork"), "*.stepwork");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f != juce::File())
                proc.bankToXml()->writeTo (f.withFileExtension ("stepwork"));
        });
}

void StepworkEditor::loadBank()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Stepwork");
    chooser = std::make_unique<juce::FileChooser> ("Carica una libreria di pattern", dir, "*.stepwork");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            if (auto xml = juce::parseXML (fc.getResult()); xml != nullptr && xml->hasTagName ("Bank"))
            {
                proc.bankFromXml (*xml);
                grid.repaint();
                refreshButtons();
            }
        });
}
