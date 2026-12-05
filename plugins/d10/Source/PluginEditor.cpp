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

//==============================================================================
// Knob and envelope

ParamKnob::ParamKnob()
{
    knob.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    knob.setMouseDragSensitivity (180);
    knob.onValueChange = [this] { repaint(); };
    addAndMakeVisible (knob);
}

void ParamKnob::attach (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId, const juce::String& text)
{
    attachment.reset();
    label = text;
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramId, knob);
    repaint();
}

void ParamKnob::resized()
{
    knob.setBounds (getLocalBounds().withTrimmedTop (11).withTrimmedBottom (14));
}

void ParamKnob::paint (juce::Graphics& g)
{
    g.setColour (dim);
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    g.drawText (label, getLocalBounds().removeFromTop (11), juce::Justification::centred, false);
    g.setColour (isEnabled() ? juce::Colours::white : dim);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::bold));
    g.drawText (knob.getTextFromValue (knob.getValue()), getLocalBounds().removeFromBottom (14), juce::Justification::centred, false);
}

void EnvelopeView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0e0f10));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colour (0xff34363b));
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
    if (points == nullptr)
        return;
    const auto pts = points();
    if (pts.size() < 2)
        return;
    const float total = juce::jmax (1.0f, pts.back().x);
    auto area = r.reduced (8.0f, 8.0f);
    auto map = [&] (juce::Point<float> p) { return juce::Point<float> (area.getX() + p.x / total * area.getWidth(), area.getBottom() - p.y * area.getHeight()); };
    juce::Path path;
    path.startNewSubPath (map (pts[0]));
    for (size_t i = 1; i < pts.size(); ++i)
        path.lineTo (map (pts[i]));
    g.setColour (colour);
    g.strokePath (path, juce::PathStrokeType (2.0f));
    for (size_t i = 1; i + 1 < pts.size(); ++i)
    {
        const auto p = map (pts[i]);
        g.fillEllipse (p.x - 3, p.y - 3, 6, 6);
    }
}

//==============================================================================

namespace
{
const juce::StringArray keyModes { "WHOLE", "DUAL", "SPLIT" };
const juce::StringArray reverbModes { "Room 1", "Room 2", "Hall 1", "Hall 2", "Plate", "Tap delay 1", "Tap delay 2", "Tap delay 3", "Off" };

// Knob captions: short enough for a 58-pixel knob.
juce::String shortLabel (int field)
{
    static const std::map<juce::String, juce::String> special {
        { "coarse", "COARSE" }, { "fine", "FINE" }, { "keyf", "KEYFOLLOW" }, { "bender", "BENDER" }, { "pw", "PULSE W" },
        { "pwvelo", "PW VELO" }, { "lforate", "LFO RATE" }, { "lfodep", "LFO DEPTH" }, { "modsens", "MOD SENS" },
        { "pdepth", "DEPTH" }, { "pvelo", "VELO" }, { "ptkf", "TIME KF" }, { "pl0", "L0" }, { "pl1", "L1" }, { "pl2", "L2" },
        { "pend", "END" }, { "cutoff", "CUTOFF" }, { "reso", "RESO" }, { "fkeyf", "KEYFOLLOW" }, { "fbiasp", "BIAS PT" },
        { "fbiasl", "BIAS LV" }, { "fdepth", "ENV DEPTH" }, { "fvelo", "ENV VELO" }, { "fdkf", "DEPTH KF" }, { "ftkf", "TIME KF" },
        { "fl1", "L1" }, { "fl2", "L2" }, { "fsus", "SUSTAIN" }, { "level", "LEVEL" }, { "avelo", "VELO" },
        { "abiasp1", "BIAS P1" }, { "abiasl1", "BIAS L1" }, { "abiasp2", "BIAS P2" }, { "abiasl2", "BIAS L2" },
        { "atkf", "TIME KF" }, { "atvelo", "TIME VEL" }, { "al1", "L1" }, { "al2", "L2" }, { "asus", "SUSTAIN" } };
    const juce::String id (d10::partialFields()[(size_t) field].id);
    if (const auto it = special.find (id); it != special.end())
        return it->second;
    // P-ENV / TVF / TVA times: "T1".."T4"
    return "T" + id.getLastCharacters (1);
}

juce::String toneItem (int group, int number)
{
    juce::String s (d10::toneRef (group, number));
    if (group < 2)
        s << "  " << d10::presetToneName (group, number);
    return s;
}

// Envelopes: times are 0-100, drawn with their length plus a sustain segment of 30.
std::vector<juce::Point<float>> envelope (std::initializer_list<float> times, std::initializer_list<float> levels, float start, float end)
{
    std::vector<juce::Point<float>> pts;
    float x = 0.0f;
    pts.push_back ({ 0.0f, start });
    auto l = levels.begin();
    size_t i = 0;
    for (auto t : times)
    {
        x += 4.0f + t;
        const bool last = i == times.size() - 1;
        if (last)
        {
            pts.push_back ({ x, pts.back().y });   // sustain
            x += 4.0f + t;
            pts.push_back ({ x, end });
        }
        else
            pts.push_back ({ x, *l++ });
        ++i;
    }
    return pts;
}
} // namespace

D10Editor::D10Editor (D10Processor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    // Toolbar
    for (auto* b : { &getButton, &sendButton, &undoButton, &loadButton, &saveButton, &backupButton, &writeButton })
        addAndMakeVisible (*b);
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

    // Partials
    for (int i = 0; i < 4; ++i)
    {
        partialTabs[(size_t) i].setClickingTogglesState (false);
        partialTabs[(size_t) i].setButtonText ({});
        partialTabs[(size_t) i].onClick = [this, i] { selectPartial (i); };
        addAndMakeVisible (partialTabs[(size_t) i]);
        copyTo[(size_t) i].setButtonText ("TO P" + juce::String (i + 1));
        copyTo[(size_t) i].onClick = [this, i]
        {
            if (i == partial)
                return;
            // Copy the partial in edit onto another: parameter by parameter, so the unit gets DT1s.
            for (int f = 0; f < (int) d10::partialFields().size(); ++f)
            {
                auto* from = proc.apvts.getParameter (D10Processor::partialId (partial, f));
                auto* to = proc.apvts.getParameter (D10Processor::partialId (i, f));
                to->setValueNotifyingHost (from->getValue());
            }
        };
        addAndMakeVisible (copyTo[(size_t) i]);
    }
    waveBox.addItemList ({ "SQUARE / BANK 1", "SAW / BANK 1", "SQUARE / BANK 2", "SAW / BANK 2" }, 1);
    addAndMakeVisible (waveBox);
    addAndMakeVisible (pcmBox);
    waveBox.onChange = [this] { refreshPcmList(); };

    auto addKnobs = [this] (std::initializer_list<int> offsets)
    {
        for (auto off : offsets)
        {
            const int f = d10::findPartialField (off);
            jassert (f >= 0);
            auto* k = knobs.add (new ParamKnob());
            addAndMakeVisible (k);
            knobPlaces.push_back ({ f, {} });
        }
    };
    addKnobs ({ pp::pitchCoarse, pp::pitchFine, pp::pitchKeyf, pp::bender, pp::pulseWidth, pp::pwVelo, pp::lfoRate, pp::lfoDepth, pp::modSens });
    addKnobs ({ pp::penvDepth, pp::penvVelo, pp::penvTimeKeyf, pp::penvT1, pp::penvT2, pp::penvT3, pp::penvT4,
                pp::penvL0, pp::penvL1, pp::penvL2, pp::penvEnd });
    addKnobs ({ pp::tvaLevel, pp::tvaVelo, pp::tvaTimeKeyf, pp::tvaTimeVelo, pp::tvaT1, pp::tvaT2, pp::tvaT3, pp::tvaT4,
                pp::tvaL1, pp::tvaL2, pp::tvaSustain, pp::tvaBiasPoint1, pp::tvaBiasLevel1, pp::tvaBiasPoint2, pp::tvaBiasLevel2 });
    addKnobs ({ pp::cutoff, pp::resonance, pp::tvfKeyf, pp::tvfBiasPoint, pp::tvfBiasLevel, pp::tvfEnvDepth, pp::tvfEnvVelo,
                pp::tvfDepthKeyf, pp::tvfTimeKeyf });
    addKnobs ({ pp::tvfT1, pp::tvfT2, pp::tvfT3, pp::tvfT4, pp::tvfL1, pp::tvfL2, pp::tvfSustain });

    auto lvl = [this] (int off, float scale = 100.0f) { return (float) partialParam (d10::findPartialField (off)) / scale; };
    pitchEnv.colour = synth;
    pitchEnv.points = [this, lvl]
    {
        return envelope ({ lvl (pp::penvT1, 1), lvl (pp::penvT2, 1), lvl (pp::penvT3, 1), lvl (pp::penvT4, 1) },
                         { lvl (pp::penvL1), lvl (pp::penvL2), lvl (pp::penvL2) }, lvl (pp::penvL0), lvl (pp::penvEnd));
    };
    tvaEnv.colour = lcd;
    tvaEnv.points = [this, lvl]
    {
        return envelope ({ lvl (pp::tvaT1, 1), lvl (pp::tvaT2, 1), lvl (pp::tvaT3, 1), lvl (pp::tvaT4, 1) },
                         { lvl (pp::tvaL1), lvl (pp::tvaL2), lvl (pp::tvaSustain) }, 0.0f, 0.0f);
    };
    tvfEnv.colour = juce::Colour (0xffd0d0ca);
    tvfEnv.points = [this, lvl]
    {
        return envelope ({ lvl (pp::tvfT1, 1), lvl (pp::tvfT2, 1), lvl (pp::tvfT3, 1), lvl (pp::tvfT4, 1) },
                         { lvl (pp::tvfL1), lvl (pp::tvfL2), lvl (pp::tvfSustain) }, 0.0f, 0.0f);
    };
    for (auto* e : { &pitchEnv, &tvaEnv, &tvfEnv })
        addAndMakeVisible (*e);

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

D10Editor::~D10Editor()
{
    proc.removeChangeListener (this);
    library.setModel (nullptr);
    setLookAndFeel (nullptr);
}

int D10Editor::param (const juce::String& id) const
{
    if (auto* v = proc.apvts.getRawParameterValue (id))
        return juce::roundToInt (v->load());
    return 0;
}

int D10Editor::partialParam (int field) const { return param (D10Processor::partialId (partial, field)); }

void D10Editor::selectPartial (int p)
{
    partial = juce::jlimit (0, 3, p);
    for (int i = 0; i < knobs.size(); ++i)
    {
        const int f = knobPlaces[(size_t) i].first;
        knobs[i]->attach (proc.apvts, D10Processor::partialId (partial, f), shortLabel (f));
    }
    waveAtt.reset();
    pcmAtt.reset();
    waveAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, D10Processor::partialId (partial, d10::findPartialField (pp::waveform)), waveBox);
    lastPcmBank = -1;
    refreshPcmList();
    for (int i = 0; i < 4; ++i)
        copyTo[(size_t) i].setEnabled (i != partial);
    resized();
    repaint();
}

void D10Editor::refreshPcmList()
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

void D10Editor::refreshPorts()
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

void D10Editor::refreshPatch()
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

void D10Editor::refreshLibrary()
{
    juce::String signature;
    const auto& user = proc.getUserTones();
    for (const auto& u : user)
        signature << (u.known ? juce::String (d10::toneName (u.tone)) : "-");
    juce::Array<juce::File> files;
    proc.getDataFolder().getChildFile ("Tones").findChildFiles (files, juce::File::findFiles, false, "*.syx");
    files.sort();
    for (const auto& f : files)
        signature << f.getFileName();
    if (signature == lastLibrarySignature)
        return;
    lastLibrarySignature = signature;
    libraryModel.rows.clear();
    libraryModel.slots.clear();
    libraryModel.files.clear();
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
    libraryModel.rows.add ("#FILES (Documents/D-10 Editor/Tones)");
    libraryModel.slots.push_back (-1);
    libraryModel.files.add ({});
    for (const auto& f : files)
    {
        libraryModel.rows.add (f.getFileNameWithoutExtension());
        libraryModel.slots.push_back (-1);
        libraryModel.files.add (f);
    }
    library.updateContent();
    library.repaint();
}

void D10Editor::LibraryModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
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

void D10Editor::LibraryModel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (row < 0 || row >= rows.size() || owner == nullptr)
        return;
    if (slots[(size_t) row] >= 0)
        owner->proc.loadUserTone (slots[(size_t) row]);
    else if (files[row].existsAsFile())
        owner->proc.loadSyx (files[row]);
}

void D10Editor::showWriteDialog()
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

void D10Editor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    const auto s = proc.takeStatus();
    if (s.isNotEmpty())
        statusLabel.setText (s, juce::dontSendNotification);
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

void D10Editor::timerCallback()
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
    for (auto* e : { &pitchEnv, &tvaEnv, &tvfEnv })
        e->repaint();
    // Synth-only controls are dimmed on a PCM partial.
    const auto tone = proc.getTone();
    const bool pcm = d10::isPcmPartial (tone, partial);
    for (int i = 0; i < knobs.size(); ++i)
    {
        const int off = d10::partialFields()[(size_t) knobPlaces[(size_t) i].first].offset;
        const bool synthOnly = off == pp::pulseWidth || off == pp::pwVelo || (off >= pp::cutoff && off <= pp::tvfSustain);
        knobs[i]->setEnabled (! (pcm && synthOnly));
        knobs[i]->setAlpha (pcm && synthOnly ? 0.35f : 1.0f);
    }
    pcmBox.setEnabled (pcm);
    tvfEnv.setAlpha (pcm ? 0.35f : 1.0f);
    repaint (0, 0, getWidth(), 220);
    repaint (300, 220, getWidth() - 300, 60);
}

//==============================================================================
// Layout

void D10Editor::resized()
{
    if (knobs.isEmpty())
        return;
    auto r = getLocalBounds();
    r.removeFromTop (178);
    auto bar = r.removeFromTop (44).reduced (12, 8);
    for (auto* b : { &getButton, &sendButton, &undoButton, &loadButton, &saveButton, &backupButton, &writeButton })
    {
        b->setBounds (bar.removeFromLeft (b == &undoButton ? 62 : (b == &writeButton ? 86 : 104)));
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

    // Main
    auto main = r.reduced (16, 12);
    auto tabs = main.removeFromTop (48);
    for (int i = 0; i < 4; ++i)
    {
        partialTabs[(size_t) i].setBounds (tabs.removeFromLeft ((tabs.getWidth() - (3 - i) * 10) / (4 - i)));
        tabs.removeFromLeft (10);
    }
    main.removeFromTop (12);
    const int colW = (main.getWidth() - 24) / 3;
    auto rowA = main.removeFromTop (340);
    main.removeFromTop (12);
    auto rowB = main;
    secWg = rowA.removeFromLeft (colW); rowA.removeFromLeft (12);
    secPenv = rowA.removeFromLeft (colW); rowA.removeFromLeft (12);
    secTva = rowA;
    secTvf = rowB.removeFromLeft (colW); rowB.removeFromLeft (12);
    secFenv = rowB.removeFromLeft (colW); rowB.removeFromLeft (12);
    secTools = rowB;

    constexpr int kw = 58, kh = 68;
    int k = 0;
    auto placeKnobs = [&] (juce::Rectangle<int> area, int count)
    {
        const int perRow = juce::jmax (1, area.getWidth() / kw);
        const int gap = (area.getWidth() - perRow * kw) / juce::jmax (1, perRow - 1);
        for (int i = 0; i < count; ++i, ++k)
            knobs[k]->setBounds (area.getX() + (i % perRow) * (kw + gap), area.getY() + (i / perRow) * (kh + 4), kw, kh);
    };
    {
        auto a = secWg.reduced (10).withTrimmedTop (22);
        waveBox.setBounds (a.removeFromTop (24));
        a.removeFromTop (6);
        pcmBox.setBounds (a.removeFromTop (24));
        a.removeFromTop (10);
        placeKnobs (a, 9);
    }
    {
        auto a = secPenv.reduced (10).withTrimmedTop (22);
        pitchEnv.setBounds (a.removeFromTop (78));
        a.removeFromTop (8);
        placeKnobs (a, 11);
    }
    {
        auto a = secTva.reduced (10).withTrimmedTop (22);
        tvaEnv.setBounds (a.removeFromTop (70));
        a.removeFromTop (6);
        placeKnobs (a, 15);
    }
    placeKnobs (secTvf.reduced (10).withTrimmedTop (24), 9);
    {
        auto a = secFenv.reduced (10).withTrimmedTop (22);
        tvfEnv.setBounds (a.removeFromTop (70));
        a.removeFromTop (6);
        placeKnobs (a, 7);
    }
    {
        auto a = secTools.reduced (10).withTrimmedTop (40);
        auto copyRow = a.removeFromTop (28);
        for (int i = 0; i < 4; ++i)
        {
            copyTo[(size_t) i].setBounds (copyRow.removeFromLeft ((copyRow.getWidth() - (3 - i) * 8) / (4 - i)));
            copyRow.removeFromLeft (8);
        }
    }
}

//==============================================================================
// Painting

void D10Editor::paintSection (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& note, bool off)
{
    g.setColour (card.withMultipliedAlpha (off ? 0.6f : 1.0f));
    g.fillRoundedRectangle (r.toFloat(), 4.0f);
    g.setColour (line);
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 4.0f, 1.0f);
    auto t = r.reduced (10, 8).removeFromTop (14);
    g.setColour (off ? dim : juce::Colours::white);
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.drawText (title, t, juce::Justification::centredLeft, false);
    g.setColour (dim);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText (note, t, juce::Justification::centredRight, false);
}

void D10Editor::paintStructure (juce::Graphics& g, juce::Rectangle<float> r, int value)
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

void D10Editor::paintFront (juce::Graphics& g, juce::Rectangle<int> area)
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

    // Panel buttons (decoration) under the LCD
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
            g.drawText (juce::String ((c % 4) + 1 + row * 4), k, juce::Justification::centred, false);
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

void D10Editor::paint (juce::Graphics& g)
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

    // Partial sections
    const auto tone = proc.getTone();
    const bool pcm = d10::isPcmPartial (tone, partial);
    const auto partialName = "PARTIAL " + juce::String (partial + 1);
    paintSection (g, secWg, "WG  -  PITCH", pcm ? "PCM" : "SYNTH", false);
    paintSection (g, secPenv, "PITCH ENV  /  LFO", partialName, false);
    paintSection (g, secTva, "TVA  -  LEVEL", partialName, false);
    paintSection (g, secTvf, "TVF  -  FILTER", pcm ? "NOT USED BY PCM" : partialName, pcm);
    paintSection (g, secFenv, "TVF ENV", pcm ? "NOT USED BY PCM" : partialName, pcm);
    paintSection (g, secTools, "COPY PARTIAL " + juce::String (partial + 1), "", false);
    {
        auto t = secTools.reduced (12).withTrimmedTop (78);
        g.setColour (dim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawFittedText ("Copies every parameter of this partial onto another one; each change goes to the D-10 as a DT1.\n\n"
                          "Partial on/off is in TONE - COMMON. Partials set to PCM by the Structure ignore the filter, "
                          "its envelope, the pulse width and the square/saw choice.",
                          t, juce::Justification::topLeft, 8);
    }

    g.setColour (juce::Colour (0xff0f1012));
    g.fillRect (getLocalBounds().removeFromBottom (26));
}

void D10Editor::paintOverChildren (juce::Graphics& g)
{
    // Partial tabs: type badge, name, what it plays, on/off lamp.
    const auto tone = proc.getTone();
    for (int i = 0; i < 4; ++i)
    {
        auto r = partialTabs[(size_t) i].getBounds().toFloat();
        g.setColour (card);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (i == partial ? juce::Colour (0xffe9e9e4) : line);
        g.drawRoundedRectangle (r.reduced (i == partial ? 1.0f : 0.5f), 4.0f, i == partial ? 2.0f : 1.0f);
        const bool isPcm = d10::isPcmPartial (tone, i);
        auto badge = juce::Rectangle<float> (r.getX() + 10, r.getCentreY() - 13, 26, 26);
        g.setColour (isPcm ? pcm : synth);
        g.fillRoundedRectangle (badge, 3.0f);
        g.setColour (juce::Colour (0xff111111));
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (isPcm ? "P" : "S", badge, juce::Justification::centred, false);
        const int base = d10::partialBase (i);
        const int wave = tone[(size_t) (base + pp::waveform)];
        juce::String what = isPcm ? "PCM " + juce::String ((wave >> 1) + 1) + "-" + juce::String (tone[(size_t) (base + pp::pcmWave)] + 1) + " "
                                        + d10::pcmName ((wave >> 1) & 1, tone[(size_t) (base + pp::pcmWave)])
                                  : juce::String ("SYNTH  ") + ((wave & 1) ? "SAW" : "SQUARE");
        const auto st = d10::structure (tone[(size_t) (i < 2 ? d10::common::structure12 : d10::common::structure34)]);
        if (st.pairing != d10::Structure::mixed && st.pairing != d10::Structure::stereo)
            what << "  RING";
        auto txt = r.withTrimmedLeft (46).withTrimmedRight (26);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText ("PARTIAL " + juce::String (i + 1), txt.removeFromTop (r.getHeight() * 0.5f).withTrimmedTop (6), juce::Justification::bottomLeft, false);
        g.setColour (dim);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (what, txt.withTrimmedTop (2), juce::Justification::topLeft, true);
        const bool on = (tone[d10::common::mute] >> i) & 1;
        g.setColour (on ? red : juce::Colour (0xff3a1210));
        g.fillEllipse (r.getRight() - 20, r.getCentreY() - 6, 12, 12);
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
