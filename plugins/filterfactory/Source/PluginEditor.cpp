#include "PluginEditor.h"

namespace
{
// Colours sampled from photos of the unit (Sound On Sound review, 1999).
const juce::Colour panelGreen (0xff2c4436);
const juce::Colour sectionTop (0xff3b5a46);
const juce::Colour sectionBottom (0xff2e4838);
const juce::Colour globalTop (0xff2d4636);
const juce::Colour globalBottom (0xff24392c);
const juce::Colour khaki (0xff9a9a4a);          // section outlines
const juce::Colour railLight (0xffe2e6e3);
const juce::Colour railDark (0xffb9bfbb);
const juce::Colour ledYellow (0xffe8e03a);
const juce::Colour ledGreen (0xff8cff3c);
const juce::Colour ledRed (0xffff3030);
const juce::Colour ledOff (0xff1d2a20);
const juce::Colour ringRed (0xffe0262b);
const juce::Colour strapOrange (0xfff39a1e);
const juce::Colour setupText (0xffd8d8d0);

constexpr float x0 = 30.0f;     // left edge of the first section
constexpr float railH = 26.0f;
constexpr float secY = railH + 14.0f, secH = 272.0f;
constexpr float oy = secY + 2.0f;

struct Section { float x, w; const char* title; bool global; };
const Section sections[] = {
    { x0,          290.0f, "BUZZ",          false },
    { x0 + 300.0f, 410.0f, "STEREO FILTER", false },
    { x0 + 720.0f, 470.0f, "LFO",           false },
    { x0 + 1200.0f, 300.0f, "",             true },
};

// Design point inside a section (the mockup's coordinates).
juce::Point<float> at (int section, float x, float y) { return { sections[section].x + 2.0f + x, oy + y }; }

constexpr float startAngle = -0.75f * juce::MathConstants<float>::pi;
constexpr float endAngle = 0.75f * juce::MathConstants<float>::pi;
} // namespace

//==============================================================================
PanelLookAndFeel::PanelLookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff23262a));
    setColour (juce::ComboBox::textColourId, setupText);
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff4a4d50));
    setColour (juce::ComboBox::arrowColourId, ledYellow);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1e2420));
    setColour (juce::PopupMenu::textColourId, setupText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, panelGreen.brighter (0.3f));
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff1e2420));
    setColour (juce::TooltipWindow::textColourId, setupText);
    setColour (juce::TooltipWindow::outlineColourId, khaki);
    setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xff1e2420));
    setColour (juce::BubbleComponent::outlineColourId, khaki);
}

// White knob: light knurled skirt, smooth white cap, black pointer line.
void PanelLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                         float start, float end, juce::Slider&)
{
    const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float r = juce::jmin ((float) w, (float) h) * 0.5f - 1.0f;

    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (c.x - r, c.y - r + 3.0f, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colour (0xffdfe3e0));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colour (0xffb8bcb9));
    for (int i = 0; i < 48; ++i)
    {
        const float a = (float) i * juce::MathConstants<float>::twoPi / 48.0f;
        g.drawLine ({ c.getPointOnCircumference (r - 2.0f, a), c.getPointOnCircumference (r - 6.0f, a) }, 1.2f);
    }
    const float capR = r - 7.0f;
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.x - capR * 0.4f, c.y - capR * 0.6f,
                                             juce::Colour (0xffa9aeab), c.x + capR * 0.6f, c.y + capR, true));
    g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);

    const float angle = start + pos * (end - start);
    g.setColour (juce::Colour (0xff111111));
    g.drawLine ({ c.getPointOnCircumference (4.0f, angle), c.getPointOnCircumference (capR - 2.0f, angle) }, 4.0f);
}

void PanelLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (down ? 0xff151817 : 0xff2a2e2c).brighter (highlighted ? 0.12f : 0.0f));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colour (0xff505550));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    if (b.getClickingTogglesState())
    {
        const auto led = juce::Rectangle<float> (r.getX() + 7.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
        g.setColour (b.getToggleState() ? ledYellow : ledOff);
        g.fillEllipse (led);
    }
}

void PanelLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour (setupText);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    auto area = b.getLocalBounds();
    if (b.getClickingTogglesState())
        area.removeFromLeft (14);
    g.drawText (b.getButtonText(), area, juce::Justification::centred);
}

//==============================================================================
void PanelButton::paint (juce::Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    if (style == Style::small)
    {
        const float r = 17.0f;
        if (lit)
        {
            g.setColour (ledRed.withAlpha (0.35f));
            g.fillEllipse (c.x - r - 9.0f, c.y - r - 9.0f, (r + 9.0f) * 2.0f, (r + 9.0f) * 2.0f);
        }
        g.setColour (lit ? ringRed : juce::Colour (0xff3a3c3c));
        g.fillEllipse (c.x - r - 4.0f, c.y - r - 4.0f, (r + 4.0f) * 2.0f, (r + 4.0f) * 2.0f);
        g.setColour (juce::Colour (0xff111111));
        g.drawEllipse (c.x - r - 4.5f, c.y - r - 4.5f, (r + 4.5f) * 2.0f, (r + 4.5f) * 2.0f, 1.0f);
        const float k = down ? r - 1.0f : r;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff9a9d9f), c.x - k * 0.3f, c.y - k * 0.4f,
                                                 juce::Colour (0xff2a2c2d), c.x + k, c.y + k, true));
        g.fillEllipse (c.x - k, c.y - k, k * 2.0f, k * 2.0f);
        return;
    }

    const float r = 31.0f;
    if (style == Style::tap)
    {
        g.setColour (ledYellow.withAlpha (lit ? 0.6f : 0.25f));
        g.fillEllipse (c.x - r - 16.0f, c.y - r - 16.0f, (r + 16.0f) * 2.0f, (r + 16.0f) * 2.0f);
    }
    g.setColour (style == Style::tap ? ledYellow.withMultipliedBrightness (lit ? 1.0f : 0.8f) : juce::Colour (0xff888888));
    g.fillEllipse (c.x - r - 9.0f, c.y - r - 9.0f, (r + 9.0f) * 2.0f, (r + 9.0f) * 2.0f);
    g.setColour (juce::Colour (0xff1e2a22));
    g.fillEllipse (c.x - r - 6.0f, c.y - r - 6.0f, (r + 6.0f) * 2.0f, (r + 6.0f) * 2.0f);
    const float k = down ? r - 2.0f : r;
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, c.x - k * 0.1f, c.y - k * 0.2f,
                                             juce::Colour (0xff55585c), c.x + k, c.y + k, true));
    g.fillEllipse (c.x - k, c.y - k, k * 2.0f, k * 2.0f);
    g.setColour (juce::Colour (0xffc9cbce));
    g.drawEllipse (c.x - k * 0.45f, c.y - k * 0.45f, k * 0.9f, k * 0.9f, 2.0f);
}

void PanelButton::mouseDown (const juce::MouseEvent&)
{
    down = true;
    repaint();
    if (onPress) onPress();
}

void PanelButton::mouseUp (const juce::MouseEvent&)
{
    down = false;
    repaint();
    if (onRelease) onRelease();
}

//==============================================================================
FilterFactoryPanel::FilterFactoryPanel (FilterFactoryProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    const juce::StringArray n10 { "0", "2.5", "5", "7.5", "10" };
    const juce::StringArray n12 { "0", "3", "6", "9", "12" };

    // BUZZ
    addKnob ("buzz", "Buzz", at (0, 62, 95), 28.0f, 13, n12);
    addToggle ("buzzEngage", at (0, 145, 70));
    addKnob ("trim", "Trim", at (0, 228, 95), 28.0f, 13, n12);

    // STEREO FILTER
    addKnob ("frequency", "Frequency", at (1, 85, 95), 40.0f, 21, { "20", "100", "800", "7.1K", "27K" });
    addToggle ("filterEngage", at (1, 205, 62));
    addKnob ("resonance", "Resonance", at (1, 325, 95), 40.0f, 21, n10);
    addStepper ("filterType", at (1, 85, 232));
    addToggle ("fourPole", at (1, 325, 205));
    leds.push_back ({ at (1, 45, 255), "filterType", 0 });
    leds.push_back ({ at (1, 45, 215), "filterType", 1 });
    leds.push_back ({ at (1, 125, 215), "filterType", 2 });
    leds.push_back ({ at (1, 125, 255), "filterType", 3 });

    // LFO
    addStepper ("lfoWave", at (2, 70, 110));
    for (int i = 0; i < 4; ++i)
        leds.push_back ({ at (2, 135, 45.0f + 23.0f * (float) i), "lfoWave", i });
    leds.push_back ({ at (2, 30, 45), "lfoWave", 4 });
    leds.push_back ({ at (2, 30, 68), "lfoWave", 5 });
    addKnob ("lfoSpeed", "Speed", at (2, 400, 90), 36.0f, 11, {});
    addToggle ("singleShot", at (2, 70, 220));
    addKnob ("lfoDepth", "Depth", at (2, 250, 210), 26.0f, 11, n10);
    addStepper ("lfoDivision", at (2, 405, 222));
    const float divX[] = { 370, 370, 370, 405, 440, 440, 440 };
    const float divY[] = { 244, 222, 200, 178, 200, 222, 244 };
    for (int i = 0; i < 7; ++i)
        leds.push_back ({ at (2, divX[i], divY[i]), "lfoDivision", i });

    // GLOBAL
    addKnob ("mix", "Effect Mix", at (3, 60, 85), 26.0f, 11, { "0", "25", "50", "75", "100" });
    addToggle ("bypass", at (3, 258, 120));

    // MOMENTARY and TAP TEMPO.
    for (auto* b : { &buzzMomentary, &filterMomentary, &tapButton })
        addAndMakeVisible (*b);
    buzzMomentary.setTooltip ("MOMENTARY: while held, the buzz block takes the opposite of its ENGAGE state (CC 4)");
    filterMomentary.setTooltip ("MOMENTARY: while held, the filter takes the opposite of its ENGAGE state (CC 9)");
    buzzMomentary.onPress = [this] { proc.setMomentary (false, true); };
    buzzMomentary.onRelease = [this] { proc.setMomentary (false, false); };
    filterMomentary.onPress = [this] { proc.setMomentary (true, true); };
    filterMomentary.onRelease = [this] { proc.setMomentary (true, false); };
    tapButton.setTooltip ("TAP TEMPO (CC 67): one tap restarts the LFO, two or more set its rate");
    tapButton.onPress = [this] { proc.tapTempo(); tapFlash = 3; };

    // MIDI setup strip.
    for (auto* box : { &outBox, &inBox, &channelBox })
        addAndMakeVisible (*box);
    for (int ch = 1; ch <= 16; ++ch)
        channelBox.addItem (juce::String (ch), ch);
    channelBox.setSelectedId (proc.getChannel(), juce::dontSendNotification);
    channelBox.onChange = [this] { proc.setChannel (channelBox.getSelectedId()); };
    channelBox.setTooltip ("MIDI channel of the unit (rear MIDI CHANNEL switch): it sends and receives on it");
    outBox.onChange = [this]
    {
        const int i = outBox.getSelectedId() - 2;
        if (outBox.getSelectedId() == 1 || juce::isPositiveAndBelow (i, outIds.size()))
            proc.setOutputPort (outBox.getSelectedId() == 1 ? juce::String() : outIds[i]);
    };
    inBox.onChange = [this]
    {
        const int i = inBox.getSelectedId() - 2;
        if (inBox.getSelectedId() == 1 || juce::isPositiveAndBelow (i, inIds.size()))
            proc.setInputPort (inBox.getSelectedId() == 1 ? juce::String() : inIds[i]);
    };
    refreshPortLists();

    for (auto* b : { &getButton, &sendButton, &recallButton, &clockButton, &presetsButton })
        addAndMakeVisible (*b);
    getButton.setButtonText ("GET FROM UNIT");
    getButton.setTooltip ("Asks the Filter Factory for the state of every control (CC 18). Holding BYPASS on the unit does the same.");
    getButton.onClick = [this] { status.clear(); proc.requestUnitState(); };
    sendButton.setButtonText ("SEND TO UNIT");
    sendButton.setTooltip ("Sends every control to the Filter Factory: the editor's setting replaces the unit's");
    sendButton.onClick = [this] { status.clear(); proc.requestSendAll(); };

    presetsButton.setButtonText ("PRESETS");
    presetsButton.setTooltip ("The artist presets of the owner's manual: choosing one sends the whole setting to the unit");
    presetsButton.onClick = [this]
    {
        juce::PopupMenu menu;
        for (int i = 0; i < ff::numPresets; ++i)
            menu.addItem (i + 1, ff::presets[i].name);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetsButton), [this] (int result)
        {
            if (result > 0)
            {
                proc.applyPreset (result - 1);
                status = juce::String ("Preset: ") + ff::presets[result - 1].name;
            }
        });
    };

    const auto& state = proc.apvts.state;
    recallButton.setButtonText ("RECALL ON LOAD");
    recallButton.setClickingTogglesState (true);
    recallButton.setToggleState ((bool) state.getProperty (StateIDs::recallOnLoad, true), juce::dontSendNotification);
    recallButton.setTooltip ("When the project opens, send the stored setting to the Filter Factory (total recall)");
    recallButton.onClick = [this] { proc.apvts.state.setProperty (StateIDs::recallOnLoad, recallButton.getToggleState(), nullptr); };
    clockButton.setButtonText ("MIDI CLOCK OUT");
    clockButton.setClickingTogglesState (true);
    clockButton.setToggleState ((bool) state.getProperty (StateIDs::clockOut, false), juce::dontSendNotification);
    clockButton.setTooltip ("While the host plays, send MIDI clock at the project tempo: the LFO follows it, DIVISION sets the ratio. "
                            "Turning SPEED on the unit breaks the sync; TAP TEMPO restores it.");
    clockButton.onClick = [this] { proc.apvts.state.setProperty (StateIDs::clockOut, clockButton.getToggleState(), nullptr); };

    startTimerHz (20);
}

FilterFactoryPanel::~FilterFactoryPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

FilterFactoryPanel::Knob& FilterFactoryPanel::addKnob (const char* paramId, const juce::String& label, juce::Point<float> centre,
                                                      float radius, int ticks, const juce::StringArray& scale)
{
    auto k = std::make_unique<Knob>();
    k->label = label;
    k->centre = centre;
    k->radius = radius;
    k->ticks = ticks;
    k->scale = scale;
    addAndMakeVisible (k->slider);
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k->slider.setRotaryParameters (startAngle + juce::MathConstants<float>::twoPi, endAngle + juce::MathConstants<float>::twoPi, true);
    k->slider.setPopupDisplayEnabled (true, true, this);
    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k->slider);
    const auto& p = ff::params[ff::findParam (paramId)];
    k->slider.setDoubleClickReturnValue (true, (double) p.defaultValue);
    k->slider.setTooltip (juce::String (p.name) + " (CC " + juce::String (p.cc) + ")");
    knobs.push_back (std::move (k));
    return *knobs.back();
}

FilterFactoryPanel::Button& FilterFactoryPanel::addToggle (const char* paramId, juce::Point<float> centre)
{
    auto b = std::make_unique<Button>();
    b->centre = centre;
    b->param = proc.apvts.getParameter (paramId);
    b->button = std::make_unique<PanelButton>();
    addAndMakeVisible (*b->button);
    auto* button = b->button.get();
    auto* param = b->param;
    b->attachment = std::make_unique<juce::ParameterAttachment> (*param, [button] (float v) { button->setLit (v >= 0.5f); });
    b->attachment->sendInitialUpdate();
    auto* attachment = b->attachment.get();
    button->onPress = [attachment, param] { attachment->setValueAsCompleteGesture (param->getValue() >= 0.5f ? 0.0f : 1.0f); };
    const auto& p = ff::params[ff::findParam (paramId)];
    button->setTooltip (juce::String (p.name) + " (CC " + juce::String (p.cc) + ")");
    buttons.push_back (std::move (b));
    return *buttons.back();
}

FilterFactoryPanel::Button& FilterFactoryPanel::addStepper (const char* paramId, juce::Point<float> centre)
{
    auto b = std::make_unique<Button>();
    b->centre = centre;
    b->param = proc.apvts.getParameter (paramId);
    b->button = std::make_unique<PanelButton>();
    addAndMakeVisible (*b->button);
    const juce::String id (paramId);
    const auto& p = ff::params[ff::findParam (paramId)];
    const int n = p.numValues;
    b->button->onPress = [this, id, n] { setValue (id.toRawUTF8(), (valueOf (id.toRawUTF8()) + 1) % n); };
    b->button->setTooltip (juce::String (p.name) + " (CC " + juce::String (p.cc) + "): press to step, or click an LED");
    buttons.push_back (std::move (b));
    return *buttons.back();
}

int FilterFactoryPanel::valueOf (const char* paramId) const
{
    return juce::roundToInt (proc.apvts.getRawParameterValue (paramId)->load());
}

void FilterFactoryPanel::setValue (const char* paramId, int value)
{
    if (auto* p = proc.apvts.getParameter (paramId))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
        p->endChangeGesture();
    }
}

void FilterFactoryPanel::mouseDown (const juce::MouseEvent& e)
{
    for (const auto& l : leds)
        if (l.centre.getDistanceFrom (e.position) < 9.0f)
        {
            setValue (l.paramId, l.value);
            return;
        }
}

void FilterFactoryPanel::refreshPortLists()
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

void FilterFactoryPanel::timerCallback()
{
    if (proc.midiInActivity.exchange (false) | proc.midiOutActivity.exchange (false))
        midiLedHold = 3;
    if (midiLedHold > 0) --midiLedHold;
    if (tapFlash > 0) --tapFlash;
    tapButton.setLit (tapFlash > 0);

    if (const int n = proc.controllersReceived.load(); n != lastReceivedCount)
    {
        lastReceivedCount = n;
        status = "Read from the unit at " + juce::Time::getCurrentTime().formatted ("%H:%M:%S");
    }

    if (--portRefreshCountdown <= 0)
    {
        portRefreshCountdown = 40;
        if (! outBox.isPopupActive() && ! inBox.isPopupActive()
            && (juce::MidiOutput::getAvailableDevices().size() != outIds.size()
                || juce::MidiInput::getAvailableDevices().size() != inIds.size()))
            refreshPortLists();
    }
    channelBox.setSelectedId (proc.getChannel(), juce::dontSendNotification);
    repaint();
}

//==============================================================================
// Painting

void FilterFactoryPanel::drawLed (juce::Graphics& g, juce::Point<float> c, bool on, juce::Colour onColour) const
{
    if (on)
    {
        g.setColour (onColour.withAlpha (0.35f));
        g.fillEllipse (c.x - 9.0f, c.y - 9.0f, 18.0f, 18.0f);
    }
    g.setColour (juce::Colour (0xff777777));
    g.fillEllipse (c.x - 6.0f, c.y - 6.0f, 12.0f, 12.0f);
    g.setColour (on ? onColour : ledOff);
    g.fillEllipse (c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f);
}

void FilterFactoryPanel::drawText (juce::Graphics& g, juce::Point<float> c, const juce::String& text, float size, bool bold,
                                  juce::Colour colour) const
{
    g.setColour (colour);
    g.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    g.drawFittedText (text, juce::Rectangle<int> ((int) c.x - 60, (int) (c.y - size), 120, (int) (size * 2.4f)),
                      juce::Justification::centredTop, 2);
}

void FilterFactoryPanel::drawScale (juce::Graphics& g, const Knob& k) const
{
    const auto c = k.centre;
    g.setColour (juce::Colours::white.withAlpha (0.92f));
    for (int i = 0; i < k.ticks; ++i)
    {
        const float a = startAngle + (endAngle - startAngle) * (float) i / (float) (k.ticks - 1);
        const float r1 = k.radius + 6.0f, r2 = k.radius + ((i % 2) != 0 ? 11.0f : 14.0f);
        g.drawLine ({ c.getPointOnCircumference (r1, a), c.getPointOnCircumference (r2, a) }, 2.0f);
    }
    for (int i = 0; i < k.scale.size(); ++i)
    {
        const float a = startAngle + (endAngle - startAngle) * (float) i / (float) (k.scale.size() - 1);
        const auto p = c.getPointOnCircumference (k.radius + 24.0f, a);
        drawText (g, { p.x, p.y + 4.0f }, k.scale[i], 9.5f);
    }
    drawText (g, { c.x, c.y + k.radius + 26.0f }, k.label, 13.0f);
}

void FilterFactoryPanel::drawWaveIcon (juce::Graphics& g, juce::Point<float> o, int wave) const
{
    static const float pts[4][7][2] = {
        { { 0, 12 }, { 8, 0 }, { 8, 12 }, { 16, 0 }, { 16, 12 }, { -1, -1 }, { -1, -1 } },        // sawtooth
        { { 0, 0 }, { 0, 12 }, { 8, 0 }, { 8, 12 }, { 16, 0 }, { -1, -1 }, { -1, -1 } },          // inverse sawtooth
        { { 0, 12 }, { 4, 0 }, { 8, 12 }, { 12, 0 }, { 16, 12 }, { -1, -1 }, { -1, -1 } },       // triangle
        { { 0, 12 }, { 0, 0 }, { 6, 0 }, { 6, 12 }, { 12, 12 }, { 12, 0 }, { 18, 0 } },           // square
    };
    juce::Path path;
    path.startNewSubPath (o.x + pts[wave][0][0], o.y + pts[wave][0][1]);
    for (int i = 1; i < 7 && pts[wave][i][0] >= 0; ++i)
        path.lineTo (o.x + pts[wave][i][0], o.y + pts[wave][i][1]);
    g.setColour (juce::Colours::white);
    g.strokePath (path, juce::PathStrokeType (2.0f));
}

void FilterFactoryPanel::paint (juce::Graphics& g)
{
    const float W = (float) designWidth;

    // Aluminium rails and the green panel.
    for (float y : { 0.0f, (float) panelHeight - railH })
        for (float ry = 0.0f; ry < railH; ry += 5.0f)
        {
            g.setColour (railLight);
            g.fillRect (0.0f, y + ry, W, 3.0f);
            g.setColour (railDark);
            g.fillRect (0.0f, y + ry + 3.0f, W, 2.0f);
        }
    const juce::Rectangle<float> face (0.0f, railH, W, (float) panelHeight - 2.0f * railH);
    g.setColour (panelGreen);
    g.fillRect (face);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0x553a5a46), W * 0.3f, face.getCentreY(),
                                             juce::Colour (0x002c4436), W * 0.3f + 500.0f, face.getCentreY(), true));
    g.fillRect (face);

    for (const auto& s : sections)
    {
        const juce::Rectangle<float> r (s.x, secY, s.w, secH);
        g.setGradientFill (juce::ColourGradient (s.global ? globalTop : sectionTop, r.getX(), r.getY(),
                                                 s.global ? globalBottom : sectionBottom, r.getRight(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 30.0f);
        g.setColour (khaki);
        g.drawRoundedRectangle (r, 30.0f, 1.5f);
        if (*s.title != 0)
        {
            const float tw = (float) juce::String (s.title).length() * 10.0f + 80.0f;
            const juce::Rectangle<float> title (r.getCentreX() - tw * 0.5f, secY - 15.0f, tw, 24.0f);
            g.setColour (juce::Colour (0xff111111));
            g.fillRect (title);
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawText (juce::String (s.title).replace (" ", "  "), title, juce::Justification::centred);
        }
    }

    for (const auto& k : knobs)
        drawScale (g, *k);
    drawText (g, at (1, 85, 145), "Hz", 9.0f);

    // Button legends.
    drawText (g, at (0, 145, 106), "Engage", 12.0f);
    drawText (g, at (0, 145, 172), "Momentary", 9.0f);
    drawText (g, at (1, 205, 98), "Engage", 12.0f);
    drawText (g, at (1, 85, 266), "Type", 11.0f);
    drawText (g, at (1, 205, 172), "Momentary", 9.0f);
    drawText (g, at (1, 205, 264), "Singleshot", 9.0f);
    drawText (g, at (1, 325, 240), "4 Pole\nMono", 12.0f);
    drawText (g, at (2, 70, 146), "Waveform", 12.0f);
    drawText (g, at (2, 250, 40), "Tap Tempo", 9.0f);
    drawText (g, at (2, 70, 256), "Singleshot", 12.0f);
    drawText (g, at (2, 405, 260), "Division", 12.0f);
    drawText (g, at (3, 258, 156), "Bypass", 12.0f);

    // Type, waveform and division LEDs.
    for (const auto& l : leds)
        drawLed (g, l.centre, valueOf (l.paramId) == l.value, ledYellow);
    const char* typeNames[] = { "Low Pass", "High Pass", "Band Pass", "Notch" };
    const float typeDy[] = { 18, -18, -18, 18 };
    for (int i = 0; i < 4; ++i)
        drawText (g, leds[(size_t) i].centre.translated (0.0f, typeDy[i]), typeNames[i], 9.0f);
    for (int i = 0; i < 4; ++i)
        drawWaveIcon (g, at (2, 150, 39.0f + 23.0f * (float) i), i);
    drawText (g, at (2, 68, 49), "Random", 9.0f);
    drawText (g, at (2, 72, 72), "Env Follow", 9.0f);
    const char* divNames[] = { "1:1", "2:1", "3:1", "4:1", "6:1", "1:2", "1:4" };
    const float divDx[] = { -22, -22, -22, 0, 20, 20, 20 };
    const float divDy[] = { 4, 4, 4, -14, 4, 4, 4 };
    for (int i = 0; i < 7; ++i)
        drawText (g, leds[(size_t) (10 + i)].centre.translated (divDx[i], divDy[i]), divNames[i], 9.0f);

    // GLOBAL: logos and status LEDs.
    {
        const auto logo = juce::Rectangle<float> (at (3, 140, 26).x, at (3, 140, 26).y, 150.0f, 34.0f);
        g.setColour (juce::Colours::white);
        g.drawRect (logo, 2.0f);
        g.setFont (juce::FontOptions (28.0f, juce::Font::bold | juce::Font::italic));
        g.drawText ("ELECTRIX", logo, juce::Justification::centred);

        drawText (g, at (3, 150, 98), "Input", 9.0f);
        drawText (g, at (3, 215, 98), "Output", 9.0f);
        drawText (g, at (3, 182, 113), "Levels", 9.0f);
        drawLed (g, at (3, 150, 112), false, ledGreen);
        drawLed (g, at (3, 215, 112), false, ledGreen);
        drawLed (g, at (3, 150, 147), midiLedHold > 0, ledYellow);
        drawText (g, at (3, 150, 163), "MIDI", 9.0f);
        drawLed (g, at (3, 215, 147), true, ledRed);
        drawText (g, at (3, 215, 163), "Power", 9.0f);

        // Name plate: staggered FilterFactory letters, orange strapline.
        const juce::String name ("FILTERFACTORY");
        float x = at (3, 40, 0).x;
        g.setColour (juce::Colours::white);
        for (int i = 0; i < name.length(); ++i)
        {
            const bool upper = (i % 2) == 0;
            const juce::Font font (juce::FontOptions (upper ? 32.0f : 22.0f, juce::Font::italic));
            g.setFont (font);
            const juce::String ch = upper ? juce::String::charToString (name[i]) : juce::String::charToString (name[i]).toLowerCase();
            const float baseline = at (3, 0, upper ? 222.0f : (i % 4 == 1 ? 206.0f : 226.0f)).y;
            g.drawSingleLineText (ch, juce::roundToInt (x), juce::roundToInt (baseline));
            x += juce::GlyphArrangement::getStringWidth (font, ch) + 1.0f;
        }
        g.setColour (strapOrange);
        g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
        g.drawText ("A N A L O G   H I G H   O R D E R   F I L T E R", juce::Rectangle<float> (at (3, 40, 236).x, at (3, 0, 236).y, 240.0f, 12.0f),
                    juce::Justification::centredLeft);
    }

    // MIDI setup strip.
    const float sy = (float) panelHeight;
    g.setColour (juce::Colour (0xff151716));
    g.fillRect (0.0f, sy, W, (float) stripHeight);
    g.setColour (setupText);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("MIDI OUT", juce::Rectangle<float> (20.0f, sy, 60.0f, (float) stripHeight), juce::Justification::centredLeft);
    g.drawText ("MIDI IN", juce::Rectangle<float> (310.0f, sy, 60.0f, (float) stripHeight), juce::Justification::centredLeft);
    g.drawText ("CH", juce::Rectangle<float> (590.0f, sy, 30.0f, (float) stripHeight), juce::Justification::centredLeft);

    juce::String info = status;
    g.setColour (juce::Colour (0xff9cf07a));
    if (! proc.soundKnown.load())
    {
        info = "Not read yet: press GET FROM UNIT";
        g.setColour (juce::Colour (0xffffb040));
    }
    else if (info.isEmpty())
        info = "Editor and unit in sync";
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (info, juce::Rectangle<float> (1300.0f, sy, 240.0f, (float) stripHeight), juce::Justification::centredRight);
}

void FilterFactoryPanel::resized()
{
    for (const auto& k : knobs)
    {
        const int d = juce::roundToInt (k->radius * 2.0f);
        k->slider.setBounds (juce::roundToInt (k->centre.x) - d / 2, juce::roundToInt (k->centre.y) - d / 2, d, d);
    }
    for (const auto& b : buttons)
        b->button->setBounds (juce::roundToInt (b->centre.x) - 24, juce::roundToInt (b->centre.y) - 24, 48, 48);
    auto placeLarge = [] (PanelButton& b, juce::Point<float> c)
    {
        b.setBounds (juce::roundToInt (c.x) - 48, juce::roundToInt (c.y) - 48, 96, 96);
    };
    placeLarge (buzzMomentary, at (0, 145, 215));
    placeLarge (filterMomentary, at (1, 205, 215));
    placeLarge (tapButton, at (2, 250, 85));

    const int sy = panelHeight + 10, h = stripHeight - 20;
    outBox.setBounds (84, sy, 210, h);
    inBox.setBounds (366, sy, 210, h);
    channelBox.setBounds (616, sy, 56, h);
    getButton.setBounds (690, sy, 110, h);
    sendButton.setBounds (806, sy, 110, h);
    presetsButton.setBounds (922, sy, 100, h);
    recallButton.setBounds (1028, sy, 130, h);
    clockButton.setBounds (1164, sy, 130, h);
}

//==============================================================================
FilterFactoryEditor::FilterFactoryEditor (FilterFactoryProcessor& p)
    : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, FilterFactoryPanel::designWidth, FilterFactoryPanel::designHeight);

    const double aspect = (double) FilterFactoryPanel::designWidth / FilterFactoryPanel::designHeight;
    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (aspect);
        c->setSizeLimits (900, (int) (900 / aspect), 2400, (int) (2400 / aspect));
    }
    setSize (1300, juce::roundToInt (1300 / aspect));
}

void FilterFactoryEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff111111));
}

void FilterFactoryEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) FilterFactoryPanel::designWidth));
}
