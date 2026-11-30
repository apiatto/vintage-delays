#include "PluginEditor.h"

namespace
{
const juce::Colour panelBlack (0xff121212);
const juce::Colour earBlack (0xff0a0a0a);
const juce::Colour stripGrey (0xffc4c6c4);
const juce::Colour stripText (0xff141414);
const juce::Colour keyGrey (0xff8f9294);
const juce::Colour keyText (0xff151515);
const juce::Colour ledRed (0xffff2a1a);
const juce::Colour segOn (0xffff2a12);
const juce::Colour segOff (0xff3a0906);
const juce::Colour setupText (0xffd8d8d8);
const juce::Colour accent (0xff3c9be0);       // section titles, blue as on the unit
const juce::Colour capBlue (0xff6aaecb);      // light blue knob caps
const juce::Colour extYellow (0xffe0b030);   // EXT. legend on the MIX knob

juce::String transportText (const char* paramId, int cc)
{
    if (cc >= 0)
        return " (CC " + juce::String (cc) + ")";
    for (const auto& l : bs::sysex::locations)
        if (juce::String (l.id) == paramId)
            return " (no controller: sent as a SysEx program dump)";
    return " (not decoded in the dump yet: saved in the project only)";
}

constexpr float knobY = 50.0f, knobSize = 62.0f;
constexpr float stripY = 84.0f, stripH = 12.0f;
constexpr float switchY = 120.0f, switchH = 18.0f;
constexpr float bottomStripY = 166.0f;

struct Section { float x0, x1; const char* title; };
const Section sections[] = {
    { 70.0f, 290.0f, "" },                    // master volume
    { 296.0f, 640.0f, "DATA ENTRY" },
    { 646.0f, 820.0f, "LFO" },
    { 826.0f, 916.0f, "OSC 1" },
    { 922.0f, 1086.0f, "OSC 2" },
    { 1092.0f, 1340.0f, "OSC 1-2 MOD/SYNC" },
    { 1346.0f, 1594.0f, "FILTER" },
    { 1600.0f, 1930.0f, "ENVELOPES" },
};

const char* keyCaps[12] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "-", "+" };
const char* keyLabels[12] = { "POLY MODE", "PITCH BEND", "PITCH MOD", "FILTER MOD", "AT/BTH P.MOD", "AT/BTH F.MOD",
                              "AT/BTH EG BIAS", "MIDI/LFO CLK", "CV/GATE CH", "TUNING", "SAVE TYPE", "SAVE" };
const int keyGrid[4][3] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 10, 0, 11 } };
juce::Point<float> keyCentre (int row, int col) { return { 330.0f + (float) col * 52.0f, 30.0f + (float) row * 37.0f }; }

const char* modeNames[] = { "PROGRAM", "MIDI RX CH", "MIDI TX CH", "UTILITY" };

// Seven-segment patterns, bits a..g.
const int digitMasks[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
constexpr int segDash = 0x40, segBlank = 0;

} // namespace

//==============================================================================
PanelLookAndFeel::PanelLookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff2a2a2a));
    setColour (juce::ComboBox::textColourId, setupText);
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff4a4a4a));
    setColour (juce::ComboBox::arrowColourId, ledRed);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff222222));
    setColour (juce::PopupMenu::textColourId, setupText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, ledRed.withAlpha (0.35f));
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff202020));
    setColour (juce::TooltipWindow::textColourId, setupText);
    setColour (juce::TooltipWindow::outlineColourId, ledRed);
    setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xff202020));
    setColour (juce::BubbleComponent::outlineColourId, ledRed);
}

void PanelLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                         float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat();
    const auto c = bounds.getCentre();
    const float outer = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float capR = outer * 0.58f;
    const float alpha = slider.isEnabled() ? 1.0f : 0.3f;

    // Tick scale printed around the knob. The MIX knob has the hardware's scale:
    // a yellow EXT. arc from the start up to OSC1 (4/10 of the travel), then OSC1, 1&2, OSC2.
    const bool mixScale = (bool) slider.getProperties()["mixScale"];
    const auto white = juce::Colours::white.withAlpha (0.85f * alpha);
    const auto yellow = extYellow.withAlpha (alpha);
    for (int i = 0; i <= 10; ++i)
    {
        const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
        const bool major = mixScale ? (i == 0 || i == 4 || i == 6 || i == 10) : (i == 0 || i == 5 || i == 10);
        const float len = major ? 0.2f : 0.12f;
        g.setColour (mixScale && i < 4 ? yellow : white);
        g.drawLine ({ c.getPointOnCircumference (outer * (0.95f - len), a), c.getPointOnCircumference (outer * 0.95f, a) },
                    major ? 1.6f : 1.1f);
    }
    if (mixScale)
    {
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, outer * 0.74f, outer * 0.74f, 0.0f,
                           startAngle, startAngle + 0.4f * (endAngle - startAngle), true);
        g.setColour (yellow);
        g.strokePath (arc, juce::PathStrokeType (2.0f));
    }

    // Black ribbed skirt, flat light-blue cap, cream pointer from the centre to the edge.
    const float skirtR = capR;
    const float blueR = skirtR * 0.78f;
    g.setColour (juce::Colours::black.withAlpha (0.7f * alpha));
    g.fillEllipse (c.x - skirtR + 1.0f, c.y - skirtR + 2.0f, skirtR * 2.0f, skirtR * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2a2a).withAlpha (alpha), c.x - skirtR * 0.5f, c.y - skirtR,
                                             juce::Colour (0xff050505).withAlpha (alpha), c.x + skirtR * 0.5f, c.y + skirtR, false));
    g.fillEllipse (c.x - skirtR, c.y - skirtR, skirtR * 2.0f, skirtR * 2.0f);
    g.setColour (juce::Colour (0xff3a3a3a).withAlpha (alpha));
    for (int i = 0; i < 36; ++i)
    {
        const float a = (float) i * juce::MathConstants<float>::twoPi / 36.0f;
        g.drawLine ({ c.getPointOnCircumference (blueR + 1.0f, a), c.getPointOnCircumference (skirtR - 0.5f, a) }, 0.8f);
    }
    g.setGradientFill (juce::ColourGradient (capBlue.brighter (0.15f).withAlpha (alpha), c.x - blueR * 0.6f, c.y - blueR,
                                             capBlue.darker (0.25f).withAlpha (alpha), c.x + blueR * 0.6f, c.y + blueR, false));
    g.fillEllipse (c.x - blueR, c.y - blueR, blueR * 2.0f, blueR * 2.0f);

    const float angle = startAngle + pos * (endAngle - startAngle);
    g.setColour (juce::Colour (0xfff4f0e0).withAlpha (alpha));
    g.drawLine ({ c.getPointOnCircumference (blueR * 0.15f, angle), c.getPointOnCircumference (blueR * 0.97f, angle) }, 2.6f);
}

void PanelLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const float alpha = b.isEnabled() ? 1.0f : 0.4f;

    if (b.getProperties()["setup"])
    {
        g.setColour (juce::Colour (down ? 0xff141414 : 0xff2e2e2e).brighter (highlighted ? 0.12f : 0.0f).withAlpha (alpha));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (juce::Colour (0xff505050).withAlpha (alpha));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        if (b.getClickingTogglesState())
        {
            const auto led = juce::Rectangle<float> (r.getX() + 7.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
            g.setColour (b.getToggleState() ? ledRed : juce::Colour (0xff3d1512));
            g.fillEllipse (led);
        }
        return;
    }

    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 2.0f);
    g.setColour ((down ? keyGrey.darker (0.3f) : keyGrey.brighter (highlighted ? 0.1f : 0.0f)).withAlpha (alpha));
    g.fillRoundedRectangle (r, 2.0f);
}

void PanelLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const float alpha = b.isEnabled() ? 1.0f : 0.4f;
    if (b.getProperties()["setup"])
    {
        g.setColour (setupText.withAlpha (alpha));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        auto area = b.getLocalBounds();
        if (b.getClickingTogglesState())
            area.removeFromLeft (14);
        g.drawText (b.getButtonText(), area, juce::Justification::centred);
        return;
    }
    g.setColour (keyText.withAlpha (alpha));
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

//==============================================================================
void SlideSwitch::setPosition (int p, bool notify)
{
    p = juce::jlimit (0, positions - 1, p);
    if (p == position)
        return;
    position = p;
    repaint();
    if (notify && onChange)
        onChange (position);
}

int SlideSwitch::positionAt (float x) const
{
    return juce::jlimit (0, positions - 1, (int) (x / (float) getWidth() * (float) positions));
}

void SlideSwitch::mouseDown (const juce::MouseEvent& e) { setPosition (positionAt ((float) e.x), true); }
void SlideSwitch::mouseDrag (const juce::MouseEvent& e) { setPosition (positionAt ((float) e.x), true); }

void SlideSwitch::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0xff050505));
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (juce::Colour (0xffb0b0b0));
    g.drawRoundedRectangle (r, 2.0f, 1.2f);

    const float slot = (r.getWidth() - 4.0f) / (float) positions;
    auto cap = juce::Rectangle<float> (r.getX() + 2.0f + slot * (float) position, r.getY() + 2.0f,
                                       slot, r.getHeight() - 4.0f).reduced (1.0f, 0.0f);
    g.setColour (juce::Colour (0xffe8e8e8));
    g.fillRoundedRectangle (cap, 1.5f);
    g.setColour (juce::Colour (0xff7a7a7a));
    for (float x = cap.getX() + 3.0f; x < cap.getRight() - 2.0f; x += 3.0f)
        g.drawVerticalLine ((int) x, cap.getY() + 2.0f, cap.getBottom() - 2.0f);
}

//==============================================================================
BassstationPanel::BassstationPanel (BassstationProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    auto& state = proc.apvts.state;

    auto centreOf = [] (int section, int index, int count)
    {
        const auto& s = sections[section];
        const float w = (s.x1 - s.x0) / (float) count;
        return juce::Point<float> (s.x0 + w * ((float) index + 0.5f), knobY);
    };

    // Master volume section.
    bindKnob (addKnob ("VOLUME", centreOf (0, 0, 2)), "volume");
    bindKnob (addKnob ("PORTAMENTO", centreOf (0, 1, 2)), "portamento");

    // LFO.
    bindKnob (addKnob ("SPEED", centreOf (2, 0, 2)), "lfoSpeed");
    bindKnob (addKnob ("DELAY", centreOf (2, 1, 2)), "lfoDelay");
    bindSwitch (addSwitch ("SHAPE", { "R'DOM", "TRI", "SAW" }, { 760.0f, switchY }, 54.0f), "lfoShape");

    // Oscillators.
    {
        auto& mix = addKnob ("MIX", centreOf (3, 0, 1));
        bindKnob (mix, "mix");
        mix.scaleLeft = {};
        mix.scaleRight = {};
        mix.slider.getProperties().set ("mixScale", true);
    }
    bindSwitch (addSwitch ("WAVEFORM", { "SAW", "PULSE" }, { 871.0f, switchY }, 40.0f), "osc1Wave");
    {
        auto& detune = addKnob ("DETUNE", centreOf (4, 0, 2));
        bindKnob (detune, "osc2Detune");
        detune.scaleLeft = "-";
        detune.scaleRight = "+";
    }
    {
        auto& semi = addKnob ("SEMITONE", centreOf (4, 1, 2));
        bindKnob (semi, "osc2Semitone");
        semi.scaleRight = "12";
    }
    bindSwitch (addSwitch ("RANGE", { "16'", "8'", "4'", "2'" }, { 965.0f, switchY }, 60.0f), "osc2Range");
    bindSwitch (addSwitch ("WAVEFORM", { "SAW", "PULSE" }, { 1045.0f, switchY }, 40.0f), "osc2Wave");

    // Osc 1-2 mod/sync: three knobs and the PWM source edit the oscillator chosen by OSCILLATOR.
    modEnv = &addKnob ("ENVELOPE", centreOf (5, 0, 3));
    modLfo = &addKnob ("LFO", centreOf (5, 1, 3));
    modPw  = &addKnob ("PULSE WIDTH", centreOf (5, 2, 3));
    for (auto* k : { modEnv, modLfo, modPw })
    {
        k->scaleLeft = "-";
        k->scaleRight = "+";
    }
    bindSwitch (addSwitch ("OSC1-2 SYNC", { "OFF", "ON" }, { centreOf (5, 0, 3).x, switchY }, 40.0f), "sync");
    pwmSource = &addSwitch ("PWM SOURCE", { "ENV 2", "MAN", "LFO" }, { centreOf (5, 2, 3).x, switchY }, 54.0f);

    addAndMakeVisible (oscSwitch);
    oscSwitch.setPosition ((int) state.getProperty (StateIDs::oscSelect, 0), false);
    oscSwitch.setTooltip ("OSCILLATOR: which oscillator the ENVELOPE, LFO, PULSE WIDTH knobs and PWM SOURCE edit");
    oscSwitch.onChange = [this] (int pos) { proc.apvts.state.setProperty (StateIDs::oscSelect, pos, nullptr); rebindShared(); };

    // Filter.
    bindKnob (addKnob ("FREQUENCY", centreOf (6, 0, 3)), "filterFreq");
    bindKnob (addKnob ("RESONANCE", centreOf (6, 1, 3)), "filterRes");
    {
        auto& depth = addKnob ("MOD DEPTH", centreOf (6, 2, 3));
        bindKnob (depth, "filterMod");
        depth.scaleLeft = "-";
        depth.scaleRight = "+";
    }
    bindSwitch (addSwitch ("CUT-OFF", { "12dB", "24dB" }, { centreOf (6, 0, 3).x, switchY }, 40.0f), "filterSlope");
    bindSwitch (addSwitch ("MOD SOURCE", { "LFO", "ENV 2" }, { centreOf (6, 2, 3).x, switchY }, 40.0f), "filterModSrc");

    // Envelopes: the ENVELOPE switch picks envelope 1, 2 or both.
    const char* envLabels[5] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "VELOCITY" };
    for (int i = 0; i < 5; ++i)
    {
        envKnobs[i] = &addKnob (envLabels[i], centreOf (7, i, 5));
        envKnobs[i]->stripWidth = 60.0f;
        envKnobs[i]->slider.onValueChange = [this, i]
        {
            // 1&2: both envelopes follow the knob.
            if ((int) proc.apvts.state.getProperty (StateIDs::envSelect, 0) != 2)
                return;
            const char* suffix[5] = { "Attack", "Decay", "Sustain", "Release", "Velocity" };
            if (auto* p2 = proc.apvts.getParameter ("env2" + juce::String (suffix[i])))
            {
                const float v = p2->convertTo0to1 ((float) envKnobs[i]->slider.getValue());
                if (! juce::approximatelyEqual (p2->getValue(), v))
                    p2->setValueNotifyingHost (v);
            }
        };
    }
    addAndMakeVisible (envSwitch);
    envSwitch.setPosition ((int) state.getProperty (StateIDs::envSelect, 0), false);
    envSwitch.setTooltip ("ENVELOPE: knobs edit envelope 1 (amplitude), 2 (modulation) or both");
    envSwitch.onChange = [this] (int pos) { proc.apvts.state.setProperty (StateIDs::envSelect, pos, nullptr); rebindShared(); };
    bindSwitch (addSwitch ("TRIGGERING", { "AUTOGLIDE", "SINGLE", "MULTI" }, { 1718.0f, switchY }, 84.0f), "trigger");

    // Data entry keypad.
    for (int k = 0; k < 12; ++k)
    {
        addAndMakeVisible (keys[k]);
        keys[k].setButtonText (keyCaps[k]);
        keys[k].onClick = [this, k] { keypadPressed (k); };
        keys[k].setTooltip (keyLabels[k]);
    }

    addAndMakeVisible (auditionButton);
    auditionButton.setButtonText (juce::String::fromUTF8 ("\xe2\x99\xaa"));
    auditionButton.setTooltip ("Audition: plays a C on the BassStation");
    auditionButton.onClick = [this] { proc.requestAudition(); };

    addAndMakeVisible (modeButton);
    modeButton.setButtonText ("SELECT");
    modeButton.setTooltip ("Mode: program, MIDI receive channel, MIDI transmit channel, utility (keys 1-7)");
    modeButton.onClick = [this] { mode = (mode + 1) % numModes; firstDigit = -1; repaint(); };

    // MIDI setup strip.
    for (auto* box : { &outBox, &inBox, &rxBox, &txBox })
        addAndMakeVisible (*box);
    for (int ch = 1; ch <= 16; ++ch)
    {
        rxBox.addItem (juce::String (ch), ch);
        txBox.addItem (juce::String (ch), ch);
    }
    rxBox.setSelectedId (proc.getRxChannel(), juce::dontSendNotification);
    txBox.setSelectedId (proc.getTxChannel(), juce::dontSendNotification);
    rxBox.onChange = [this] { proc.setRxChannel (rxBox.getSelectedId()); repaint(); };
    txBox.onChange = [this] { proc.setTxChannel (txBox.getSelectedId()); repaint(); };
    rxBox.setTooltip ("Channel the BassStation receives on (MIDI RX CH on the unit)");
    txBox.setTooltip ("Channel the BassStation transmits on (MIDI TX CH on the unit)");

    outBox.onChange = [this]
    {
        const int i = outBox.getSelectedId() - 2;
        if (outBox.getSelectedId() == 1 || juce::isPositiveAndBelow (i, outIds.size()))
            proc.setOutputPort (outBox.getSelectedId() == 1 ? juce::String() : outIds[i]);
        repaint();
    };
    inBox.onChange = [this]
    {
        const int i = inBox.getSelectedId() - 2;
        if (inBox.getSelectedId() == 1 || juce::isPositiveAndBelow (i, inIds.size()))
            proc.setInputPort (inBox.getSelectedId() == 1 ? juce::String() : inIds[i]);
        repaint();
    };
    refreshPortLists();

    for (auto* b : { &programsButton, &sendButton, &recallButton, &loadButton, &saveDumpButton, &clockButton })
    {
        addAndMakeVisible (*b);
        b->getProperties().set ("setup", true);
    }
    programsButton.setButtonText ("PROGRAMS");
    programsButton.setTooltip ("The unit's 100 programs: choose one, or rename a user program (40-99)");
    programsButton.onClick = [this] { showProgramList(); };

    sendButton.setButtonText ("SEND TO UNIT");
    sendButton.setTooltip ("Sends program change, the whole sound as a SysEx dump (keep WRITE on PROTECT) and every controller");
    sendButton.onClick = [this] { proc.requestSendAll(); };

    clockButton.setButtonText ("MIDI CLOCK OUT");
    clockButton.setClickingTogglesState (true);
    clockButton.setToggleState ((bool) state.getProperty (StateIDs::clockOut, false), juce::dontSendNotification);
    clockButton.setTooltip ("While the host plays, send MIDI clock at the project tempo (24 per quarter, Start/Stop) so the LFO "
                            "can sync. Set the LFO clock rate with UTILITY key 7 (LF, ticks per LFO cycle: 24 = 1/4).");
    clockButton.onClick = [this] { proc.apvts.state.setProperty (StateIDs::clockOut, clockButton.getToggleState(), nullptr); };

    recallButton.setButtonText ("RECALL ON LOAD");
    recallButton.setClickingTogglesState (true);
    recallButton.setToggleState ((bool) state.getProperty (StateIDs::recallOnLoad, true), juce::dontSendNotification);
    recallButton.setTooltip ("When the project opens, send the stored sound to the BassStation (total recall)");
    recallButton.onClick = [this] { proc.apvts.state.setProperty (StateIDs::recallOnLoad, recallButton.getToggleState(), nullptr); };

    loadButton.setButtonText ("LOAD .SYX");
    loadButton.setTooltip ("Loads a single-program dump (.syx) into the editor and sends it to the BassStation's edit buffer");
    loadButton.onClick = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser> ("Load BassStation dump",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.syx");
        fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      const auto file = fc.getResult();
                                      juce::MemoryBlock data;
                                      if (file == juce::File() || ! file.loadFileAsData (data))
                                          return;
                                      status = proc.loadDumpFile (data) ? "Loaded " + file.getFileName()
                                                                        : "No single-program dump in " + file.getFileName();
                                      repaint();
                                  });
    };

    saveDumpButton.setButtonText ("SAVE DUMP .SYX");
    saveDumpButton.setTooltip ("Saves the dumps received from the BassStation (MODE > SAVE, Sr or Ar, +) to a .syx file; "
                               "with none received, saves the editor's sound as a single-program dump");
    saveDumpButton.onClick = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser> ("Save BassStation dump",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("basstation-dump.syx"), "*.syx");
        fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      const auto file = fc.getResult();
                                      if (file == juce::File())
                                          return;
                                      auto data = proc.takeReceivedSysex();
                                      if (data.isEmpty())
                                          data = proc.currentDumpMessage();
                                      file.replaceWithData (data.getData(), data.getSize());
                                      status = "Saved " + file.getFileName();
                                      repaint();
                                  });
    };

    rebindShared();
    startTimerHz (20);
}

BassstationPanel::~BassstationPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

BassstationPanel::Knob& BassstationPanel::addKnob (const juce::String& label, juce::Point<float> centre)
{
    auto k = std::make_unique<Knob>();
    k->label = label;
    k->centre = centre;
    addAndMakeVisible (k->slider);
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k->slider.setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    k->slider.setPopupDisplayEnabled (true, true, this);
    knobs.push_back (std::move (k));
    return *knobs.back();
}

BassstationPanel::Switch& BassstationPanel::addSwitch (const juce::String& label, const juce::StringArray& names,
                                                       juce::Point<float> centre, float width)
{
    auto s = std::make_unique<Switch>();
    s->label = label;
    s->positionNames = names;
    s->centre = centre;
    s->width = width;
    s->sw = std::make_unique<SlideSwitch> (names.size());
    addAndMakeVisible (*s->sw);
    switches.push_back (std::move (s));
    return *switches.back();
}

void BassstationPanel::bindKnob (Knob& k, const char* paramId)
{
    k.attachment.reset();
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k.slider);
    const int index = bs::findParam (paramId);
    if (index < 0)
        return;
    const auto& p = bs::params[index];
    k.slider.setDoubleClickReturnValue (true, (double) p.defaultValue);
    k.slider.setTooltip (juce::String (p.name) + transportText (paramId, p.cc));
}

void BassstationPanel::bindSwitch (Switch& s, const char* paramId)
{
    auto* param = proc.apvts.getParameter (paramId);
    if (param == nullptr)
        return;
    auto* sw = s.sw.get();
    s.attachment = std::make_unique<juce::ParameterAttachment> (*param, [sw, param] (float v)
    {
        sw->setPosition (juce::roundToInt (param->convertTo0to1 (v) * (float) (sw->getNumPositions() - 1)), false);
    });
    auto* attachment = s.attachment.get();
    sw->onChange = [attachment, param, sw] (int pos)
    {
        attachment->setValueAsCompleteGesture (param->convertFrom0to1 ((float) pos / (float) (sw->getNumPositions() - 1)));
    };
    s.attachment->sendInitialUpdate();
    sw->setTooltip (param->getName (64) + transportText (paramId, -1));
}

void BassstationPanel::rebindShared()
{
    const juce::String osc = (int) proc.apvts.state.getProperty (StateIDs::oscSelect, 0) == 0 ? "osc1" : "osc2";
    bindKnob (*modEnv, (osc + "EnvMod").toRawUTF8());
    bindKnob (*modLfo, (osc + "LfoMod").toRawUTF8());
    bindKnob (*modPw, (osc + "Pw").toRawUTF8());
    bindSwitch (*pwmSource, (osc + "PwmSrc").toRawUTF8());

    const int env = (int) proc.apvts.state.getProperty (StateIDs::envSelect, 0);
    const juce::String prefix = env == 1 ? "env2" : "env1";
    const char* suffix[5] = { "Attack", "Decay", "Sustain", "Release", "Velocity" };
    for (int i = 0; i < 5; ++i)
        bindKnob (*envKnobs[i], (prefix + suffix[i]).toRawUTF8());
    repaint();
}

//==============================================================================
// Data entry

juce::RangedAudioParameter* BassstationPanel::utilityParam() const
{
    const char* id = utilityAlt && bs::keypadAltParams[utilityKey] != nullptr ? bs::keypadAltParams[utilityKey]
                                                                              : bs::keypadParams[utilityKey];
    return id != nullptr ? proc.apvts.getParameter (id) : nullptr;
}

int BassstationPanel::modeValue() const
{
    switch (mode)
    {
        case modeProgram: return juce::roundToInt (proc.apvts.getRawParameterValue (ParamIDs::program)->load());
        case modeRx:      return proc.getRxChannel();
        case modeTx:      return proc.getTxChannel();
        default: break;
    }
    if (auto* p = utilityParam())
        return juce::roundToInt (p->convertFrom0to1 (p->getValue()));
    return -100;
}

void BassstationPanel::setModeValue (int v)
{
    if (mode == modeProgram)
    {
        proc.setCurrentProgram (juce::jlimit (0, bs::numPrograms - 1, v));
    }
    else if (mode == modeRx)
    {
        proc.setRxChannel (v);
        rxBox.setSelectedId (proc.getRxChannel(), juce::dontSendNotification);
    }
    else if (mode == modeTx)
    {
        proc.setTxChannel (v);
        txBox.setSelectedId (proc.getTxChannel(), juce::dontSendNotification);
    }
    else if (auto* p = utilityParam())
    {
        const auto range = p->getNormalisableRange();
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (range.start, range.end, (float) v)));
        p->endChangeGesture();
    }
    repaint();
}

void BassstationPanel::keypadPressed (int key)
{
    if (key == 10 || key == 11)
    {
        firstDigit = -1;
        if (const int v = modeValue(); v > -100)
            setModeValue (v + (key == 11 ? 1 : -1));
        return;
    }

    if (mode == modeUtility)
    {
        // Keys pick the function; a second press of 4-6 switches aftertouch/breath, as on the unit.
        utilityAlt = (key == utilityKey) && bs::keypadAltParams[key] != nullptr ? ! utilityAlt : false;
        utilityKey = key;
        repaint();
        return;
    }

    // Two-digit entry, as on the unit.
    if (firstDigit < 0)
    {
        firstDigit = key;
        repaint();
        return;
    }
    const int v = firstDigit * 10 + key;
    firstDigit = -1;
    if (mode == modeProgram)
        setModeValue (v);
    else if (v >= 1 && v <= 16)
        setModeValue (v);
    repaint();
}

//==============================================================================

void BassstationPanel::refreshPortLists()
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

void BassstationPanel::showProgramList()
{
    const int current = proc.getCurrentProgram();
    juce::PopupMenu menu, factory, user;
    for (int p = 0; p < bs::numPrograms; ++p)
        (p < bs::numFactoryPrograms ? factory : user).addItem (p + 1, juce::String (p).paddedLeft ('0', 2) + "   " + proc.getProgramName (p),
                                                              true, p == current);
    menu.addSubMenu ("Factory 00-39", factory);
    menu.addSubMenu ("User 40-99", user);
    menu.addSeparator();
    menu.addItem (1000, "Rename program " + juce::String (current).paddedLeft ('0', 2) + "...", current >= bs::numFactoryPrograms);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&programsButton),
                        [this, current] (int result)
                        {
                            if (result == 1000)
                                renameProgram (current);
                            else if (result >= 1 && result <= bs::numPrograms)
                                proc.setCurrentProgram (result - 1);
                            repaint();
                        });
}

void BassstationPanel::renameProgram (int program)
{
    renameWindow = std::make_unique<juce::AlertWindow> ("Rename program " + juce::String (program).paddedLeft ('0', 2),
                                                        "Name shown in the editor (the unit has no program names).",
                                                        juce::MessageBoxIconType::NoIcon, this);
    renameWindow->addTextEditor ("name", proc.getProgramName (program));
    renameWindow->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    renameWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    renameWindow->enterModalState (true, juce::ModalCallbackFunction::create ([this, program] (int result)
    {
        if (result == 1 && renameWindow != nullptr)
            proc.changeProgramName (program, renameWindow->getTextEditorContents ("name"));
        renameWindow.reset();
        repaint();
    }), false);
}

void BassstationPanel::timerCallback()
{
    if (proc.midiInActivity.exchange (false)) inLedHold = 3;

    // LFO SPEED LED: blinks at an approximation of the unit's LFO rate (about 0.05 Hz to 35 Hz).
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const double dt = lastTickMs > 0.0 ? juce::jmin (0.2, (now - lastTickMs) * 0.001) : 0.0;
        lastTickMs = now;
        const double speed = proc.apvts.getRawParameterValue ("lfoSpeed")->load() / 127.0;
        lfoPhase = std::fmod (lfoPhase + dt * 0.05 * std::pow (2.0, speed * 9.5), 1.0);
    }

    // A knob turned on the unit edits the envelope its ENVELOPE switch selects: show that one
    // (in 1&2 the panel already edits both).
    if (const int env = proc.lastIncomingEnvelope.exchange (0); env != 0)
    {
        const int sel = (int) proc.apvts.state.getProperty (StateIDs::envSelect, 0);
        if (sel != 2 && sel != env - 1)
        {
            proc.apvts.state.setProperty (StateIDs::envSelect, env - 1, nullptr);
            envSwitch.setPosition (env - 1, false);
            rebindShared();
        }
    }
    if (proc.midiOutActivity.exchange (false)) outLedHold = 3;
    if (inLedHold > 0) --inLedHold;
    if (outLedHold > 0) --outLedHold;

    if (--portRefreshCountdown <= 0)
    {
        portRefreshCountdown = 40;
        if (! outBox.isPopupActive() && ! inBox.isPopupActive()
            && (juce::MidiOutput::getAvailableDevices().size() != outIds.size()
                || juce::MidiInput::getAvailableDevices().size() != inIds.size()))
            refreshPortLists();
    }

    rxBox.setSelectedId (proc.getRxChannel(), juce::dontSendNotification);
    txBox.setSelectedId (proc.getTxChannel(), juce::dontSendNotification);
    repaint();
}

//==============================================================================
// Painting

void BassstationPanel::drawStrip (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text) const
{
    g.setColour (stripGrey);
    g.fillRect (r);
    g.setColour (stripText);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText (text, r, juce::Justification::centred);
}

void BassstationPanel::drawLabel (juce::Graphics& g, juce::Point<float> c, const juce::String& text, float size,
                                  juce::Colour colour, float width) const
{
    g.setColour (colour);
    g.setFont (juce::FontOptions (size, juce::Font::bold));
    g.drawFittedText (text, juce::Rectangle<float> (c.x - width * 0.5f, c.y - size, width, size * 2.0f).toNearestInt(),
                      juce::Justification::centred, 2);
}

void BassstationPanel::drawLed (juce::Graphics& g, juce::Point<float> c, bool on) const
{
    g.setColour (on ? ledRed : juce::Colour (0xff3d1512));
    g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
    if (on)
    {
        g.setColour (ledRed.withAlpha (0.25f));
        g.fillEllipse (c.x - 7.0f, c.y - 7.0f, 14.0f, 14.0f);
    }
}

void BassstationPanel::drawSevenSegment (juce::Graphics& g, juce::Rectangle<float> r, int mask) const
{
    const float w = r.getWidth(), h = r.getHeight(), t = w * 0.16f;
    const float x = r.getX(), y = r.getY(), sk = w * 0.12f;
    auto seg = [&] (int bit, juce::Line<float> line)
    {
        g.setColour ((mask >> bit) & 1 ? segOn : segOff);
        juce::Path p;
        p.startNewSubPath (line.getStart());
        p.lineTo (line.getEnd());
        g.strokePath (p, juce::PathStrokeType (t, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    };
    auto pt = [&] (float fx, float fy) { return juce::Point<float> (x + fx * w + (1.0f - fy) * sk, y + fy * h); };
    seg (0, { pt (0.15f, 0.0f), pt (0.85f, 0.0f) });
    seg (1, { pt (0.9f, 0.06f), pt (0.9f, 0.46f) });
    seg (2, { pt (0.9f, 0.54f), pt (0.9f, 0.94f) });
    seg (3, { pt (0.15f, 1.0f), pt (0.85f, 1.0f) });
    seg (4, { pt (0.1f, 0.54f), pt (0.1f, 0.94f) });
    seg (5, { pt (0.1f, 0.06f), pt (0.1f, 0.46f) });
    seg (6, { pt (0.15f, 0.5f), pt (0.85f, 0.5f) });
}

void BassstationPanel::paint (juce::Graphics& g)
{
    const float W = (float) designWidth, H = (float) panelHeight;

    // Rack ears and panel.
    g.setColour (earBlack);
    g.fillRect (0.0f, 0.0f, W, H);
    g.setColour (panelBlack);
    g.fillRect (60.0f, 0.0f, W - 120.0f, H);
    g.setColour (juce::Colour (0xff2a2a2a));
    for (float ex : { 30.0f, W - 30.0f })
        for (float ey : { 40.0f, H - 40.0f })
            g.fillRoundedRectangle (ex - 16.0f, ey - 8.0f, 32.0f, 16.0f, 8.0f);

    // Section frames, label strips and section titles.
    for (const auto& s : sections)
    {
        g.setColour (juce::Colour (0xff6a6a6a));
        g.drawRect (juce::Rectangle<float> (s.x0, 10.0f, s.x1 - s.x0, H - 20.0f), 1.2f);
        if (juce::String (s.title).isNotEmpty() && juce::String (s.title) != "DATA ENTRY")
            drawLabel (g, { (s.x0 + s.x1) * 0.5f, stripY + stripH + 9.0f }, s.title, 11.0f, accent, s.x1 - s.x0);
    }

    for (const auto& k : knobs)
        if (k->centre.y > 0.0f)
        {
            const float sw = k->stripWidth;
            drawStrip (g, { k->centre.x - sw * 0.5f, stripY, sw, stripH }, k->label);
            g.setColour (juce::Colours::white.withAlpha (0.7f));
            g.setFont (juce::FontOptions (8.0f));
            g.drawText (k->scaleLeft, juce::Rectangle<float> (k->centre.x - sw * 0.5f, stripY - 12.0f, 24.0f, 10.0f), juce::Justification::left);
            g.drawText (k->scaleRight, juce::Rectangle<float> (k->centre.x + sw * 0.5f - 24.0f, stripY - 12.0f, 24.0f, 10.0f), juce::Justification::right);

            // MIX legends at their tick positions, as on the unit.
            if ((bool) k->slider.getProperties()["mixScale"])
            {
                const juce::Point<float> kc (k->centre.x, k->centre.y - 4.0f);
                const float r = knobSize * 0.5f + 9.0f;
                auto legend = [&] (float pos, const juce::String& text, juce::Colour colour)
                {
                    const float a = juce::degreesToRadians (-135.0f + pos * 270.0f);
                    drawLabel (g, kc.getPointOnCircumference (r, a), text, 7.0f, colour, 30.0f);
                };
                legend (0.0f, "EXT.", extYellow);
                legend (0.4f, "OSC1", juce::Colours::white.withAlpha (0.85f));
                legend (0.6f, "1&2", juce::Colours::white.withAlpha (0.85f));
                legend (1.0f, "OSC2", juce::Colours::white.withAlpha (0.85f));
            }
        }

    auto switchLabels = [&] (juce::Point<float> c, float width, const juce::StringArray& names, const juce::String& label)
    {
        const float slot = width / (float) names.size();
        for (int i = 0; i < names.size(); ++i)
            drawLabel (g, { c.x - width * 0.5f + slot * ((float) i + 0.5f), c.y + switchH * 0.5f + 7.0f }, names[i], 7.0f,
                       juce::Colours::white.withAlpha (0.85f), slot + 10.0f);
        drawLabel (g, { c.x, bottomStripY }, label, 9.0f, juce::Colours::white, width + 50.0f);
    };
    for (const auto& s : switches)
        switchLabels (s->centre, s->width, s->positionNames, s->label);
    switchLabels ({ sections[5].x0 + (sections[5].x1 - sections[5].x0) * 0.5f, switchY }, 40.0f, { "1", "2" }, "OSCILLATOR");
    switchLabels ({ 1640.0f, switchY }, 54.0f, { "1", "2", "1&2" }, "ENVELOPE");

    // LFO speed LED.
    drawLed (g, { 670.0f, switchY }, lfoPhase < 0.5);
    drawLabel (g, { 670.0f, switchY + 16.0f }, "SPEED", 7.0f);

    // Master section: write switch reminder (hardware only).
    drawLabel (g, { 180.0f, 112.0f }, "WRITE: keep on PROTECT", 9.0f, juce::Colours::white.withAlpha (0.8f), 200.0f);
    drawLabel (g, { 180.0f, 126.0f }, "an \"All\" dump overwrites anyway", 8.0f, juce::Colours::white.withAlpha (0.55f), 200.0f);

    // Keypad labels.
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 3; ++col)
        {
            const int k = keyGrid[row][col];
            const auto c = keyCentre (row, col);
            drawLabel (g, { c.x, c.y + 15.0f }, keyLabels[k], 6.5f, juce::Colours::white.withAlpha (0.85f), 54.0f);
        }

    // Display: two digits, then mode LEDs.
    const auto display = juce::Rectangle<float> (488.0f, 18.0f, 92.0f, 70.0f);
    g.setColour (juce::Colour (0xff1a0303));
    g.fillRoundedRectangle (display, 3.0f);
    g.setColour (juce::Colour (0xff3a3a3a));
    g.drawRoundedRectangle (display, 3.0f, 1.0f);
    drawLabel (g, { display.getCentreX(), display.getY() + 9.0f }, "BASSSTATION", 8.0f, juce::Colours::white.withAlpha (0.8f), 90.0f);

    int left = segBlank, right = segBlank;
    if (firstDigit >= 0)
        left = digitMasks[firstDigit];
    else if (const int v = modeValue(); v > -100)
    {
        if (v < 0) { left = segDash; right = digitMasks[juce::jmin (9, -v)]; }
        else       { left = digitMasks[(v / 10) % 10]; right = digitMasks[v % 10]; }
    }
    else
        left = right = segDash;
    drawSevenSegment (g, { display.getX() + 14.0f, display.getY() + 22.0f, 26.0f, 38.0f }, left);
    drawSevenSegment (g, { display.getX() + 48.0f, display.getY() + 22.0f, 26.0f, 38.0f }, right);

    for (int m = 0; m < numModes; ++m)
    {
        const juce::Point<float> c (592.0f, 26.0f + (float) m * 15.0f);
        drawLed (g, c, m == mode);
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.setFont (juce::FontOptions (7.0f, juce::Font::bold));
        g.drawText (modeNames[m], juce::Rectangle<float> (c.x + 6.0f, c.y - 5.0f, 44.0f, 10.0f), juce::Justification::left);
    }

    // In utility mode, the function code (as the unit alternates it with the value) and its name.
    if (mode == modeUtility)
    {
        const char* code = utilityAlt && bs::keypadAltCodes[utilityKey][0] != 0 ? bs::keypadAltCodes[utilityKey]
                                                                                 : bs::keypadCodes[utilityKey];
        juce::String text = code;
        if (auto* p = utilityParam())
            text << "  " << p->getName (40);
        else
            text << "  global: set it on the unit";
        drawLabel (g, { display.getCentreX(), display.getBottom() + 10.0f }, text, 8.0f, ledRed, 150.0f);
    }
    else
        drawLabel (g, { display.getCentreX(), display.getBottom() + 10.0f },
                   mode == modeProgram ? proc.getProgramName (proc.getCurrentProgram()) : juce::String (modeNames[mode]),
                   8.0f, ledRed, 150.0f);

    drawLabel (g, { 520.0f, 150.0f }, "AUDITION", 7.0f);
    drawLabel (g, { 590.0f, 150.0f }, "MODE", 7.0f);

    // Name plate.
    g.setColour (juce::Colours::white.withAlpha (0.9f));
    g.setFont (juce::FontOptions (16.0f, juce::Font::italic | juce::Font::bold));
    g.drawText ("BassStation Rack", juce::Rectangle<float> (1770.0f, 110.0f, 156.0f, 20.0f), juce::Justification::centredRight);
    drawStrip (g, { 1770.0f, 134.0f, 156.0f, 11.0f }, "ANALOGUE SYNTHESIZER MODULE");

    // MIDI setup strip.
    const float sy = H;
    g.setColour (juce::Colour (0xff1c1c1c));
    g.fillRect (0.0f, sy, W, (float) stripHeight);
    g.setColour (setupText);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("MIDI OUT", juce::Rectangle<float> (70.0f, sy, 60.0f, (float) stripHeight), juce::Justification::centredLeft);
    g.drawText ("MIDI IN", juce::Rectangle<float> (380.0f, sy, 60.0f, (float) stripHeight), juce::Justification::centredLeft);
    g.drawText ("RX CH", juce::Rectangle<float> (690.0f, sy, 50.0f, (float) stripHeight), juce::Justification::centredLeft);
    g.drawText ("TX CH", juce::Rectangle<float> (800.0f, sy, 50.0f, (float) stripHeight), juce::Justification::centredLeft);
    drawLed (g, { 365.0f, sy + 22.0f }, outLedHold > 0);
    drawLed (g, { 672.0f, sy + 22.0f }, inLedHold > 0);

    juce::String info = status;
    if (info.isEmpty())
        info = proc.dumpsApplied.load() > 0 ? "Sound read from the unit (" + juce::String (proc.dumpsApplied.load()) + " dump"
                                                   + (proc.dumpsApplied.load() > 1 ? "s" : "") + ")"
                                            : "Read the unit's sound: MODE > SAVE, Sr, +   (keep WRITE on PROTECT)";
    g.setColour (setupText);
    if (proc.unitProgramUnknown.load() && status.isEmpty())
    {
        info = "Unit's sound not read yet: SAVE, Sr, + on the unit";
        g.setColour (juce::Colour (0xffffb040));
    }
    g.setFont (juce::FontOptions (10.5f));
    g.drawText (info, juce::Rectangle<float> (1610.0f, sy, 330.0f, (float) stripHeight), juce::Justification::centredRight);
}

void BassstationPanel::resized()
{
    const int ks = juce::roundToInt (knobSize);
    for (const auto& k : knobs)
        k->slider.setBounds (juce::roundToInt (k->centre.x) - ks / 2, juce::roundToInt (k->centre.y) - ks / 2 - 4, ks, ks);
    for (const auto& s : switches)
        s->sw->setBounds (juce::Rectangle<float> (s->centre.x - s->width * 0.5f, s->centre.y - switchH * 0.5f, s->width, switchH).toNearestInt());
    oscSwitch.setBounds (juce::Rectangle<float> ((sections[5].x0 + sections[5].x1) * 0.5f - 20.0f, switchY - switchH * 0.5f, 40.0f, switchH).toNearestInt());
    envSwitch.setBounds (juce::Rectangle<float> (1640.0f - 27.0f, switchY - switchH * 0.5f, 54.0f, switchH).toNearestInt());

    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 3; ++col)
        {
            const auto c = keyCentre (row, col);
            keys[keyGrid[row][col]].setBounds (juce::roundToInt (c.x) - 18, juce::roundToInt (c.y) - 10, 36, 16);
        }
    auditionButton.setBounds (500, 124, 40, 18);
    modeButton.setBounds (570, 124, 40, 18);

    const int sy = panelHeight + 9, h = stripHeight - 18;
    outBox.setBounds (134, sy, 220, h);
    inBox.setBounds (440, sy, 220, h);
    rxBox.setBounds (738, sy, 56, h);
    txBox.setBounds (848, sy, 56, h);
    programsButton.setBounds (930, sy, 110, h);
    sendButton.setBounds (1050, sy, 130, h);
    recallButton.setBounds (1190, sy, 150, h);
    clockButton.setBounds (110, 140, 140, 20);
    loadButton.setBounds (1350, sy, 100, h);
    saveDumpButton.setBounds (1460, sy, 140, h);
}

//==============================================================================
BassstationEditor::BassstationEditor (BassstationProcessor& p)
    : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, BassstationPanel::designWidth, BassstationPanel::designHeight);

    const double aspect = (double) BassstationPanel::designWidth / BassstationPanel::designHeight;
    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (aspect);
        c->setSizeLimits (1000, (int) (1000 / aspect), 2600, (int) (2600 / aspect));
    }
    setSize (1600, juce::roundToInt (1600 / aspect));
}

void BassstationEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff111111));
}

void BassstationEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) BassstationPanel::designWidth));
}
