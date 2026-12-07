#include "PluginEditor.h"
#include "JpLayout.h"
#include "BinaryData.h"
#include <map>

// Everything below works in panel coordinates (2772 x 1460); the editor scales the panel.
namespace
{
const juce::Colour orange (0xffff6600), lcdGreen (0xff00fe00), boxBlack (0xff111214), cellGrey (0xff26282c);

struct Skin
{
    juce::Image panel, knob, slider, led, led2, btBlackLed, btBlack, btRed, btWhiteLed, tab;
    juce::Typeface::Ptr metropolis, logoFace;

    Skin()
    {
        auto img = [] (const void* d, int n) { return juce::ImageCache::getFromMemory (d, n); };
        panel = img (BinaryData::panel_jpg, BinaryData::panel_jpgSize);
        knob = img (BinaryData::knob_page0_png, BinaryData::knob_page0_pngSize);
        slider = img (BinaryData::slider_png, BinaryData::slider_pngSize);
        led = img (BinaryData::led_red_png, BinaryData::led_red_pngSize);
        led2 = img (BinaryData::led2_red_png, BinaryData::led2_red_pngSize);
        btBlackLed = img (BinaryData::button_black_led_png, BinaryData::button_black_led_pngSize);
        btBlack = img (BinaryData::button_black_png, BinaryData::button_black_pngSize);
        btRed = img (BinaryData::button_red_png, BinaryData::button_red_pngSize);
        btWhiteLed = img (BinaryData::button_white_led_png, BinaryData::button_white_led_pngSize);
        tab = img (BinaryData::tab_blank_png, BinaryData::tab_blank_pngSize);
        metropolis = juce::Typeface::createSystemTypefaceFor (BinaryData::MetropolisSemiBold_ttf, BinaryData::MetropolisSemiBold_ttfSize);
        logoFace = juce::Typeface::createSystemTypefaceFor (BinaryData::Vipnagorgialla_Rg_ttf, BinaryData::Vipnagorgialla_Rg_ttfSize);
    }
    juce::Font font (float h) const { return juce::Font (juce::FontOptions (metropolis).withHeight (h)); }
    juce::Font logo (float h) const { return juce::Font (juce::FontOptions (logoFace).withHeight (h)); }
};

// What every control shares: the processor, the images, the LCD.
struct Ctx
{
    JpProcessor& proc;
    Skin skin;
    juce::String lcdTop, lcdBottom;
    double lcdUntilMs = 0.0;
    void lcd (const juce::String& a, const juce::String& b, double ms = 1500.0)
    {
        lcdTop = a;
        lcdBottom = b;
        lcdUntilMs = juce::Time::getMillisecondCounterHiRes() + ms;
    }

    // Knob frames scaled once to the size they take on screen: drawing a 210 px frame out of the
    // 3360 x 1680 filmstrip, scaled, on every repaint is what made the panel slow.
    const juce::Image& knobFrame (int frame, int px)
    {
        auto& frames = knobFrames[px];
        auto& img = frames[(size_t) frame];
        if (img.isNull())
        {
            img = juce::Image (juce::Image::ARGB, px, px, true);
            juce::Graphics g (img);
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (skin.knob, 0, 0, px, px, (frame % 16) * 210, (frame / 16) * 210, 210, 210);
        }
        return img;
    }
    std::map<int, std::array<juce::Image, 128>> knobFrames;
};

// How many screen pixels one panel unit takes in this paint call (panel scale x Retina).
inline float physicalScale (juce::Graphics& g) { return juce::jmax (0.05f, g.getInternalContext().getPhysicalPixelScaleFactor()); }

// A value the user can change: a host parameter, or anything given by the hooks.
struct Value
{
    juce::String label;
    int min = 0, max = 127, def = 0;
    std::function<int()> get;
    std::function<void (int)> set;
    std::function<juce::String (int)> text;
    std::function<void (bool)> gesture;
    std::function<bool()> enabled;

    static Value forParam (JpProcessor& p, int idx)
    {
        Value v;
        if (idx < 0)
            return v;
        const auto& d = jp::params[idx];
        v.label = d.label;
        v.min = d.min;
        v.max = d.max;
        v.def = juce::jlimit (d.min, d.max, d.def);
        v.get = [&p, idx] { return p.getValue (idx); };
        v.set = [&p, idx] (int x) { p.setValue (idx, x); };
        v.text = [&p, idx] (int x) { return p.valueText (idx, x); };
        v.gesture = [&p, idx] (bool begin)
        {
            if (auto* prm = p.apvts.getParameter (jp::params[idx].id))
                begin ? prm->beginChangeGesture() : prm->endChangeGesture();
        };
        return v;
    }
    bool valid() const { return get != nullptr; }
    int value() const { return get ? get() : 0; }
    juce::String show (int x) const { return text ? text (x) : juce::String (x); }
};

// Param names of the skin that differ from the parameter table.
juce::String paramFor (const juce::String& skinName)
{
    if (skinName == "Osc1Control1Detune") return "Osc1Control1";
    if (skinName == "Osc1Control2Mix") return "Osc1Control2";
    if (skinName == "Osc2Control1PulseWidth") return "Osc2Control1";
    if (skinName == "Osc2Control2PWMDepth") return "Osc2Control2";
    return skinName;
}

void showValueMenu (Ctx& ctx, Value v, juce::Component* target)
{
    juce::PopupMenu m;
    const int cur = v.value(), n = v.max - v.min + 1;
    auto item = [&] (juce::PopupMenu& menu, int x)
    {
        menu.addItem (juce::PopupMenu::Item (v.show (x)).setTicked (x == cur).setAction ([&ctx, v, x]
        {
            if (v.gesture) v.gesture (true);
            v.set (x);
            if (v.gesture) v.gesture (false);
            ctx.lcd (v.label, v.show (x));
        }));
    };
    if (n <= 40)
        for (int x = v.min; x <= v.max; ++x)
            item (m, x);
    else
        for (int start = v.min; start <= v.max; start += 16)
        {
            juce::PopupMenu sub;
            const int end = juce::jmin (v.max, start + 15);
            for (int x = start; x <= end; ++x)
                item (sub, x);
            m.addSubMenu (v.show (start) + " - " + v.show (end), sub, true, nullptr, cur >= start && cur <= end);
        }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target));
}

//==============================================================================
// Controls

struct Control : juce::Component, juce::SettableTooltipClient
{
    Control (Ctx& c, Value v) : ctx (c), val (std::move (v)) {}
    Ctx& ctx;
    Value val;
    int shown = std::numeric_limits<int>::min();
    bool on = false;

    virtual void refresh()
    {
        const int v = val.valid() ? val.value() : 0;
        const bool en = ! val.enabled || val.enabled();
        if (v != shown || en != isEnabled())
        {
            shown = v;
            setEnabled (en);
            repaint();
        }
    }
    void change (int x)
    {
        if (! val.valid())
            return;
        x = juce::jlimit (val.min, val.max, x);
        if (x != val.value())
            val.set (x);
        ctx.lcd (val.label, val.show (x));
        refresh();
    }
    float norm() const { return val.max > val.min ? (float) (val.value() - val.min) / (float) (val.max - val.min) : 0.0f; }
};

// Knobs and sliders: vertical drag, wheel, double click = default.
struct Dragger : Control
{
    using Control::Control;
    int startValue = 0;
    float pixelsForRange = 300.0f;

    void mouseDown (const juce::MouseEvent&) override
    {
        if (! val.valid()) return;
        startValue = val.value();
        if (val.gesture) val.gesture (true);
        ctx.lcd (val.label, val.show (startValue));
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! val.valid()) return;
        const float px = pixelsForRange * (e.mods.isShiftDown() ? 4.0f : 1.0f);
        change (startValue + juce::roundToInt ((float) -e.getDistanceFromDragStartY() * (float) (val.max - val.min) / px));
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (val.valid() && val.gesture) val.gesture (false);
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { change (val.def); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        if (val.valid() && std::abs (w.deltaY) > 0.0f)
            change (val.value() + (w.deltaY > 0 ? 1 : -1));
    }
};

struct SkinKnob : Dragger
{
    SkinKnob (Ctx& c, Value v) : Dragger (c, std::move (v)) {}
    void paint (juce::Graphics& g) override
    {
        const int frame = val.valid() ? juce::jlimit (0, 127, juce::roundToInt (norm() * 127.0f)) : 127;
        const int px = juce::jlimit (8, 420, juce::roundToInt ((float) getWidth() * physicalScale (g)));
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImage (ctx.knobFrame (frame, px), getLocalBounds().toFloat());
    }
};

// Vertical slider: the cap travels 177 px in a 284 px track.
struct SkinSlider : Dragger
{
    SkinSlider (Ctx& c, Value v) : Dragger (c, std::move (v)) { pixelsForRange = 177.0f; }
    void paint (juce::Graphics& g) override
    {
        const float top = (1.0f - norm()) * 177.0f - 38.0f + 27.5f;
        g.drawImage (ctx.skin.slider, juce::Rectangle<float> (-28.0f, top, 130.0f, 110.0f));
    }
    bool hitTest (int, int) override { return true; }
};

// One LED of a group (waveform, filter type...): click selects its value.
struct LedRow : Control
{
    LedRow (Ctx& c, Value v, int value, bool small) : Control (c, std::move (v)), valueOn (value), isSmall (small) {}
    int valueOn;
    bool isSmall;
    void paint (juce::Graphics& g) override
    {
        const bool lit = val.valid() && val.value() == valueOn;
        if (isSmall)
            g.drawImage (ctx.skin.led2, 0, 0, 32, 20, 0, lit ? 17 : 0, 27, 17);
        else
            g.drawImage (ctx.skin.led, 0, 0, 50, 33, 0, lit ? 45 : 0, 45, 30);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        if (! val.valid()) return;
        if (val.gesture) val.gesture (true);
        change (valueOn);
        if (val.gesture) val.gesture (false);
    }
};

// Buttons with a LED: a toggle parameter, or an action.
struct LedButton : Control
{
    enum Style { black, white };
    LedButton (Ctx& c, Value v, Style s) : Control (c, std::move (v)), style (s) {}
    Style style;
    std::function<void()> onClick;
    std::function<bool()> lit;
    void refresh() override
    {
        const bool now = lit ? lit() : (val.valid() && val.value() != 0);
        if (now != on) { on = now; repaint(); }
        Control::refresh();
    }
    void paint (juce::Graphics& g) override
    {
        const bool l = lit ? lit() : (val.valid() && val.value() != 0);
        if (style == white)
            g.drawImage (ctx.skin.btWhiteLed, 0, 0, getWidth(), getHeight(), 0, l ? 60 : 0, 75, 60);
        else
            g.drawImage (ctx.skin.btBlackLed, 0, 0, getWidth(), getHeight(), 0, l ? 85 : 0, 107, juce::jmin (85, getHeight()));
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        if (onClick) { onClick(); repaint(); return; }
        if (! val.valid()) return;
        if (val.gesture) val.gesture (true);
        change (val.value() != 0 ? 0 : 1);
        if (val.gesture) val.gesture (false);
    }
};

struct PushButton : juce::Component
{
    PushButton (Ctx& c, bool red) : ctx (c), isRed (red) {}
    Ctx& ctx;
    bool isRed, down = false;
    std::function<void()> onClick;
    void paint (juce::Graphics& g) override
    {
        g.drawImage (isRed ? ctx.skin.btRed : ctx.skin.btBlack, getLocalBounds().toFloat().translated (0.0f, down ? 2.0f : 0.0f));
    }
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        down = false;
        repaint();
        if (contains (e.getPosition()) && onClick) onClick();
    }
};

// The orange value text of a combo of the skin (the arrow is in the panel); click = menu.
struct Combo : Control
{
    Combo (Ctx& c, Value v) : Control (c, std::move (v)) {}
    std::function<void (juce::Component*)> onClick;
    void paint (juce::Graphics& g) override
    {
        if (! val.valid()) return;
        g.setColour (isEnabled() ? orange : orange.withAlpha (0.4f));
        g.setFont (ctx.skin.font (24.0f));
        g.drawFittedText (val.show (val.value()), getLocalBounds().withTrimmedRight (36), juce::Justification::centred, 1, 0.7f);
    }
    void mouseDown (const juce::MouseEvent&) override
    {
        if (onClick) onClick (this);
        else if (val.valid()) showValueMenu (ctx, val, this);
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        if (val.valid() && std::abs (w.deltaY) > 0.0f && ! onClick)
            change (val.value() + (w.deltaY > 0 ? -1 : 1));
    }
};

// Plain text in the skin's style.
struct TextBox : juce::Component
{
    TextBox (Ctx& c, float h, juce::Justification j) : ctx (c), height (h), just (j) { setInterceptsMouseClicks (false, false); }
    Ctx& ctx;
    float height;
    juce::Justification just;
    juce::String text;
    juce::Colour colour = orange;
    void set (const juce::String& t) { if (t != text) { text = t; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colour);
        g.setFont (ctx.skin.font (height));
        g.drawFittedText (text, getLocalBounds(), just, 2, 0.6f);
    }
};

struct Lcd : juce::Component
{
    explicit Lcd (Ctx& c) : ctx (c) {}
    Ctx& ctx;
    juce::String top, bottom;
    bool small = false;
    void set (const juce::String& a, const juce::String& b, bool smallText)
    {
        if (a != top || b != bottom || smallText != small) { top = a; bottom = b; small = smallText; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (18, 8);
        g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), small ? 25.0f : 40.0f, juce::Font::bold)));
        for (int pass = 0; pass < 2; ++pass)
        {
            g.setColour (pass == 0 ? lcdGreen.withAlpha (0.25f) : lcdGreen);
            auto rr = r.toFloat().translated (pass == 0 ? 1.5f : 0.0f, pass == 0 ? 1.5f : 0.0f);
            if (small)
                g.drawFittedText (top + "\n" + bottom, rr.toNearestInt(), juce::Justification::topLeft, 3, 0.8f);
            else
            {
                g.drawFittedText (top, rr.removeFromTop (rr.getHeight() / 2).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
                g.drawFittedText (bottom, rr.toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
            }
        }
    }
};

// MAIN / BROWSER / UTILITIES: the tab of the skin with its text drawn here.
struct Tab : juce::Component
{
    Tab (Ctx& c, const juce::String& t) : ctx (c), text (t) {}
    Ctx& ctx;
    juce::String text;
    bool active = false;
    std::function<void()> onClick;
    void paint (juce::Graphics& g) override
    {
        const int sx = active ? 91 : 0;
        // Ends from the sprite, the middle stretched: the tab keeps its corners at any width.
        const int w = getWidth(), h = getHeight();
        g.drawImage (ctx.skin.tab, 0, 0, 40, h, 0, sx, 40, 91);
        g.drawImage (ctx.skin.tab, 40, 0, w - 80, h, 40, sx, 216, 91);
        g.drawImage (ctx.skin.tab, w - 40, 0, 40, h, 256, sx, 40, 91);
        g.setColour (active ? juce::Colours::white : juce::Colour (0xff3c3c3c));
        g.setFont (ctx.skin.logo (25.0f));
        g.drawFittedText (text, getLocalBounds().reduced (34, 0), juce::Justification::centred, 1, 0.7f);
    }
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

// The small buttons of the bottom bar (GET, SEND...).
struct ActionButton : juce::Component
{
    ActionButton (Ctx& c, const juce::String& t) : ctx (c), text (t) {}
    Ctx& ctx;
    juce::String text;
    bool lit = false, down = false;
    std::function<void()> onClick;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setGradientFill (juce::ColourGradient (down ? juce::Colour (0xff202328) : juce::Colour (0xff4a4f58), 0, 0,
                                                 down ? juce::Colour (0xff4a4f58) : juce::Colour (0xff202328), 0, r.getHeight(), false));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (lit ? orange : juce::Colours::white);
        g.setFont (ctx.skin.font (18.0f).boldened());
        g.drawText (text, getLocalBounds(), juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        down = false;
        repaint();
        if (contains (e.getPosition()) && onClick) onClick();
    }
};

void drawSection (juce::Graphics& g, Ctx& ctx, juce::Rectangle<int> r, const juce::String& title)
{
    g.setColour (boxBlack);
    g.fillRoundedRectangle (r.toFloat(), 10.0f);
    if (title.isNotEmpty())
    {
        g.setColour (orange);
        g.setFont (ctx.skin.font (28.0f).boldened());
        g.drawText (title, r.removeFromTop (44), juce::Justification::centred);
    }
}

//==============================================================================
// A labelled value for the UTILITIES page: click = menu, drag or wheel = step.

struct ValueRow : Dragger
{
    ValueRow (Ctx& c, Value v) : Dragger (c, std::move (v)) { pixelsForRange = 600.0f; }
    std::function<void (juce::Component*)> onClick;
    bool dragged = false;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds();
        g.setColour (isEnabled() ? juce::Colours::white : juce::Colours::grey);
        g.setFont (ctx.skin.font (22.0f));
        g.drawText (val.label, r.removeFromLeft (r.getWidth() / 2).withTrimmedLeft (16), juce::Justification::centredLeft);
        auto box = r.reduced (4, 6);
        g.setColour (cellGrey);
        g.fillRoundedRectangle (box.toFloat(), 5.0f);
        g.setColour (isEnabled() ? orange : orange.withAlpha (0.35f));
        g.setFont (ctx.skin.font (23.0f));
        g.drawFittedText (isEnabled() && val.valid() ? val.show (val.value()) : juce::String ("-"), box.reduced (8, 0),
                          juce::Justification::centred, 1, 0.6f);
    }
    void mouseDown (const juce::MouseEvent& e) override { dragged = false; if (! onClick) Dragger::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (onClick || std::abs (e.getDistanceFromDragStartY()) < 4) return;
        dragged = true;
        Dragger::mouseDrag (e);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (onClick) { onClick (this); return; }
        Dragger::mouseUp (e);
        if (! dragged && val.valid())
            showValueMenu (ctx, val, this);
    }
    void mouseDoubleClick (const juce::MouseEvent&) override {}
};

//==============================================================================
// BROWSER: the bank (last backup or a file), the presets, load / save.

struct BrowserPage : juce::Component, private juce::Timer
{
    explicit BrowserPage (Ctx& c) : ctx (c)
    {
        for (auto* t : { "LOAD BANK", "SAVE BANK", "BACKUP FROM JP", "LOAD PRESET", "SAVE PRESET", "PRESET FOLDER" })
        {
            auto* b = buttons.add (new ActionButton (ctx, t));
            addAndMakeVisible (b);
        }
        buttons[0]->onClick = [this] { chooseFile (false, true); };
        buttons[1]->onClick = [this] { chooseFile (true, true); };
        buttons[2]->onClick = [this] { ctx.proc.requestBackup(); };
        buttons[3]->onClick = [this] { chooseFile (false, false); };
        buttons[4]->onClick = [this] { chooseFile (true, false); };
        buttons[5]->onClick = [this]
        {
            ctx.proc.getPresetFolder().createDirectory();
            ctx.proc.getPresetFolder().startAsProcess();
        };
        startTimer (1500);
        scanPresets();
    }

    Ctx& ctx;
    juce::OwnedArray<ActionButton> buttons;
    juce::Array<juce::File> presets;
    std::unique_ptr<juce::FileChooser> chooser;
    int hover = -1;   // 0-127 patches, 200-263 performances, 400+ presets

    void timerCallback() override { if (isShowing()) scanPresets(); }
    void scanPresets()
    {
        juce::Array<juce::File> files;
        ctx.proc.getPresetFolder().findChildFiles (files, juce::File::findFiles, false, "*.syx");
        files.sort();
        if (files != presets) { presets = files; repaint(); }
    }

    juce::Rectangle<int> patchArea() const { return { 20, 120, 1440, getHeight() - 140 }; }
    juce::Rectangle<int> perfArea() const { return { 1480, 120, 600, getHeight() - 140 }; }
    juce::Rectangle<int> presetArea() const { return { 2100, 120, getWidth() - 2120, getHeight() - 140 }; }
    juce::Rectangle<int> cell (int item) const
    {
        if (item >= 400)
        {
            auto a = presetArea().withTrimmedTop (44);
            return { a.getX() + 8, a.getY() + (item - 400) * 40, a.getWidth() - 16, 38 };
        }
        const bool perf = item >= 200;
        const int n = perf ? item - 200 : item;
        auto a = (perf ? perfArea() : patchArea()).withTrimmedTop (44).reduced (8, 0);
        const int cols = perf ? 4 : 8, rows = 16;
        const int w = a.getWidth() / cols, h = juce::jmin (54, a.getHeight() / rows);
        return { a.getX() + (n / rows) * w, a.getY() + (n % rows) * h, w - 6, h - 4 };
    }
    int itemAt (juce::Point<int> p) const
    {
        for (int i = 0; i < jp::userPatches; ++i) if (cell (i).contains (p)) return i;
        for (int i = 0; i < jp::userPerformances; ++i) if (cell (200 + i).contains (p)) return 200 + i;
        for (int i = 0; i < presets.size(); ++i) if (cell (400 + i).contains (p)) return 400 + i;
        return -1;
    }

    void resized() override
    {
        int x = 20;
        for (auto* b : buttons)
        {
            const int w = (int) juce::GlyphArrangement::getStringWidth (ctx.skin.font (18.0f).boldened(), b->text) + 36;
            b->setBounds (x, 62, w, 40);
            x += w + 12;
        }
    }

    void paint (juce::Graphics& g) override
    {
        drawSection (g, ctx, getLocalBounds(), {});
        const auto& lib = ctx.proc.getLibrary();
        g.setColour (orange);
        g.setFont (ctx.skin.font (28.0f).boldened());
        g.drawText ("BANK: " + (ctx.proc.getLibrarySource().isEmpty() ? juce::String ("none (press BACKUP or LOAD BANK)") : ctx.proc.getLibrarySource()),
                    20, 14, 1400, 40, juce::Justification::centredLeft);
        g.setFont (ctx.skin.font (20.0f));
        g.setColour (juce::Colours::white.withAlpha (0.7f));
        g.drawText ("Click: load into the part in edit (" + juce::String (ctx.proc.getEditPart() == 0 ? "UPPER" : "LOWER")
                    + "), sent to the temporary area, never written. Right click: write here.",
                    1100, 62, getWidth() - 1120, 40, juce::Justification::centredRight);

        auto header = [&] (juce::Rectangle<int> r, const juce::String& t)
        {
            g.setColour (juce::Colour (0xff1b1c1f));
            g.fillRoundedRectangle (r.toFloat(), 8.0f);
            g.setColour (orange);
            g.setFont (ctx.skin.font (26.0f).boldened());
            g.drawText (t, r.removeFromTop (44), juce::Justification::centred);
        };
        header (patchArea(), "PATCHES (" + juce::String (lib.countPatches()) + ")");
        header (perfArea(), "PERFORMANCES (" + juce::String (lib.countPerfs()) + ")");
        header (presetArea(), "PRESETS");

        auto drawCell = [&] (int item, const juce::String& label, const juce::String& name, bool have)
        {
            auto r = cell (item);
            g.setColour (item == hover ? juce::Colour (0xff3a3d44) : cellGrey);
            g.fillRoundedRectangle (r.toFloat(), 4.0f);
            g.setColour (orange);
            g.setFont (ctx.skin.font (18.0f));
            auto lr = r.removeFromLeft (label.isEmpty() ? 6 : 52);
            g.drawText (label, lr, juce::Justification::centred);
            g.setColour (have ? juce::Colours::white : juce::Colours::grey);
            g.setFont (ctx.skin.font (20.0f));
            g.drawFittedText (have ? name : juce::String ("-"), r.withTrimmedRight (4), juce::Justification::centredLeft, 1, 0.6f);
        };
        for (int n = 0; n < jp::userPatches; ++n)
            drawCell (n, jp::patchLabel (n), jp::nameOf (lib.patches[(size_t) n].data()), lib.hasPatch (n));
        for (int n = 0; n < jp::userPerformances; ++n)
            drawCell (200 + n, jp::perfLabel (n), jp::nameOf (lib.perfs[(size_t) n].common.data()), lib.hasPerf (n));
        for (int i = 0; i < presets.size() && cell (400 + i).getBottom() < presetArea().getBottom(); ++i)
            drawCell (400 + i, {}, presets[i].getFileNameWithoutExtension(), true);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = itemAt (e.getPosition());
        if (h != hover) { hover = h; repaint(); }
    }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int item = itemAt (e.getPosition());
        if (item < 0)
            return;
        auto& proc = ctx.proc;
        if (e.mods.isPopupMenu() && item < 400)
        {
            const bool perf = item >= 200;
            const int n = perf ? item - 200 : item;
            juce::PopupMenu m;
            m.addItem (perf ? "Load this performance" : "Load into the part in edit", [&proc, perf, n]
                       { perf ? proc.loadLibraryPerformance (n) : proc.loadLibraryPatch (n); });
            m.addSeparator();
            const auto what = perf ? "the performance in edit" : juce::String ("the patch in edit (") + (proc.getEditPart() == 0 ? "UPPER" : "LOWER") + ")";
            const auto where = perf ? juce::String (jp::perfLabel (n)) : juce::String (jp::patchLabel (n));
            m.addItem ("Write " + what + " to " + where + "...", [this, perf, n, what, where]
            {
                confirmWrite (perf, n, what, where);
            });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
            return;
        }
        if (item >= 400)
            proc.loadPreset (presets[item - 400]);
        else if (item >= 200)
            proc.loadLibraryPerformance (item - 200);
        else
            proc.loadLibraryPatch (item);
    }

    void confirmWrite (bool perf, int n, const juce::String& what, const juce::String& where)
    {
        auto& proc = ctx.proc;
        juce::NativeMessageBox::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Write to the JP-8000",
            "Store " + what + " in user memory " + where + "?\nThe slot is read first and its old contents are kept in \"Before write\".",
            this, juce::ModalCallbackFunction::create ([&proc, perf, n] (int r)
            {
                if (r != 0)
                    perf ? proc.writePerformance (n) : proc.writePatch (n);
            }));
    }

    void chooseFile (bool save, bool bank)
    {
        auto& proc = ctx.proc;
        auto folder = bank ? proc.getBankFolder() : proc.getPresetFolder();
        folder.createDirectory();
        auto start = save ? folder.getChildFile (juce::File::createLegalFileName (bank ? "JP-8000 bank.syx"
                                                                                       : proc.getPatchName (proc.getEditPart()).trim() + ".syx"))
                          : folder;
        chooser = std::make_unique<juce::FileChooser> (save ? (bank ? "Save the bank" : "Save the patch in edit") : (bank ? "Load a bank" : "Load a preset"),
                                                       start, bank && ! save ? "*.syx;*.mid" : "*.syx");
        const int chooserFlags = (save ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
                                : juce::FileBrowserComponent::openMode) | juce::FileBrowserComponent::canSelectFiles;
        chooser->launchAsync (chooserFlags, [this, save, bank] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == juce::File())
                return;
            auto& p = ctx.proc;
            if (save)
            {
                const auto out = f.withFileExtension (".syx");
                const bool ok = bank ? p.saveBank (out) : p.savePreset (out);
                ctx.lcd (ok ? "SAVED" : "NOT SAVED", out.getFileNameWithoutExtension(), 2500.0);
            }
            else
                bank ? p.loadBank (f) : p.loadPreset (f);
            scanPresets();
            repaint();
        });
    }
};

//==============================================================================
// UTILITIES: system area, performance settings, patch extras, editor settings.

struct UtilitiesPage : juce::Component
{
    explicit UtilitiesPage (Ctx& c) : ctx (c)
    {
        auto& proc = ctx.proc;
        auto param = [&] (const char* id, int section)
        {
            auto v = Value::forParam (proc, JpProcessor::paramIndex (id));
            if (jp::params[JpProcessor::paramIndex (id)].area == jp::Area::system)
                v.enabled = [&proc] { return proc.isSystemKnown(); };
            static const std::map<juce::String, juce::String> shortLabels {
                { "PerformanceControlChannel", "PERF CTRL CH" }, { "PatternTriggerQuantize", "PATTERN TRIG QUANT." },
                { "Lfo2DepthSelect", "LFO2 DEPTH SELECT" }, { "MorphBendAssign", "MORPH BEND ASSIGN" },
                { "IndividualTriggerSourceNote", "TRIGGER SOURCE NOTE" } };
            if (auto it = shortLabels.find (id); it != shortLabels.end())
                v.label = it->second;
            add (section, v);
        };
        for (auto* id : { "MidiSync", "LocalSwitch", "PowerUpMode", "TxRxEditMode", "TxRxEditSwitch", "TxRxProgramChange",
                          "PerformanceControlChannel", "RemoteControlChannel", "MasterTune", "KeyboardShift", "RibbonRelative",
                          "RibbonHold", "PatternTriggerQuantize", "MotionRestart", "MotionSet" })
            param (id, 0);
        for (auto* id : { "KeyMode", "SplitPoint", "PartDetune", "OutputAssign", "voiceAssignKeyboard", "IndividualTriggerSwitch",
                          "IndividualTriggerDestination", "IndividualTriggerSourceChannel", "IndividualTriggerSourceNote" })
            param (id, 1);
        for (auto* id : { "Lfo2DepthSelect", "MorphBendAssign", "VelocitySwitch", "PartTranspose", "LFO1Sync" })
            param (id, 2);

        // Editor settings
        {
            Value v; v.label = "MIDI OUT"; v.get = [] { return 0; };
            v.text = [&proc] (int) { return proc.getOutputPortName().isEmpty() ? juce::String ("not connected") : proc.getOutputPortName(); };
            add (3, v)->onClick = [this] (juce::Component* t) { portMenu (true, t); };
            v.label = "MIDI IN";
            v.text = [&proc] (int) { return proc.getInputPortName().isEmpty() ? juce::String ("not connected") : proc.getInputPortName(); };
            add (3, v)->onClick = [this] (juce::Component* t) { portMenu (false, t); };
        }
        {
            Value v; v.label = "DEVICE ID"; v.min = 17; v.max = 32; v.def = 17;
            v.get = [&proc] { return proc.getDeviceId(); };
            v.set = [&proc] (int x) { proc.setDeviceId (x); };
            add (3, v);
        }
        {
            Value v; v.label = "MODEL"; v.min = 0; v.max = 1;
            v.get = [&proc] { return (int) proc.getModel(); };
            v.set = [&proc] (int x) { proc.setModel ((jp::Model) x); };
            v.text = [] (int x) { return juce::String (x == 0 ? "JP-8000" : "JP-8080"); };
            add (3, v);
        }
        {
            Value v; v.label = "TOTAL RECALL"; v.min = 0; v.max = 1;
            v.get = [&proc] { return proc.getTotalRecall() ? 1 : 0; };
            v.set = [&proc] (int x) { proc.setTotalRecall (x != 0); };
            v.text = [] (int x) { return juce::String (x ? "ON (sends on load)" : "OFF"); };
            add (3, v);
        }
        {
            Value v; v.label = "FOLLOW PROG CHANGE"; v.min = 0; v.max = 1;
            v.get = [&proc] { return proc.getFollowProgramChange() ? 1 : 0; };
            v.set = [&proc] (int x) { proc.setFollowProgramChange (x != 0); };
            v.text = [] (int x) { return juce::String (x ? "ON (one GET)" : "OFF"); };
            add (3, v);
        }
        readSystem = std::make_unique<ActionButton> (ctx, "READ SYSTEM");
        readSystem->onClick = [&proc] { proc.requestSystem(); };
        addAndMakeVisible (*readSystem);
        openFolder = std::make_unique<ActionButton> (ctx, "DATA FOLDER");
        openFolder->onClick = [&proc] { proc.getDataFolder().createDirectory(); proc.getDataFolder().startAsProcess(); };
        addAndMakeVisible (*openFolder);
    }

    Ctx& ctx;
    std::array<juce::OwnedArray<ValueRow>, 4> rows;
    std::unique_ptr<ActionButton> readSystem, openFolder;
    static constexpr const char* titles[4] = { "SYSTEM", "PERFORMANCE", "PATCH (PART IN EDIT)", "EDITOR" };

    ValueRow* add (int section, Value v)
    {
        auto* r = rows[(size_t) section].add (new ValueRow (ctx, std::move (v)));
        addAndMakeVisible (r);
        return r;
    }

    void portMenu (bool output, juce::Component* target)
    {
        auto& proc = ctx.proc;
        juce::PopupMenu m;
        const auto devices = output ? juce::MidiOutput::getAvailableDevices() : juce::MidiInput::getAvailableDevices();
        const auto current = output ? proc.getOutputPortName() : proc.getInputPortName();
        m.addItem (juce::PopupMenu::Item ("None").setTicked (current.isEmpty()).setAction ([&proc, output]
                   { output ? proc.setOutputPort ({}) : proc.setInputPort ({}); }));
        for (const auto& d : devices)
        {
            const auto id = d.identifier;
            m.addItem (juce::PopupMenu::Item (d.name).setTicked (d.name == current).setAction ([&proc, output, id]
                       { output ? proc.setOutputPort (id) : proc.setInputPort (id); }));
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target));
    }

    juce::Rectangle<int> sectionBounds (int s) const
    {
        const int w = (getWidth() - 50) / 4;
        return { 10 + s * (w + 10), 10, w, getHeight() - 20 };
    }

    void resized() override
    {
        for (int s = 0; s < 4; ++s)
        {
            auto r = sectionBounds (s).reduced (10, 0).withTrimmedTop (56);
            for (auto* row : rows[(size_t) s])
                row->setBounds (r.removeFromTop (60));
            if (s == 0)
                readSystem->setBounds (r.removeFromTop (60).reduced (60, 10));
            if (s == 3)
                openFolder->setBounds (r.removeFromTop (60).reduced (60, 10));
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff2a3f5e));
        g.fillAll();
        for (int s = 0; s < 4; ++s)
            drawSection (g, ctx, sectionBounds (s), titles[s]);
        if (! ctx.proc.isSystemKnown())
        {
            g.setColour (juce::Colours::white.withAlpha (0.7f));
            g.setFont (ctx.skin.font (20.0f));
            auto r = sectionBounds (0).reduced (20, 0);
            g.drawFittedText ("Press READ SYSTEM: the settings are read from the JP-8000, each change is sent at once.",
                              r.removeFromBottom (110), juce::Justification::centred, 3);
        }
    }

    void refresh()
    {
        for (auto& section : rows)
            for (auto* r : section)
                r->refresh();
        repaint();
    }
};

//==============================================================================
// MIDI monitor

struct MonitorPage : juce::Component
{
    explicit MonitorPage (Ctx& c) : ctx (c)
    {
        text.setMultiLine (true);
        text.setReadOnly (true);
        text.setScrollbarsShown (true);
        text.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 22.0f, juce::Font::plain)));
        text.setColour (juce::TextEditor::backgroundColourId, boxBlack);
        text.setColour (juce::TextEditor::textColourId, lcdGreen);
        text.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (text);
    }
    Ctx& ctx;
    juce::TextEditor text;
    int lastCount = -1;
    juce::String lastLine;
    void resized() override { text.setBounds (getLocalBounds().reduced (20).withTrimmedTop (50)); }
    void paint (juce::Graphics& g) override { drawSection (g, ctx, getLocalBounds(), "MIDI MONITOR (last 300 messages)"); }
    void refresh()
    {
        const auto lines = ctx.proc.getMonitor();
        if (lines.size() == lastCount && (lines.isEmpty() || lines[lines.size() - 1] == lastLine))
            return;
        lastCount = lines.size();
        lastLine = lines.isEmpty() ? juce::String() : lines[lines.size() - 1];
        text.setText (lines.joinIntoString ("\n"), false);
        text.moveCaretToEnd();
    }
};
} // namespace

//==============================================================================
// The panel

class JpPanel : public juce::Component
{
public:
    explicit JpPanel (JpProcessor& p) : ctx { p, {}, {}, {}, 0.0, {} }
    {
        setOpaque (true);
        auto& proc = ctx.proc;
        for (const auto& it : jpskin::items)
        {
            const juce::String kind (it.kind), param (paramFor (it.param)), id (it.id);
            const auto bounds = juce::Rectangle<float> (it.x, it.y, it.w, it.h).toNearestInt();
            const int idx = JpProcessor::paramIndex (param);
            auto v = Value::forParam (proc, idx);
            Control* c = nullptr;
            if (kind == "knob")
            {
                if (param == "MasterVolume")
                    v = {};   // no such value on the JP-8000
                c = new SkinKnob (ctx, v);
                c->setBounds (bounds.withSize (160, 160));
                if (! v.valid())
                    c->setTooltip ("Volume is not available over MIDI on the JP-8000");
            }
            else if (kind == "slider")
            {
                c = new SkinSlider (ctx, v);
                c->setBounds (bounds);
            }
            else if (kind == "button" && it.valueOn >= 0)
            {
                c = new LedRow (ctx, v, it.valueOn, juce::String (it.cls).contains ("ledRed2"));
                c->setBounds (bounds);
            }
            else if (kind == "button" && id == "partUpper") { partButton (0, bounds); continue; }
            else if (kind == "button" && id == "partLower") { partButton (1, bounds); continue; }
            else if (kind == "button" && (id == "btDec" || id == "btInc"))
            {
                auto* b = pushes.add (new PushButton (ctx, false));
                const int delta = id == "btDec" ? -1 : 1;
                b->onClick = [this, delta] { ctx.proc.stepProgram (delta, perfMode); };
                b->setBounds (bounds);
                addAndMakeVisible (b);
                continue;
            }
            else if (kind == "button" && id == "btMenu")
            {
                auto* b = pushes.add (new PushButton (ctx, true));
                b->onClick = [this, b] { showMenu (b); };
                b->setBounds (bounds);
                addAndMakeVisible (b);
                continue;
            }
            else if (kind == "button" && id == "btPerfPatch")
            {
                auto* b = new LedButton (ctx, {}, LedButton::black);
                b->lit = [this] { return perfMode; };
                b->onClick = [this] { perfMode = ! perfMode; ctx.lcd ("DEC / INC", perfMode ? "PERFORMANCE" : "PATCH"); };
                c = b;
                c->setBounds (bounds);
            }
            else if (kind == "button" && juce::String (it.cls).contains ("btTab"))
                continue;   // drawn as three tabs below
            else if (kind == "button")
            {
                if (! v.valid())
                {
                    auto* b = new LedButton (ctx, {}, LedButton::black);   // velocity / control assign indicators
                    b->lit = [] { return false; };
                    b->onClick = [] {};
                    b->setTooltip ("Assign indicator: lights on the JP-8000 only");
                    c = b;
                }
                else
                    c = new LedButton (ctx, v, LedButton::black);
                c->setBounds (bounds);
            }
            else if (kind == "combo" && param == "MidiChannel")
            {
                const int part = bounds.getY() < 160 ? 0 : 1;
                Value pv = Value::forParam (proc, idx);
                pv.label = part == 0 ? "UPPER MIDI CH" : "LOWER MIDI CH";
                pv.get = [&proc, part] { return proc.getPartValue (part, 2); };
                pv.set = [&proc, part] (int x) { proc.setPartValue (part, 2, x); };
                pv.gesture = nullptr;
                c = new Combo (ctx, pv);
                c->setBounds (bounds);
            }
            else if (kind == "combo" && id == "romselector")
            {
                ports = std::make_unique<TextBox> (ctx, 28.0f, juce::Justification::centredLeft);
                ports->setBounds (bounds.withWidth (240));
                addAndMakeVisible (*ports);
                continue;
            }
            else if (kind == "combo")
            {
                c = new Combo (ctx, v);
                c->setBounds (bounds);
            }
            else if (kind == "text" && id.startsWith ("patchNameText"))
            {
                auto* t = new TextBox (ctx, 26.0f, juce::Justification::centredLeft);
                t->setBounds (bounds.withWidth (240));
                names[id.endsWith ("Upper") ? 0 : 1].reset (t);
                addAndMakeVisible (t);
                continue;
            }
            else if (kind == "text" && id == "lcd")
            {
                lcd = std::make_unique<Lcd> (ctx);
                lcd->setBounds (bounds);
                addAndMakeVisible (*lcd);
                continue;
            }
            else if (kind == "text" && bounds.getX() < 400)
            {
                version = std::make_unique<TextBox> (ctx, 28.0f, juce::Justification::centredLeft);
                version->setBounds (bounds.withHeight (30).translated (0, -2));
                version->set ("0.1");
                addAndMakeVisible (*version);
                continue;
            }
            else if (kind == "text")
            {
                model = std::make_unique<TextBox> (ctx, 28.0f, juce::Justification::centredLeft);
                model->setBounds (bounds.withSize (200, 30).translated (0, -2));
                addAndMakeVisible (*model);
                continue;
            }
            if (c != nullptr)
            {
                controls.add (c);
                addAndMakeVisible (c);
            }
        }

        // Names: double click renames the patch (of the part in edit).
        for (int part = 0; part < 2; ++part)
            if (names[part] != nullptr)
            {
                names[part]->setInterceptsMouseClicks (true, false);
                names[part]->addMouseListener (this, false);
            }

        const char* tabNames[] = { "MAIN", "BROWSER", "UTILITIES" };
        for (int i = 0; i < 3; ++i)
        {
            auto* t = tabs.add (new Tab (ctx, tabNames[i]));
            t->setBounds (154 + i * 176, 182, 200, 91);
            t->onClick = [this, i] { showPage (i); };
            addAndMakeVisible (t);
        }

        const char* actionNames[] = { "GET", "SEND", "UNDO", "WRITE", "BACKUP", "MIDI MON" };
        int x = 1185;
        for (int i = 0; i < 6; ++i)
        {
            auto* b = actions.add (new ActionButton (ctx, actionNames[i]));
            const int w = (int) juce::GlyphArrangement::getStringWidth (ctx.skin.font (18.0f).boldened(), actionNames[i]) + 22;
            b->setBounds (x, 1414, w, 30);
            x += w + 6;
            addAndMakeVisible (b);
        }
        actions[0]->onClick = [&proc] { proc.requestGet(); };
        actions[1]->onClick = [&proc] { proc.sendToUnit(); };
        actions[2]->onClick = [&proc] { proc.undoEdits(); };
        actions[3]->onClick = [this] { writeMenu (actions[3]); };
        actions[4]->onClick = [this]
        {
            juce::NativeMessageBox::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Backup",
                "Read the 128 user patches and 64 performances from the JP-8000 into a backup file?\n"
                "It takes about a minute: do not play or touch the unit meanwhile.",
                this, juce::ModalCallbackFunction::create ([this] (int r) { if (r != 0) ctx.proc.requestBackup(); }));
        };
        actions[5]->onClick = [this] { monitor->setVisible (! monitor->isVisible()); actions[5]->lit = monitor->isVisible(); actions[5]->repaint(); };

        const auto pageBounds = juce::Rectangle<int> (170, 278, 2432, 1112);
        browser = std::make_unique<BrowserPage> (ctx);
        utilities = std::make_unique<UtilitiesPage> (ctx);
        monitor = std::make_unique<MonitorPage> (ctx);
        for (juce::Component* pg : { (juce::Component*) browser.get(), (juce::Component*) utilities.get(), (juce::Component*) monitor.get() })
        {
            pg->setBounds (pageBounds);
            addChildComponent (pg);
        }
        showPage (0);
        refresh();
    }

    void showPage (int i)
    {
        page = i;
        for (int t = 0; t < tabs.size(); ++t)
        {
            tabs[t]->active = t == i;
            tabs[t]->repaint();
        }
        browser->setVisible (i == 1);
        utilities->setVisible (i == 2);
        if (i == 2 && ! ctx.proc.isSystemKnown() && ctx.proc.isOutputOpen() && ctx.proc.isInputOpen())
            ctx.proc.requestSystem();
        monitor->setVisible (false);
        actions[5]->lit = false;
        actions[5]->repaint();
    }

    void paint (juce::Graphics& g) override
    {
        // The fixed artwork, rendered once at the size it takes on screen.
        const int pw = juce::jlimit (200, ctx.skin.panel.getWidth() * 2, juce::roundToInt ((float) getWidth() * physicalScale (g)));
        if (background.getWidth() != pw)
        {
            const float s = (float) pw / (float) getWidth();
            background = juce::Image (juce::Image::RGB, pw, juce::roundToInt ((float) getHeight() * s), false);
            juce::Graphics bg (background);
            bg.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            bg.addTransform (juce::AffineTransform::scale (s));
            paintArtwork (bg);
        }
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImage (background, getLocalBounds().toFloat());
        // Oscillator labels of the selected waveforms.
        if (page == 0)
        {
            g.setColour (juce::Colours::white);
            g.setFont (ctx.skin.font (18.0f));
            for (const auto& l : jpskin::oscLabels)
                if ((l.osc == 1 && l.wave == waves[0]) || (l.osc == 2 && l.wave == waves[1]))
                    g.drawFittedText (juce::String (l.text).replace ("- ", "-\n"), juce::Rectangle<float> (l.x, l.y, l.w, l.h).toNearestInt(),
                                      juce::Justification::centred, 2, 0.8f);
        }
    }

    void paintArtwork (juce::Graphics& g)
    {
        g.drawImageAt (ctx.skin.panel, 0, 0);
        // One bay for the three tabs (the skin has two holes for two tabs).
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (170.0f, 194.0f, 522.0f, 68.0f, 6.0f);
        // Logo (the JE-8086 one is covered in the panel image).
        g.setFont (ctx.skin.logo (92.0f));
        g.setColour (juce::Colour (0xff7a2a00));
        g.drawText ("JP-8000", 170, 55, 700, 90, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffff6a13));
        g.drawText ("JP-8000", 170, 52, 700, 90, juce::Justification::centredLeft);
        g.setColour (juce::Colours::white);
        g.setFont (ctx.skin.font (29.0f));
        g.drawText ("HARDWARE EDITOR & LIBRARIAN", 176, 140, 560, 36, juce::Justification::centredLeft);
    }

    void refresh()
    {
        auto& proc = ctx.proc;
        for (auto* c : controls)
            c->refresh();
        for (auto* b : partButtons)
            b->refresh();
        for (int part = 0; part < 2; ++part)
            if (names[part] != nullptr)
            {
                const auto pv = proc.getPartValue (part, 0), pn = proc.getPartValue (part, 1);
                const juce::String where = pv == 0 ? "P" : pv == 1 ? "U:" + juce::String (jp::patchLabel (pn & 127))
                                                     : pv == 2 ? "P:" + juce::String (jp::patchLabel (pn & 127)) : "C:" + juce::String (jp::patchLabel (pn & 127));
                names[part]->set ((proc.isSoundKnown() ? where + " " : juce::String()) + proc.getPatchName (part));
                names[part]->colour = part == proc.getEditPart() ? orange : orange.withAlpha (0.55f);
            }
        if (ports != nullptr)
            ports->set (proc.isOutputOpen() ? juce::String::fromUTF8 ("JP-8000 \xc2\xb7 ID ") + juce::String (proc.getDeviceId())
                                          : juce::String ("NO MIDI PORT: MENU"));
        if (model != nullptr)
            model->set (proc.getModel() == jp::Model::jp8000 ? "JP-8000" : "JP-8080");
        if (utilities->isVisible())
            utilities->refresh();
        if (browser->isVisible())
            browser->repaint();
        // Oscillator labels: only when a waveform changed.
        const int w1 = proc.getValue (JpProcessor::paramIndex ("Osc1Waveform"));
        const int w2 = proc.getValue (JpProcessor::paramIndex ("Osc2Waveform"));
        if (w1 != waves[0] || w2 != waves[1])
        {
            waves = { w1, w2 };
            for (const auto& l : jpskin::oscLabels)
                repaint (juce::Rectangle<float> (l.x, l.y, l.w, l.h).toNearestInt().expanded (4));
        }
    }

    void tick()
    {
        auto& proc = ctx.proc;
        const auto st = proc.takeStatus();
        if (st.isNotEmpty())
            ctx.lcd ("", st, 4000.0);
        for (auto* c : controls)
            c->refresh();
        const double t = juce::Time::getMillisecondCounterHiRes();
        if (proc.isBusy() && proc.getBackupProgress() > 0.0f)
            lcd->set ("BACKUP " + juce::String (juce::roundToInt (proc.getBackupProgress() * 100.0f)) + "%", "do not play", false);
        else if (t < ctx.lcdUntilMs)
            lcd->set (ctx.lcdTop, ctx.lcdBottom, ctx.lcdTop.isEmpty());
        else
            lcd->set ("PERF " + proc.getPerformanceName(),
                      juce::String (proc.getEditPart() == 0 ? "U " : "L ") + proc.getPatchName (proc.getEditPart()), false);
        if (monitor->isVisible())
            monitor->refresh();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        for (int part = 0; part < 2; ++part)
            if (names[part] != nullptr && e.eventComponent == names[part].get())
                renamePatch (part);
    }

private:
    Ctx ctx;
    juce::OwnedArray<Control> controls;
    juce::OwnedArray<LedButton> partButtons;
    juce::OwnedArray<PushButton> pushes;
    juce::OwnedArray<Tab> tabs;
    juce::OwnedArray<ActionButton> actions;
    std::unique_ptr<TextBox> names[2], ports, version, model;
    std::unique_ptr<Lcd> lcd;
    std::unique_ptr<BrowserPage> browser;
    std::unique_ptr<UtilitiesPage> utilities;
    std::unique_ptr<MonitorPage> monitor;
    std::unique_ptr<juce::AlertWindow> renameWindow;
    bool perfMode = false;
    int page = 0;
    std::array<int, 2> waves { -1, -1 };
    juce::Image background;

    void partButton (int part, juce::Rectangle<int> bounds)
    {
        auto* b = partButtons.add (new LedButton (ctx, {}, LedButton::white));
        b->lit = [this, part] { return ctx.proc.getEditPart() == part; };
        b->onClick = [this, part]
        {
            ctx.proc.setEditPart (part);
            ctx.lcd ("PANEL SELECT", part == 0 ? "UPPER" : "LOWER");
            refresh();
        };
        b->setBounds (bounds);
        addAndMakeVisible (b);
    }

    void renamePatch (int part)
    {
        ctx.proc.setEditPart (part);
        renameWindow = std::make_unique<juce::AlertWindow> ("Patch name", "Name of the " + juce::String (part == 0 ? "UPPER" : "LOWER")
                                                                             + " patch (16 characters, sent at once)", juce::MessageBoxIconType::NoIcon);
        renameWindow->addTextEditor ("name", ctx.proc.getPatchName (part));
        if (auto* te = renameWindow->getTextEditor ("name"))
            te->setInputRestrictions (16);
        renameWindow->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        renameWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        renameWindow->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int r)
        {
            if (r == 1 && renameWindow != nullptr)
                ctx.proc.setPatchName (renameWindow->getTextEditorContents ("name"));
            refresh();
        }), false);
    }

    void writeMenu (juce::Component* target)
    {
        auto& proc = ctx.proc;
        juce::PopupMenu m, patchesA, patchesB, perfs;
        const auto& lib = proc.getLibrary();
        auto label = [&lib] (int n) { return juce::String (jp::patchLabel (n)) + (lib.hasPatch (n) ? "  " + juce::String (jp::nameOf (lib.patches[(size_t) n].data())) : juce::String()); };
        for (int n = 0; n < 64; ++n)
        {
            patchesA.addItem (label (n), [this, n] { confirmWrite (false, n); });
            patchesB.addItem (label (64 + n), [this, n] { confirmWrite (false, 64 + n); });
        }
        for (int n = 0; n < jp::userPerformances; ++n)
            perfs.addItem (juce::String (jp::perfLabel (n)) + (lib.hasPerf (n) ? "  " + juce::String (jp::nameOf (lib.perfs[(size_t) n].common.data())) : juce::String()),
                           [this, n] { confirmWrite (true, n); });
        const auto part = juce::String (proc.getEditPart() == 0 ? "UPPER" : "LOWER");
        m.addSectionHeader ("Write the patch in edit (" + part + ")");
        m.addSubMenu ("User bank A", patchesA);
        m.addSubMenu ("User bank B", patchesB);
        m.addSectionHeader ("Write the whole performance");
        m.addSubMenu ("User performances", perfs);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target));
    }

    void confirmWrite (bool perf, int n)
    {
        auto& proc = ctx.proc;
        const auto where = perf ? "performance " + juce::String (jp::perfLabel (n)) : "patch " + juce::String (jp::patchLabel (n));
        juce::NativeMessageBox::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Write to the JP-8000",
            "Store " + juce::String (perf ? "the performance in edit" : "the patch in edit") + " in user memory as " + where
                + "?\nThe slot is read first and its old contents are kept in \"Before write\".",
            this, juce::ModalCallbackFunction::create ([&proc, perf, n] (int r)
            {
                if (r != 0)
                    perf ? proc.writePerformance (n) : proc.writePatch (n);
            }));
    }

    void showMenu (juce::Component* target)
    {
        auto& proc = ctx.proc;
        juce::PopupMenu m, outs, ins, ids, models;
        outs.addItem (juce::PopupMenu::Item ("None").setTicked (! proc.isOutputOpen()).setAction ([&proc] { proc.setOutputPort ({}); }));
        for (const auto& d : juce::MidiOutput::getAvailableDevices())
        {
            const auto id = d.identifier;
            outs.addItem (juce::PopupMenu::Item (d.name).setTicked (d.name == proc.getOutputPortName()).setAction ([&proc, id] { proc.setOutputPort (id); }));
        }
        ins.addItem (juce::PopupMenu::Item ("None").setTicked (! proc.isInputOpen()).setAction ([&proc] { proc.setInputPort ({}); }));
        for (const auto& d : juce::MidiInput::getAvailableDevices())
        {
            const auto id = d.identifier;
            ins.addItem (juce::PopupMenu::Item (d.name).setTicked (d.name == proc.getInputPortName()).setAction ([&proc, id] { proc.setInputPort (id); }));
        }
        for (int i = 17; i <= 32; ++i)
            ids.addItem (juce::PopupMenu::Item (juce::String (i)).setTicked (i == proc.getDeviceId()).setAction ([&proc, i] { proc.setDeviceId (i); }));
        models.addItem (juce::PopupMenu::Item ("JP-8000").setTicked (proc.getModel() == jp::Model::jp8000).setAction ([&proc] { proc.setModel (jp::Model::jp8000); }));
        models.addItem (juce::PopupMenu::Item ("JP-8080").setTicked (proc.getModel() == jp::Model::jp8080).setAction ([&proc] { proc.setModel (jp::Model::jp8080); }));
        m.addSubMenu ("MIDI output: " + (proc.getOutputPortName().isEmpty() ? juce::String ("none") : proc.getOutputPortName()), outs);
        m.addSubMenu ("MIDI input: " + (proc.getInputPortName().isEmpty() ? juce::String ("none") : proc.getInputPortName()), ins);
        m.addSubMenu ("Device ID: " + juce::String (proc.getDeviceId()), ids);
        m.addSubMenu ("Model", models);
        m.addSeparator();
        m.addItem (juce::PopupMenu::Item ("Total recall (send the project sound on load)").setTicked (proc.getTotalRecall())
                       .setAction ([&proc] { proc.setTotalRecall (! proc.getTotalRecall()); }));
        m.addItem (juce::PopupMenu::Item ("Follow program changes from the JP (one GET)").setTicked (proc.getFollowProgramChange())
                       .setAction ([&proc] { proc.setFollowProgramChange (! proc.getFollowProgramChange()); }));
        m.addSeparator();
        m.addItem ("Utilities page", [this] { showPage (2); });
        m.addItem ("Open the data folder", [&proc] { proc.getDataFolder().createDirectory(); proc.getDataFolder().startAsProcess(); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target));
    }
};

//==============================================================================

JpEditor::JpEditor (JpProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    panel = std::make_unique<JpPanel> (proc);
    panel->setBounds (0, 0, panelWidth, panelHeight);
    addAndMakeVisible (*panel);
    constrainer.setFixedAspectRatio ((double) panelWidth / (double) panelHeight);
    constrainer.setSizeLimits (900, juce::roundToInt (900.0 * panelHeight / panelWidth), panelWidth, panelHeight);
    setConstrainer (&constrainer);
    setResizable (true, true);
    const int w = juce::jlimit (900, panelWidth, proc.getEditorWidth());
    setSize (w, juce::roundToInt ((double) w * panelHeight / panelWidth));
    proc.addChangeListener (this);
    startTimerHz (30);
}

JpEditor::~JpEditor()
{
    proc.removeChangeListener (this);
}

void JpEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colours::black); }

void JpEditor::resized()
{
    const float s = (float) getWidth() / (float) panelWidth;
    panel->setTransform (juce::AffineTransform::scale (s));
    proc.setEditorWidth (getWidth());
}

void JpEditor::changeListenerCallback (juce::ChangeBroadcaster*) { panel->refresh(); }

void JpEditor::timerCallback() { panel->tick(); }
