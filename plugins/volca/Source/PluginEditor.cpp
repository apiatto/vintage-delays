#include "PluginEditor.h"

namespace
{
const juce::Colour orangeLight (0xffd4501e);   // values on the light (bass) panel
const juce::Colour orangeDark (0xffff8a3a);    // values on the dark (keys) panel
const juce::Colour stripBg (0xff121314);
const juce::Colour stripText (0xffcccccc);

constexpr float startAngle = -0.75f * juce::MathConstants<float>::pi;
constexpr float endAngle = 0.75f * juce::MathConstants<float>::pi;
constexpr float knobRadius = 23.0f;

juce::Colour accent (bool dark) { return dark ? orangeDark : orangeLight; }
juce::Colour ink (bool dark) { return dark ? juce::Colour (0xffeeeeee) : juce::Colour (0xff1b1b1b); }
juce::Colour lineColour (bool dark) { return dark ? juce::Colour (0xff8a8c90) : juce::Colour (0xff5a5e60); }

void dashedEllipse (juce::Graphics& g, juce::Rectangle<float> r, float thickness)
{
    juce::Path p, dashed;
    p.addEllipse (r);
    const float dashes[] = { 5.0f, 4.0f };
    juce::PathStrokeType (thickness).createDashedStroke (dashed, p, dashes, 2);
    g.fillPath (dashed);
}

void dashedRect (juce::Graphics& g, juce::Rectangle<float> r, float corner, float thickness)
{
    juce::Path p, dashed;
    p.addRoundedRectangle (r, corner);
    const float dashes[] = { 4.0f, 3.0f };
    juce::PathStrokeType (thickness).createDashedStroke (dashed, p, dashes, 2);
    g.fillPath (dashed);
}
} // namespace

//==============================================================================
VolcaLookAndFeel::VolcaLookAndFeel (bool darkPanel) : dark (darkPanel)
{
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff2a2c2f));
    setColour (juce::ComboBox::textColourId, juce::Colour (0xffeeeeee));
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff555555));
    setColour (juce::ComboBox::arrowColourId, orangeDark);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff222326));
    setColour (juce::PopupMenu::textColourId, juce::Colour (0xffeeeeee));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, orangeLight);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff222326));
    setColour (juce::TooltipWindow::textColourId, juce::Colour (0xffeeeeee));
    setColour (juce::TooltipWindow::outlineColourId, orangeLight);
    setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xff222326));
    setColour (juce::BubbleComponent::outlineColourId, orangeLight);
    setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff222326));
    setColour (juce::AlertWindow::textColourId, juce::Colour (0xffeeeeee));
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff2a2c2f));
    setColour (juce::TextEditor::textColourId, juce::Colour (0xffeeeeee));
}

// Dark knob with a translucent ring and a white pointer; a dashed outline for panel-only controls.
void VolcaLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                         float start, float end, juce::Slider& s)
{
    const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float r = juce::jmin ((float) w, (float) h) * 0.5f - 5.0f;
    const float angle = start + pos * (end - start);
    const bool panelOnly = (bool) s.getProperties()["panelOnly"];

    if (panelOnly)
    {
        g.setColour (juce::Colour (0xff888888));
        dashedEllipse (g, { c.x - r, c.y - r, r * 2.0f, r * 2.0f }, 2.0f);
        g.setColour (juce::Colour (0xff999999));
        g.drawLine ({ c.getPointOnCircumference (r * 0.35f, angle), c.getPointOnCircumference (r - 4.0f, angle) }, 3.0f);
        return;
    }

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - r - 4.0f, c.y - r - 1.0f, (r + 4.0f) * 2.0f, (r + 4.0f) * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (dark ? 0.25f : 0.4f));
    g.fillEllipse (c.x - r - 4.0f, c.y - r - 4.0f, (r + 4.0f) * 2.0f, (r + 4.0f) * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5b5f63), c.x - r * 0.3f, c.y - r * 0.4f,
                                             juce::Colour (0xff1c1d1f), c.x + r * 0.7f, c.y + r, true));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colour (0xfff4f4f4));
    g.drawLine ({ c.getPointOnCircumference (r * 0.25f, angle), c.getPointOnCircumference (r - 4.0f, angle) }, 3.0f);
}

void VolcaLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool hot = (bool) b.getProperties()["hot"];
    auto base = hot ? orangeLight : juce::Colour (0xff2a2c2f);
    if (down) base = base.darker (0.3f);
    else if (highlighted) base = base.brighter (0.12f);
    g.setColour (base);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (hot ? orangeLight : juce::Colour (0xff555555));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    if (b.getClickingTogglesState())
    {
        const juce::Rectangle<float> box (r.getX() + 7.0f, r.getCentreY() - 6.0f, 12.0f, 12.0f);
        g.setColour (juce::Colour (0xff111111));
        g.fillRoundedRectangle (box, 2.0f);
        if (b.getToggleState())
        {
            g.setColour (orangeDark);
            g.fillRoundedRectangle (box.reduced (2.5f), 1.5f);
        }
    }
}

void VolcaLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour ((bool) b.getProperties()["hot"] ? juce::Colours::white : stripText);
    g.setFont (juce::FontOptions (12.0f, (bool) b.getProperties()["hot"] ? juce::Font::bold : juce::Font::plain));
    auto area = b.getLocalBounds().reduced (4, 0);
    if (b.getClickingTogglesState())
        area.removeFromLeft (20);
    g.drawFittedText (b.getButtonText(), area, juce::Justification::centred, 2, 0.8f);
}

//==============================================================================
SegmentSwitch::SegmentSwitch (juce::RangedAudioParameter& p, const juce::StringArray& l, bool panel, bool darkPanel)
    : param (p),
      attachment (p, [this] (float v) { value = juce::roundToInt (v); repaint(); }),
      labels (l), panelOnly (panel), dark (darkPanel)
{
    attachment.sendInitialUpdate();
}

void SegmentSwitch::paint (juce::Graphics& g)
{
    const bool single = labels.size() == 1;   // a single label switches a toggle on and off
    const float w = 40.0f, gap = 3.0f, h = (float) getHeight();
    for (int i = 0; i < labels.size(); ++i)
    {
        const juce::Rectangle<float> r ((float) i * (w + gap), 0.0f, w, h);
        const bool on = single ? value != 0 : value == i;
        const auto lit = panelOnly ? juce::Colour (0xff888888) : accent (dark);
        if (on)
        {
            g.setColour (lit);
            g.fillRoundedRectangle (r.reduced (0.5f), 3.0f);
        }
        g.setColour (on ? lit : juce::Colour (0xff777777));
        if (panelOnly && ! on)
            dashedRect (g, r.reduced (0.5f), 3.0f, 1.0f);
        else
            g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        g.setColour (on ? juce::Colours::white : ink (dark).withAlpha (0.85f));
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawFittedText (labels[i], r.toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }
}

void SegmentSwitch::mouseDown (const juce::MouseEvent& e)
{
    if (labels.size() == 1)
    {
        attachment.setValueAsCompleteGesture (value != 0 ? 0.0f : 1.0f);
        return;
    }
    const int i = juce::jlimit (0, labels.size() - 1, (int) (e.position.x / 43.0f));
    attachment.setValueAsCompleteGesture ((float) i);
}

//==============================================================================
VolcaPanel::VolcaPanel (VolcaProcessor& p) : proc (p), lnf (VOLCA_KEYS != 0), dark (VOLCA_KEYS != 0)
{
    setLookAndFeel (&lnf);

   #if VOLCA_KEYS
    boxes = { { { 20, 92, 330, 170 }, "VOICE / VCO", false }, { { 365, 92, 250, 170 }, "VCF", false },
              { { 630, 92, 260, 170 }, "LFO", false }, { { 905, 92, 255, 170 }, "EG", false },
              { { 20, 282, 330, 150 }, "DELAY", false }, { { 365, 282, 250, 150 }, "SOLO VIA MIDI", true },
              { { 630, 282, 530, 150 }, "PROMEMORIA PANNELLO", false } };
    addKnob ("voice", 35, 130);      addKnob ("octave", 115, 130);
    addKnob ("detune", 195, 130);    addKnob ("vcoEgInt", 275, 130);
    addKnob ("cutoff", 380, 130);    addKnob ("peak", 460, 130);       addKnob ("vcfEgInt", 540, 130);
    addKnob ("lfoRate", 645, 130);   addKnob ("lfoPitchInt", 725, 130); addKnob ("lfoCutoffInt", 805, 130);
    addKnob ("attack", 920, 130);    addKnob ("decayRelease", 1000, 130); addKnob ("sustain", 1080, 130);
    addKnob ("delayTime", 40, 315);  addKnob ("delayFeedback", 120, 315);
    addKnob ("portamento", 385, 315); addKnob ("expression", 475, 315);
    addSwitch ("WAVE", 650, 226, { "lfoWave" });
    addSwitch ("TRIG SYNC", 780, 226, { "trigSync" }, { "OFF", "ON" });
    addSwitch ("TEMPO DELAY", 215, 320, { "tempoDelay" }, { "OFF", "ON" });
    legends.push_back ({ { 35, 238 }, juce::String (juce::CharPointer_UTF8 ("POLY \xc2\xb7 UNISON \xc2\xb7 OCTAVE \xc2\xb7 FIFTH \xc2\xb7 UNI RING \xc2\xb7 POLY RING")) });
    reminderArea = { 645, 310, 500, 110 };
   #else
    boxes = { { { 20, 92, 250, 170 }, "LFO", false }, { { 285, 92, 330, 170 }, "VCO", false },
              { { 630, 92, 170, 170 }, "VCF", false }, { { 815, 92, 345, 170 }, "EG", false },
              { { 20, 282, 560, 150 }, "SOLO VIA MIDI", true }, { { 595, 282, 565, 150 }, "PROMEMORIA PANNELLO", false } };
    addKnob ("lfoRate", 40, 130);    addKnob ("lfoInt", 120, 130);
    addKnob ("octave", 300, 130);    addKnob ("pitch1", 380, 130);     addKnob ("pitch2", 460, 130); addKnob ("pitch3", 540, 130);
    addKnob ("cutoff", 645, 130);    addKnob ("peak", 722, 130);
    addKnob ("attack", 830, 130);    addKnob ("decayRelease", 910, 130); addKnob ("cutoffEgInt", 990, 130);
    addKnob ("slideTime", 50, 315);  addKnob ("gateTime", 140, 315);   addKnob ("expression", 230, 315);
    addSwitch ("WAVE", 190, 128, { "lfoWave" });
    addSwitch ("TARGET", 75, 222, { "lfoAmp", "lfoPitch", "lfoCutoff" }, { "AMP", "PITCH", "CUTOFF" });
    addSwitch (juce::String (juce::CharPointer_UTF8 ("ONDA VCO 1 \xc2\xb7 2 \xc2\xb7 3")), 300, 222, { "wave1", "wave2", "wave3" });
    addSwitch ("SUSTAIN", 1070, 128, { "sustainOn" }, { "OFF", "ON" });
    addSwitch ("AMP EG", 1070, 185, { "ampEg" }, { "OFF", "ON" });
    legends.push_back ({ { 330, 320 }, "Parametri che il volca bass\nha solo via MIDI: nessuna\nmanopola sul pannello." });
    reminderArea = { 610, 310, 535, 110 };
   #endif

    // MIDI and preset strip.
    for (auto* c : std::initializer_list<juce::Component*> { &outBox, &channelBox, &presetButton, &saveButton, &prevButton, &nextButton,
                                                             &notesButton, &clockButton, &recallButton, &sendButton })
        addAndMakeVisible (c);

    for (int ch = 1; ch <= 16; ++ch)
        channelBox.addItem (juce::String (ch), ch);
    channelBox.setSelectedId (proc.getChannel(), juce::dontSendNotification);
    channelBox.onChange = [this] { proc.setChannel (channelBox.getSelectedId()); };
    channelBox.setTooltip ("Canale MIDI del volca (si imposta accendendolo con MEMORY premuto e un tasto 1-16)");
    outBox.onChange = [this]
    {
        const int i = outBox.getSelectedId() - 2;
        if (outBox.getSelectedId() == 1 || juce::isPositiveAndBelow (i, outIds.size()))
            proc.setOutputPort (outBox.getSelectedId() == 1 ? juce::String() : outIds[i]);
    };
    outBox.setTooltip ("Porta MIDI che arriva al volca (anche attraverso il MIDI THRU di un altro strumento)");
    refreshPortList();

    presetButton.setTooltip ("Preset: quelli di partenza e i tuoi (Documenti/Volca Editor). Sceglierne uno manda tutto il suono al volca.");
    presetButton.onClick = [this] { showPresetMenu(); };
    saveButton.setButtonText ("SALVA");
    saveButton.setTooltip ("Salva il suono attuale come preset, comprese le posizioni da impostare a mano");
    saveButton.onClick = [this] { savePreset(); };
    prevButton.setButtonText ("<");
    nextButton.setButtonText (">");
    prevButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick = [this] { stepPreset (1); };

    const auto& state = proc.apvts.state;
    auto setupToggle = [] (juce::TextButton& b, const juce::String& text, bool on, const juce::String& tip)
    {
        b.setButtonText (text);
        b.setClickingTogglesState (true);
        b.setToggleState (on, juce::dontSendNotification);
        b.setTooltip (tip);
    };
    setupToggle (notesButton, "Note dalla traccia", (bool) state.getProperty (StateIDs::notesThru, true),
                 "Le note, il pitch bend e i controller della traccia Logic vanno al volca, sul suo canale");
    notesButton.onClick = [this] { proc.apvts.state.setProperty (StateIDs::notesThru, notesButton.getToggleState(), nullptr); };
    setupToggle (clockButton, "Clock", (bool) state.getProperty (StateIDs::clockOut, false),
                 "Mentre Logic suona, manda il MIDI clock al tempo del progetto (sequencer e delay del volca a tempo). "
                 "Sul volca il global MIDI Clock Src deve essere su Auto.");
    clockButton.onClick = [this] { proc.apvts.state.setProperty (StateIDs::clockOut, clockButton.getToggleState(), nullptr); };
    setupToggle (recallButton, "Richiama all'apertura", (bool) state.getProperty (StateIDs::recallOnLoad, true),
                 "Quando apri il progetto, rimanda il suono salvato al volca");
    recallButton.onClick = [this] { proc.apvts.state.setProperty (StateIDs::recallOnLoad, recallButton.getToggleState(), nullptr); };
    sendButton.setButtonText ("SEND TO VOLCA");
    sendButton.getProperties().set ("hot", true);
    sendButton.setTooltip ("Manda tutti i controller al volca: il suono dell'editor sostituisce quello del volca");
    sendButton.onClick = [this] { proc.requestSendAll(); };

    lastSendAll = proc.sendAllCount.load();
    startTimerHz (20);
}

VolcaPanel::~VolcaPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void VolcaPanel::addKnob (const char* id, float x, float y)
{
    const int index = volca::findParam (id);
    jassert (index >= 0);
    const auto& p = volca::params[index];
    auto k = std::make_unique<Knob>();
    k->index = index;
    k->centre = { x + 32.0f, y + 23.0f };
    addAndMakeVisible (k->slider);
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k->slider.setRotaryParameters (startAngle + juce::MathConstants<float>::twoPi, endAngle + juce::MathConstants<float>::twoPi, true);
    k->slider.setPopupDisplayEnabled (true, true, this);
    k->slider.getProperties().set ("panelOnly", p.cc < 0);
    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->slider);
    k->slider.setDoubleClickReturnValue (true, (double) p.defaultValue);
    k->slider.setTooltip (p.cc >= 0 ? juce::String (p.name) + " (CC " + juce::String (p.cc) + ")"
                                    : juce::String (p.label) + ": il volca non lo riceve via MIDI. Si imposta a mano; qui resta come appunto nel preset.");
    knobs.push_back (std::move (k));
}

void VolcaPanel::addSwitch (const juce::String& title, float x, float y, std::initializer_list<const char*> ids, const juce::StringArray& labels)
{
    float dx = 0.0f;
    bool first = true;
    int n = 0;
    for (const auto* id : ids)
    {
        const int index = volca::findParam (id);
        jassert (index >= 0);
        const auto& p = volca::params[index];
        juce::StringArray l = labels;
        if (ids.size() > 1 && p.kind == volca::Kind::toggle)
            l = { labels[n] };
        else if (l.isEmpty())
            l = juce::StringArray::fromTokens (p.choices, "|", "");
        auto s = std::make_unique<SegmentSwitch> (*proc.apvts.getParameter (id), l, p.cc < 0, dark);
        s->setTooltip (p.cc < 0 ? juce::String (p.name).upToFirstOccurrenceOf (" (", false, false)
                                      + ": il volca non lo riceve via MIDI, si imposta a mano (appunto nel preset)"
                                : juce::String (p.name));
        addAndMakeVisible (*s);
        const float w = (float) s->preferredWidth();
        switches.push_back ({ std::move (s), first ? title : juce::String(), { x + dx, y } });
        dx += w + 10.0f;
        first = false;
        ++n;
    }
}

void VolcaPanel::refreshPortList()
{
    outBox.clear (juce::dontSendNotification);
    outIds.clear();
    outBox.addItem ("(nessuna)", 1);
    const auto& s = proc.apvts.state;
    const auto currentId = proc.isOutputOpen() ? s.getProperty (StateIDs::outPort).toString() : juce::String();
    int selected = 1;
    for (const auto& d : juce::MidiOutput::getAvailableDevices())
    {
        outIds.add (d.identifier);
        outBox.addItem (d.name, outIds.size() + 1);
        if (d.identifier == currentId)
            selected = outIds.size() + 1;
    }
    const auto savedName = s.getProperty (StateIDs::outPortName).toString();
    if (selected == 1 && savedName.isNotEmpty())
    {
        outBox.addItem (savedName + " (non collegata)", 1000);
        selected = 1000;
    }
    outBox.setSelectedId (selected, juce::dontSendNotification);
}

void VolcaPanel::showPresetMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Preset di partenza");
    for (int i = 0; i < volca::numPresets; ++i)
        menu.addItem (i + 1, volca::presets[i].name);
    const auto files = proc.userPresets();
    menu.addSectionHeader ("I miei preset");
    if (files.isEmpty())
        menu.addItem (-1, "(nessuno: usa SALVA)", false);
    for (int i = 0; i < files.size(); ++i)
        menu.addItem (1000 + i, files[i].getFileNameWithoutExtension());
    menu.addSeparator();
    menu.addItem (999, "Apri la cartella dei preset");
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton), [this, files] (int result)
    {
        if (result >= 1 && result <= volca::numPresets)
            proc.applyPreset (result - 1);
        else if (result >= 1000 && result - 1000 < files.size())
            proc.loadUserPreset (files[result - 1000]);
        else if (result == 999)
        {
            VolcaProcessor::userPresetFolder().createDirectory();
            VolcaProcessor::userPresetFolder().startAsProcess();
        }
    });
}

void VolcaPanel::stepPreset (int delta)
{
    // Factory presets first, then the user's, in one ring.
    const auto files = proc.userPresets();
    const int total = volca::numPresets + files.size();
    const auto name = proc.getPresetName();
    int current = -1;
    for (int i = 0; i < volca::numPresets; ++i)
        if (name == volca::presets[i].name) current = i;
    for (int i = 0; i < files.size(); ++i)
        if (files[i].getFileNameWithoutExtension() == juce::File::createLegalFileName (name)) current = volca::numPresets + i;
    const int next = current < 0 ? (delta > 0 ? 0 : total - 1) : (current + delta + total) % total;
    if (next < volca::numPresets)
        proc.applyPreset (next);
    else
        proc.loadUserPreset (files[next - volca::numPresets]);
}

void VolcaPanel::savePreset()
{
    saveDialog = std::make_unique<juce::AlertWindow> ("Salva preset", "Nome del preset:", juce::MessageBoxIconType::NoIcon, this);
    saveDialog->addTextEditor ("name", proc.getPresetName());
    saveDialog->addButton ("Salva", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveDialog->addButton ("Annulla", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    saveDialog->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int result)
    {
        if (result == 1 && saveDialog != nullptr)
        {
            const auto name = saveDialog->getTextEditorContents ("name");
            status = proc.saveUserPreset (name) ? "Preset salvato: " + name : "Preset non salvato";
        }
        saveDialog.reset();
    }), false);
}

void VolcaPanel::timerCallback()
{
    if (proc.midiOutActivity.exchange (false))
        midiLedHold = 3;
    if (midiLedHold > 0)
        --midiLedHold;

    if (const int n = proc.sendAllCount.load(); n != lastSendAll)
    {
        lastSendAll = n;
        status = "Suono mandato al volca alle " + juce::Time::getCurrentTime().formatted ("%H:%M:%S");
    }

    if (--portRefreshCountdown <= 0)
    {
        portRefreshCountdown = 40;
        if (! outBox.isPopupActive() && juce::MidiOutput::getAvailableDevices().size() != outIds.size())
            refreshPortList();
    }
    channelBox.setSelectedId (proc.getChannel(), juce::dontSendNotification);
    presetButton.setButtonText (proc.getPresetName() + "  v");
    repaint();
}

//==============================================================================

void VolcaPanel::paint (juce::Graphics& g)
{
    const float W = (float) designWidth, H = (float) faceHeight;
    const auto text = ink (dark);

    // Face with faint vertical grooves.
    if (dark)
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b2c2f), 0, 0, juce::Colour (0xff1f2022), 0, H, false));
    else
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd9dcdc), 0, 0, juce::Colour (0xffc3c7c8), 0, H, false));
    g.fillRect (0.0f, 0.0f, W, H);
    g.setColour (dark ? juce::Colours::white.withAlpha (0.04f) : juce::Colours::black.withAlpha (0.05f));
    for (float x = 58.0f; x < W; x += 59.0f)
        g.fillRect (x, 0.0f, 1.0f, H);

    // Name.
    g.setColour (text);
    g.setFont (juce::FontOptions (30.0f));
    g.drawSingleLineText ("volca", 28, 50);
    g.setFont (juce::FontOptions (30.0f, juce::Font::bold));
    g.drawSingleLineText (VOLCA_KEYS ? "keys" : "bass",
                          28 + juce::roundToInt (juce::GlyphArrangement::getStringWidth (juce::FontOptions (30.0f), "volca ")), 50);
    g.setColour (text.withAlpha (0.75f));
    g.setFont (juce::FontOptions (10.0f));
    g.drawSingleLineText (VOLCA_KEYS ? "ANALOGUE LOOP SYNTH  -  EDITOR" : "ANALOGUE BASS MACHINE  -  EDITOR", 30, 68);

    // Seven-segment style display: MIDI channel, flashes while sending.
    {
        const juce::Rectangle<float> d (W - 170.0f, 20.0f, 112.0f, 44.0f);
        g.setColour (juce::Colour (0xff1a0606));
        g.fillRoundedRectangle (d, 4.0f);
        const auto red = juce::Colour (0xffff2a1a);
        g.setColour (red.withAlpha (midiLedHold > 0 ? 1.0f : 0.85f));
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 28.0f, juce::Font::bold));
        g.drawText ("CH." + juce::String (proc.getChannel()).paddedLeft ('0', 2), d, juce::Justification::centred);
        g.setColour (midiLedHold > 0 ? red : juce::Colour (0xff3a1010));
        g.fillEllipse (d.getRight() + 12.0f, d.getCentreY() - 5.0f, 10.0f, 10.0f);
        g.setColour (text.withAlpha (0.7f));
        g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
        g.drawText ("MIDI", juce::Rectangle<float> (d.getRight() + 2.0f, d.getCentreY() + 7.0f, 30.0f, 12.0f), juce::Justification::centred);
    }

    // Sections.
    for (const auto& b : boxes)
    {
        g.setColour (lineColour (dark));
        g.drawRoundedRectangle (b.area, 6.0f, 1.5f);
        if (b.tag)
        {
            const float tw = juce::GlyphArrangement::getStringWidth (juce::FontOptions (10.0f, juce::Font::bold), b.title) + 26.0f;
            const juce::Rectangle<float> tag (b.area.getX() + 12.0f, b.area.getY() - 9.0f, tw, 20.0f);
            g.setColour (dark ? juce::Colour (0xffeeeeee) : juce::Colour (0xff1b1b1b));
            g.fillRoundedRectangle (tag, 4.0f);
            g.setColour (dark ? juce::Colour (0xff222222) : juce::Colour (0xffdddddd));
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (b.title, tag, juce::Justification::centred);
        }
        else
        {
            g.setColour (text);
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            g.drawText (b.title.replace (" ", "  "), juce::Rectangle<float> (b.area.getX() + 12.0f, b.area.getY() + 6.0f, b.area.getWidth() - 24.0f, 18.0f),
                        juce::Justification::centredLeft);
        }
    }

    // Knob labels and values.
    for (const auto& k : knobs)
    {
        const auto& p = volca::params[k->index];
        const int v = proc.paramValue (k->index);
        const auto c = k->centre;
        g.setColour (p.cc < 0 ? text.withAlpha (0.6f) : text);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (p.label, juce::Rectangle<float> (c.x - 45.0f, c.y + knobRadius + 8.0f, 90.0f, 13.0f), juce::Justification::centred);

        juce::String value;
        if (p.cc < 0)
            value = "a mano";
        else
        {
            value = "CC" + juce::String (p.cc) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "));
            if (p.kind == volca::Kind::choice)
                value << juce::StringArray::fromTokens (p.choices, "|", "")[v];
            else if (p.kind == volca::Kind::bipolar)
                value << (v > 64 ? "+" : "") << juce::String (v - 64);
            else
                value << v;
        }
        g.setColour (p.cc < 0 ? juce::Colour (0xff888888) : accent (dark));
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.5f, juce::Font::bold));
        g.drawText (value, juce::Rectangle<float> (c.x - 45.0f, c.y + knobRadius + 22.0f, 90.0f, 13.0f), juce::Justification::centred);
    }

    // Switch titles.
    g.setColour (text);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    for (const auto& s : switches)
        if (s.title.isNotEmpty())
            g.drawText (s.title, juce::Rectangle<float> (s.topLeft.x, s.topLeft.y - 2.0f, 220.0f, 13.0f), juce::Justification::centredLeft);

    // Legends.
    g.setColour (text.withAlpha (0.85f));
    g.setFont (juce::FontOptions (10.5f));
    for (const auto& l : legends)
        g.drawMultiLineText (l.text, juce::roundToInt (l.at.x), juce::roundToInt (l.at.y), 330);

    // Panel reminder: what MIDI cannot set, with the stored positions.
    {
        auto r = reminderArea;
        auto legend = r.removeFromTop (20.0f);
        g.setColour (juce::Colour (0xff888888));
        dashedRect (g, legend.withWidth (72.0f).reduced (0.0f, 1.0f), 9.0f, 1.5f);
        g.setColour (text);
        g.setFont (juce::FontOptions (10.5f));
        g.drawText ("tratteggio", legend.withWidth (72.0f), juce::Justification::centred);
        g.drawText ("= il volca non lo riceve via MIDI: impostalo a mano. Resta salvato nel preset.",
                    legend.withTrimmedLeft (80.0f), juce::Justification::centredLeft);
        r.removeFromTop (12.0f);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ("Da impostare a mano per \"" + proc.getPresetName() + "\":", r.removeFromTop (16.0f), juce::Justification::centredLeft);
        g.setFont (juce::FontOptions (11.0f));
        g.drawFittedText (proc.panelReminder(), r.toNearestInt(), juce::Justification::topLeft, 4, 0.9f);
    }

    // Strip.
    const float sy = (float) faceHeight;
    g.setColour (stripBg);
    g.fillRect (0.0f, sy, W, (float) stripHeight);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawFittedText (VOLCA_KEYS ? "VOLCA KEYS\nEDITOR" : "VOLCA BASS\nEDITOR", juce::Rectangle<int> (14, (int) sy, 90, stripHeight),
                      juce::Justification::centredLeft, 2);
    g.setColour (stripText);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("Porta", juce::Rectangle<float> (104.0f, sy, 40.0f, (float) stripHeight), juce::Justification::centredLeft);
    g.drawText ("Canale", juce::Rectangle<float> (328.0f, sy, 44.0f, (float) stripHeight), juce::Justification::centredLeft);

    juce::String info = status;
    g.setColour (juce::Colour (0xff88ff88));
    if (! proc.isOutputOpen())
    {
        info = "Nessuna porta MIDI";
        g.setColour (juce::Colour (0xffffb040));
    }
    else if (! proc.soundKnown.load())
    {
        info = "Non ancora mandato: SEND TO VOLCA";
        g.setColour (juce::Colour (0xffffb040));
    }
    else if (info.isEmpty())
        info = "Editor e volca allineati";
    g.setFont (juce::FontOptions (11.0f));
    g.drawFittedText (info, juce::Rectangle<int> (1046, (int) sy, 128, stripHeight), juce::Justification::centredRight, 2);
}

void VolcaPanel::resized()
{
    for (const auto& k : knobs)
    {
        const int d = juce::roundToInt ((knobRadius + 5.0f) * 2.0f);
        k->slider.setBounds (juce::roundToInt (k->centre.x) - d / 2, juce::roundToInt (k->centre.y) - d / 2, d, d);
    }
    for (const auto& s : switches)
        s.component->setBounds (juce::roundToInt (s.topLeft.x), juce::roundToInt (s.topLeft.y) + 14,
                                s.component->preferredWidth(), 20);

    const int y = faceHeight + 12, h = stripHeight - 24;
    outBox.setBounds (142, y, 180, h);
    channelBox.setBounds (372, y, 54, h);
    presetButton.setBounds (436, y, 150, h);
    saveButton.setBounds (592, y, 54, h);
    prevButton.setBounds (650, y, 28, h);
    nextButton.setBounds (680, y, 28, h);
    notesButton.setBounds (716, y, 96, h);
    clockButton.setBounds (816, y, 62, h);
    recallButton.setBounds (882, y, 96, h);
    sendButton.setBounds (982, y - 3, 66, h + 6);
}

//==============================================================================
VolcaEditor::VolcaEditor (VolcaProcessor& p)
    : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, VolcaPanel::designWidth, VolcaPanel::designHeight);

    const double aspect = (double) VolcaPanel::designWidth / VolcaPanel::designHeight;
    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (aspect);
        c->setSizeLimits (800, (int) (800 / aspect), 2400, (int) (2400 / aspect));
    }
    setSize (1180, juce::roundToInt (1180 / aspect));
}

void VolcaEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff111111));
}

void VolcaEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) VolcaPanel::designWidth));
}
