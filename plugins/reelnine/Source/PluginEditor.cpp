#include "PluginEditor.h"

namespace
{
const juce::Colour deckTop (0xff8f8a82), deckBottom (0xff86817a);   // warm grey of the deck plate
const juce::Colour panelTop (0xff3b3b3a), panelBottom (0xff333332); // anthracite control panel
const juce::Colour print (0xffd7d4cc);                              // panel screen printing
const juce::Colour printDim (0xff9d9a92);
const juce::Colour pointer (0xffff5a1e);
const juce::Colour ledRed (0xffff3b22);

constexpr float deg = juce::MathConstants<float>::pi / 180.0f;
constexpr float kStartAngle = 220.0f * deg; // 7 o'clock
constexpr float kEndAngle = 500.0f * deg;   // 5 o'clock

constexpr float woodW = 26.0f;
constexpr float ventH = 18.0f;
constexpr float deckY0 = 20.0f, deckY1 = 88.0f;
constexpr float panelY0 = 90.0f, panelY1 = 272.0f;
constexpr float knobY = 180.0f;   // knob centres
constexpr float knobR = 25.0f;    // knob radius

juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultSansSerifFontName(), size, bold ? juce::Font::bold : juce::Font::plain))
        .withExtraKerningFactor (0.12f);
}
} // namespace

//==============================================================================
ReelNineLookAndFeel::ReelNineLookAndFeel()
{
    setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xf0181818));
    setColour (juce::BubbleComponent::outlineColourId, printDim);
    setColour (juce::TooltipWindow::textColourId, print);
}

void ReelNineLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                            float startAngle, float endAngle, juce::Slider&)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 1.0f;
    const auto c = bounds.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);

    // Shadow on the panel.
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (c.x - r + 1.5f, c.y - r + 4.0f, r * 2.0f, r * 2.0f);

    // Fluted skirt: a wavy outline that turns with the knob.
    juce::Path skirt;
    const int flutes = 26, steps = flutes * 8;
    for (int i = 0; i <= steps; ++i)
    {
        const float a = (float) i / (float) steps * juce::MathConstants<float>::twoPi + angle;
        const float rr = r * (0.955f + 0.045f * std::cos (a * (float) flutes));
        const auto p = c.getPointOnCircumference (rr, a);
        if (i == 0) skirt.startNewSubPath (p);
        else        skirt.lineTo (p);
    }
    skirt.closeSubPath();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2c2c), c.x - r * 0.3f, c.y - r * 0.6f,
                                             juce::Colour (0xff0a0a0a), c.x + r * 0.5f, c.y + r, true));
    g.fillPath (skirt);
    g.setColour (juce::Colours::black);
    g.strokePath (skirt, juce::PathStrokeType (0.8f));

    // Flat matte cap.
    const float capR = r * 0.78f;
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.fillEllipse (c.x - r * 0.8f, c.y - r * 0.8f, r * 1.6f, r * 1.6f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff272727), c.x - capR * 0.4f, c.y - capR,
                                             juce::Colour (0xff111111), c.x + capR * 0.3f, c.y + capR, false));
    g.fillEllipse (c.x - 0.4f - capR, c.y - 0.8f - capR, capR * 2.0f, capR * 2.0f);
    g.setColour (juce::Colour (0xff2e2e2e));
    g.drawEllipse (c.x - 0.4f - capR, c.y - 0.8f - capR, capR * 2.0f, capR * 2.0f, 0.7f);
    juce::Path sheen;
    sheen.addCentredArc (c.x, c.y, capR - 1.5f, capR - 1.5f, 0.0f, -2.2f, -0.3f, true);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.strokePath (sheen, juce::PathStrokeType (2.0f));

    // Orange-red pointer insert.
    const auto p = c.getPointOnCircumference (capR * 0.82f, angle);
    g.setColour (pointer.withAlpha (0.2f));
    g.fillEllipse (p.x - 4.5f, p.y - 4.5f, 9.0f, 9.0f);
    juce::Path insert;
    insert.addRoundedRectangle (-2.8f, -2.3f, 5.6f, 4.6f, 0.6f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffb07a), p.x - 1.5f, p.y - 1.5f,
                                             juce::Colour (0xffc2320d), p.x + 2.5f, p.y + 2.5f, true));
    g.fillPath (insert, juce::AffineTransform::rotation (angle).translated (p));
}

void ReelNineLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    // Black key; when engaged it sits lower and darker in the panel.
    const bool on = b.getToggleState() || down;
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 2.0f);
    if (on)
    {
        r = r.withTrimmedTop (4.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff151515), r.getX(), r.getY(),
                                                 juce::Colour (0xff050505), r.getX(), r.getBottom(), false));
    }
    else
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2c2c).brighter (highlighted ? 0.15f : 0.0f), r.getX(), r.getY(),
                                                 juce::Colour (0xff0d0d0d), r.getX(), r.getBottom(), false));
    }
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (juce::Colours::white.withAlpha (on ? 0.05f : 0.15f));
    g.drawLine (r.getX() + 2.0f, r.getY() + 1.0f, r.getRight() - 2.0f, r.getY() + 1.0f, 1.0f);
}

//==============================================================================
ReelNinePanel::ReelNinePanel (ReelNineProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    setupKnob (input, ParamIDs::input, "INPUT");
    setupKnob (tilt, ParamIDs::tilt, "TILT");
    setupKnob (shape, ParamIDs::shape, "SHAPE");
    setupKnob (flutter, ParamIDs::flutter, "FLUTTER");
    setupKnob (speed, ParamIDs::flutterSpeed, "SPEED");
    setupKnob (bias, ParamIDs::bias, "BIAS");
    setupKnob (bump, ParamIDs::headBump, "BUMP");
    setupKnob (freq, ParamIDs::headFreq, "FREQ");
    setupKnob (output, ParamIDs::output, "OUTPUT");

    for (auto* key : { &sourceKey, &tapeKey })
    {
        addAndMakeVisible (*key);
        key->setClickingTogglesState (false);
    }
    sourceKey.setTooltip ("SOURCE: listen to the input signal (bypass)");
    tapeKey.setTooltip ("TAPE: listen to the tape");
    auto setSource = [this] (bool src)
    {
        if (auto* param = proc.apvts.getParameter (ParamIDs::source))
            param->setValueNotifyingHost (src ? 1.0f : 0.0f);
    };
    sourceKey.onClick = [setSource] { setSource (true); };
    tapeKey.onClick = [setSource] { setSource (false); };
    proc.apvts.addParameterListener (ParamIDs::source, this);
    updateKeys();

    startTimerHz (30);
}

ReelNinePanel::~ReelNinePanel()
{
    proc.apvts.removeParameterListener (ParamIDs::source, this);
    setLookAndFeel (nullptr);
}

void ReelNinePanel::setupKnob (Knob& k, const char* paramId, const char* caption)
{
    k.paramId = paramId;
    k.caption = caption;
    k.slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k.slider.setRotaryParameters (kStartAngle, kEndAngle, true);
    k.slider.setMouseDragSensitivity (220);
    k.slider.setPopupDisplayEnabled (true, true, this);
    k.slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (k.slider);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k.slider);
    if (auto* param = proc.apvts.getParameter (paramId))
        k.slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
}

void ReelNinePanel::parameterChanged (const juce::String&, float)
{
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ReelNinePanel> (this)]
    {
        if (safe != nullptr) safe->updateKeys();
    });
}

void ReelNinePanel::updateKeys()
{
    const bool src = *proc.apvts.getRawParameterValue (ParamIDs::source) > 0.5f;
    sourceKey.setToggleState (src, juce::dontSendNotification);
    tapeKey.setToggleState (! src, juce::dontSendNotification);
}

void ReelNinePanel::timerCallback()
{
    if (proc.clipFlag.exchange (false))
        clipHold = 6; // about 200 ms
    const bool lit = clipHold > 0;
    if (clipHold > 0) --clipHold;
    if (lit != clipLit)
    {
        clipLit = lit;
        repaint (clipLed.expanded (8.0f).getSmallestIntegerContainer());
    }
}

void ReelNinePanel::resized()
{
    // Sections across the control panel, in the proportions of the mockup.
    const float x0 = woodW + 30.0f, x1 = designWidth - woodW - 30.0f;
    const float weights[] = { 3.0f, 2.0f, 3.0f, 2.3f };
    const char* titles[] = { "RECORD", "TRANSPORT", "HEAD", "OUTPUT" };
    const float total = 3.0f + 2.0f + 3.0f + 2.3f;
    sections.clear();
    float x = x0;
    for (int i = 0; i < 4; ++i)
    {
        const float w = (x1 - x0) * weights[i] / total;
        sections.push_back ({ titles[i], x, x + w });
        x += w;
    }

    auto place = [] (Knob& k, float cx)
    {
        const int size = (int) (knobR * 2.0f + 2.0f);
        k.slider.setBounds (juce::roundToInt (cx - size * 0.5f), juce::roundToInt (knobY - size * 0.5f), size, size);
    };
    auto spread = [&place] (const Section& s, std::initializer_list<Knob*> ks)
    {
        const float cell = (s.x1 - s.x0) / (float) ks.size();
        int i = 0;
        for (auto* k : ks)
            place (*k, s.x0 + cell * ((float) i++ + 0.5f));
    };
    spread (sections[0], { &input, &tilt, &shape });
    spread (sections[1], { &flutter, &speed });
    spread (sections[2], { &bias, &bump, &freq });

    const auto& out = sections[3];
    place (output, out.x0 + 52.0f);
    sourceKey.setBounds (juce::roundToInt (out.x0 + 112.0f), 160, 18, 30);
    tapeKey.setBounds (juce::roundToInt (out.x0 + 154.0f), 160, 18, 30);
    clipLed = juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ out.x0 + 142.0f, 212.0f });
}

void ReelNinePanel::drawScale (juce::Graphics& g, const Knob& k) const
{
    const auto c = k.slider.getBounds().toFloat().getCentre();
    for (int i = 0; i <= 20; ++i)
    {
        const float a = kStartAngle + (float) i / 20.0f * (kEndAngle - kStartAngle);
        const bool major = i % 2 == 0;
        g.setColour (print.withAlpha (major ? 0.9f : 0.6f));
        g.drawLine ({ c.getPointOnCircumference (knobR + 4.0f, a), c.getPointOnCircumference (knobR + (major ? 13.0f : 10.0f), a) },
                    major ? 1.1f : 0.8f);
        if (major)
        {
            const auto t = c.getPointOnCircumference (knobR + 21.0f, a);
            g.setFont (font (8.0f));
            g.drawText (juce::String (i / 2), juce::Rectangle<float> (16.0f, 10.0f).withCentre (t), juce::Justification::centred);
        }
    }

    g.setColour (print);
    g.setFont (font (9.5f));
    g.drawText (k.caption, juce::Rectangle<float> (90.0f, 12.0f).withCentre ({ c.x, panelY0 + 32.0f }), juce::Justification::centred);

    g.setColour (printDim);
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.5f, juce::Font::plain)));
    if (auto* param = proc.apvts.getParameter (k.paramId))
        g.drawText (param->getCurrentValueAsText(), juce::Rectangle<float> (90.0f, 12.0f).withCentre ({ c.x, knobY + 48.0f }),
                    juce::Justification::centred);
}

void ReelNinePanel::drawScrew (juce::Graphics& g, juce::Point<float> c) const
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4a4a), c.x - 2.0f, c.y - 2.0f,
                                             juce::Colour (0xff111111), c.x + 6.0f, c.y + 6.0f, true));
    g.fillEllipse (c.x - 6.0f, c.y - 6.0f, 12.0f, 12.0f);
    g.setColour (juce::Colour (0xff1a1a1a));
    g.drawEllipse (c.x - 6.0f, c.y - 6.0f, 12.0f, 12.0f, 1.0f);
    g.setColour (juce::Colours::black);
    const auto d = juce::Point<float> (std::cos (30.0f * deg), std::sin (30.0f * deg)) * 4.0f;
    g.drawLine ({ c - d, c + d }, 2.0f);
}

void ReelNinePanel::drawWood (juce::Graphics& g, juce::Rectangle<float> r) const
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3b1f13), r.getX(), 0.0f, juce::Colour (0xff2e170e), r.getRight(), 0.0f, false));
    g.fillRect (r);
    juce::Random rng (r.getX() < 10.0f ? 7 : 11);
    for (float x = r.getX() + 1.0f; x < r.getRight(); x += 2.0f + rng.nextFloat() * 3.0f)
    {
        g.setColour ((rng.nextBool() ? juce::Colour (0xff6a3a24) : juce::Colour (0xff24120a)).withAlpha (0.35f + rng.nextFloat() * 0.3f));
        g.drawLine (x, r.getY(), x + rng.nextFloat() * 1.5f - 0.75f, r.getBottom(), 0.8f);
    }
}

void ReelNinePanel::drawBadge (juce::Graphics& g, juce::Rectangle<float> b) const
{
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (b.translated (0.0f, 2.0f), 4.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4a49), 0.0f, b.getY(), juce::Colour (0xff3a3a39), 0.0f, b.getBottom(), false));
    g.fillRoundedRectangle (b, 4.0f);

    const auto plate = juce::Rectangle<float> (b.getX() + 14.0f, b.getY() + 7.0f, b.getWidth() - 28.0f, 19.0f);
    g.setColour (juce::Colour (0xff1a1a1a));
    g.fillRect (plate);
    g.setColour (juce::Colour (0xffe8e6e0));
    g.drawRect (plate, 1.5f);

    g.setColour (juce::Colour (0xfff2f0ea));
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultSerifFontName(), 14.0f, juce::Font::bold)).withExtraKerningFactor (0.15f));
    g.drawText ("REEL", plate.withTrimmedLeft (12.0f), juce::Justification::centredLeft);
    g.setFont (font (14.0f, true).withExtraKerningFactor (0.18f));
    g.drawText (ReelNineProcessor::isMono ? "NINE MONO" : "NINE", plate.withTrimmedLeft (84.0f), juce::Justification::centredLeft);

    const auto sub = juce::Rectangle<float> (b.getX() + 28.0f, b.getBottom() - 15.0f, b.getWidth() - 40.0f, 12.0f);
    g.setFont (font (8.5f, true));
    g.setColour (juce::Colour (0xffe0533a));
    const juce::String first = ReelNineProcessor::isMono ? "One channel " : "Two channel ";
    g.drawText (first, sub, juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xffff7a3c));
    g.drawText ("TAPE ELECTRONICS", sub.withTrimmedLeft (juce::GlyphArrangement::getStringWidth (font (8.5f, true), first)),
                juce::Justification::centredLeft);
}

void ReelNinePanel::paint (juce::Graphics& g)
{
    const float W = (float) designWidth, H = (float) designHeight;
    const float bx0 = woodW, bx1 = W - woodW;

    // Ventilation grille.
    g.setColour (juce::Colour (0xff1b1b1b));
    g.fillRect (bx0, 0.0f, bx1 - bx0, ventH);
    for (float y = 0.0f; y < ventH; y += 4.0f)
    {
        g.setColour (juce::Colour (0xff0c0c0c));
        g.fillRect (bx0, y, bx1 - bx0, 2.0f);
    }
    g.setColour (juce::Colour (0xffb9b5ad));
    g.fillRect (bx0, ventH, bx1 - bx0, 2.0f);

    // Deck plate with the name badge.
    g.setGradientFill (juce::ColourGradient (deckTop, 0.0f, deckY0, deckBottom, 0.0f, deckY1, false));
    g.fillRect (bx0, deckY0, bx1 - bx0, deckY1 - deckY0);
    drawBadge (g, juce::Rectangle<float> (330.0f, 44.0f).withCentre ({ W * 0.5f, deckY0 + 34.0f }));
    g.setColour (juce::Colour (0xff3b3934));
    g.setFont (font (8.0f));
    g.drawText ("DSP: AIRWINDOWS TOTAPE9 - CHRIS JOHNSON - MIT LICENSE",
                juce::Rectangle<float> (bx1 - 330.0f, deckY1 - 18.0f, 314.0f, 12.0f), juce::Justification::centredRight);
    g.setColour (juce::Colour (0xff2a2a29));
    g.fillRect (bx0, deckY1, bx1 - bx0, panelY0 - deckY1);

    // Control panel.
    g.setGradientFill (juce::ColourGradient (panelTop, 0.0f, panelY0, panelBottom, 0.0f, panelY1, false));
    g.fillRect (bx0, panelY0, bx1 - bx0, panelY1 - panelY0);
    g.setColour (juce::Colour (0xff4b4b4a));
    g.drawLine (bx0, panelY0 + 0.5f, bx1, panelY0 + 0.5f, 1.0f);
    for (auto pt : { juce::Point<float> (bx0 + 15.0f, panelY0 + 18.0f), juce::Point<float> (bx0 + 15.0f, panelY1 - 18.0f),
                     juce::Point<float> (bx1 - 15.0f, panelY0 + 18.0f), juce::Point<float> (bx1 - 15.0f, panelY1 - 18.0f) })
        drawScrew (g, pt);

    for (size_t i = 0; i < sections.size(); ++i)
    {
        const auto& s = sections[i];
        g.setColour (print);
        g.setFont (font (9.0f));
        g.drawText (s.title, juce::Rectangle<float> (s.x0, panelY0 + 10.0f, s.x1 - s.x0, 12.0f), juce::Justification::centred);
        if (i + 1 < sections.size())
        {
            g.setColour (juce::Colour (0xff1f1f1f));
            g.fillRect (s.x1 - 1.0f, panelY0, 2.0f, panelY1 - panelY0);
            g.setColour (juce::Colour (0xff4a4a49));
            g.fillRect (s.x1 + 1.0f, panelY0, 1.0f, panelY1 - panelY0);
        }
    }

    for (auto* k : knobs)
        drawScale (g, *k);

    // Key captions and the CLIP lamp.
    g.setColour (print);
    g.setFont (font (8.5f));
    for (auto* key : { &sourceKey, &tapeKey })
        g.drawText (key == &sourceKey ? "SOURCE" : "TAPE",
                    juce::Rectangle<float> (60.0f, 12.0f).withCentre ({ (float) key->getBounds().getCentreX(), 150.0f }),
                    juce::Justification::centred);
    if (clipLit)
    {
        g.setColour (ledRed.withAlpha (0.35f));
        g.fillEllipse (clipLed.expanded (4.0f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffb0a0), clipLed.getX() + 2.0f, clipLed.getY() + 2.0f,
                                                 juce::Colour (0xffa0180c), clipLed.getRight(), clipLed.getBottom(), true));
    }
    else
    {
        g.setColour (juce::Colour (0xff2a0f0c));
    }
    g.fillEllipse (clipLed);
    g.setColour (print);
    g.drawText ("CLIP", juce::Rectangle<float> (40.0f, 12.0f).withCentre ({ clipLed.getCentreX(), clipLed.getBottom() + 12.0f }),
                juce::Justification::centred);

    // Foot and the wooden side cheeks.
    g.setColour (juce::Colour (0xff1c1c1c));
    g.fillRect (bx0, panelY1, bx1 - bx0, H - panelY1);
    drawWood (g, { 0.0f, 0.0f, woodW, H });
    drawWood (g, { bx1, 0.0f, woodW, H });
}

//==============================================================================
ReelNineEditor::ReelNineEditor (ReelNineProcessor& p)
    : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, ReelNinePanel::designWidth, ReelNinePanel::designHeight);

    const double aspect = (double) ReelNinePanel::designWidth / ReelNinePanel::designHeight;
    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (aspect);
        c->setSizeLimits (700, (int) (700 / aspect), 2000, (int) (2000 / aspect));
    }
    setSize (1000, (int) (1000 / aspect));
}

void ReelNineEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1c1c1c));
}

void ReelNineEditor::resized()
{
    const float scale = (float) getWidth() / (float) ReelNinePanel::designWidth;
    panel.setTransform (juce::AffineTransform::scale (scale));
}
