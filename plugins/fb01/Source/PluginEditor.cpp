#include "PluginEditor.h"

namespace
{
// Colours from photos of the unit: black case, amber backlit display, key stripes.
const juce::Colour caseBlack (0xff1c1d20);
const juce::Colour frontBlack (0xff151618);
const juce::Colour face (0xff232428);
const juce::Colour section (0xff2a2b30);
const juce::Colour line (0xff4a4c52);
const juce::Colour textWhite (0xffeeeeea);
const juce::Colour textDim (0xff9a9ca3);
const juce::Colour amber (0xffff9a2e);
const juce::Colour amberDim (0xff5a2c08);
const juce::Colour lcdBack (0xff2a1206);
const juce::Colour stripeGreen (0xff3fa56a);
const juce::Colour stripeWhite (0xffe8e8e8);
const juce::Colour stripeBlue (0xff3d8fe0);

const char* const keyNames[8] = { "SYSTEM\nSET UP", "INST\nSELECT", "DATA ENTRY\n-1/NO", "DATA ENTRY\n+1/YES",
                                  "INST\nASSIGN", "INST\nFUNCTION", "VOICE\nFUNCTION", "VOICE\nSELECT" };

juce::String noteName (int n)
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[n % 12]) + juce::String (n / 12 - 2);
}

juce::String opId (int op, const char* key) { return "op" + juce::String (op + 1) + "_" + key; }

// Algorithm charts as boxes: positions in a 72 x 56 cell for OP4, OP3, OP2, OP1, and the links.
struct AlgDraw { float p[4][2]; int links[4][2]; int numLinks; };
const AlgDraw algDraw[8] = {
    { { { 36, 8 }, { 36, 20 }, { 36, 32 }, { 36, 44 } }, { { 0, 1 }, { 1, 2 }, { 2, 3 } }, 3 },
    { { { 26, 14 }, { 46, 14 }, { 36, 30 }, { 36, 44 } }, { { 0, 2 }, { 1, 2 }, { 2, 3 } }, 3 },
    { { { 26, 14 }, { 46, 8 }, { 46, 26 }, { 36, 44 } }, { { 0, 3 }, { 1, 2 }, { 2, 3 } }, 3 },
    { { { 26, 8 }, { 26, 26 }, { 46, 26 }, { 36, 44 } }, { { 0, 1 }, { 1, 3 }, { 2, 3 } }, 3 },
    { { { 22, 26 }, { 22, 44 }, { 50, 26 }, { 50, 44 } }, { { 0, 1 }, { 2, 3 } }, 2 },
    { { { 36, 24 }, { 16, 44 }, { 36, 44 }, { 56, 44 } }, { { 0, 1 }, { 0, 2 }, { 0, 3 } }, 3 },
    { { { 16, 26 }, { 16, 44 }, { 36, 44 }, { 56, 44 } }, { { 0, 1 } }, 1 },
    { { { 10, 44 }, { 28, 44 }, { 46, 44 }, { 64, 44 } }, {}, 0 },
};

// Body layout (design coordinates).
constexpr int bodyY = 180;
constexpr int barY = Fb01Panel::designHeight - 48;
constexpr int opX0 = 364, opW = 286, opGap = 10;
int opX (int op) { return opX0 + op * (opW + opGap); }   // OP4 is drawn first, at the left
int opColumn (int op) { return 3 - op; }

struct InstColumn { const char* title; int width; };
const InstColumn instColumns[] = {
    { "INST", 40 }, { "NOTES", 54 }, { "CH", 50 }, { "BANK", 50 }, { "VOICE", 50 }, { "NAME", 96 }, { "LOW", 62 },
    { "HIGH", 62 }, { "OCT", 50 }, { "DETUNE", 60 }, { "LEVEL", 56 }, { "PAN", 56 }, { "LFO", 50 }, { "MODE", 62 },
    { "P.BEND", 56 }, { "PORTA", 56 }, { "PMD CTRL", 78 },
};
int instColumnX (int c)
{
    int x = 370;
    for (int i = 0; i < c; ++i) x += instColumns[i].width + 6;
    return x;
}
constexpr int instRowY0 = 596, instRowH = 27;
} // namespace

//==============================================================================
Fb01LookAndFeel::Fb01LookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1d1e21));
    setColour (juce::ComboBox::textColourId, textWhite);
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff444444));
    setColour (juce::ComboBox::arrowColourId, amber);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1d1e21));
    setColour (juce::PopupMenu::textColourId, textWhite);
    setColour (juce::PopupMenu::headerTextColourId, amber);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, amberDim);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff1d1e21));
    setColour (juce::TooltipWindow::textColourId, textWhite);
    setColour (juce::TooltipWindow::outlineColourId, line);
    setColour (juce::TextEditor::backgroundColourId, lcdBack);
    setColour (juce::TextEditor::textColourId, amber);
    setColour (juce::TextEditor::outlineColourId, juce::Colours::black);
    setColour (juce::TextEditor::focusedOutlineColourId, amber);
    setColour (juce::TextEditor::highlightColourId, amberDim);
    setColour (juce::CaretComponent::caretColourId, amber);
}

void Fb01LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (down ? 0xff111214 : 0xff1d1e21).brighter (highlighted ? 0.1f : 0.0f));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colour (0xff444444));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    if (b.getClickingTogglesState())
    {
        g.setColour (b.getToggleState() ? amber : amberDim);
        g.fillEllipse (r.getX() + 7.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
    }
}

void Fb01LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour (textWhite);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    auto area = b.getLocalBounds();
    if (b.getClickingTogglesState())
        area.removeFromLeft (14);
    g.drawText (b.getButtonText(), area, juce::Justification::centred);
}

//==============================================================================
void LcdField::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (lcdBack);
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);
    const int v = get ? get() : 0;
    g.setColour (dim ? amber.withAlpha (0.35f) : amber);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), fontSize, juce::Font::bold));
    g.drawText (format ? format (v) : juce::String (v), getLocalBounds().reduced (2, 0), juce::Justification::centred);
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
}

void LcdField::mouseDrag (const juce::MouseEvent& e)
{
    const int range = maxValue - minValue;
    const float pixelsPerStep = range > 60 ? 1.5f : range > 20 ? 4.0f : 8.0f;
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

void Chip::paint (juce::Graphics& g)
{
    const bool on = isOn && isOn();
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (on ? amber : juce::Colour (0xff151618));
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (on ? amber : juce::Colour (0xff3a3b40));
    g.drawRoundedRectangle (r, 2.0f, 1.0f);
    g.setColour (on ? juce::Colour (0xff111111) : juce::Colour (0xff8a8a8a));
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText (text, getLocalBounds(), juce::Justification::centred);
}

//==============================================================================
Fb01Panel::Fb01Panel (Fb01Processor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    // Front keys.
    for (int k = 0; k < 8; ++k)
        keyRects[(size_t) k] = { 964 + (k % 4) * 144, 46 + (k / 4) * 62, 138, 56 };

    // VOICE
    voiceSec = { 14, bodyY, 330, 272 };
    addAndMakeVisible (nameEditor);
    nameEditor.setBounds (24, 216, 112, 26);
    nameEditor.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 16.0f, juce::Font::bold));
    nameEditor.setJustification (juce::Justification::centred);
    nameEditor.setInputRestrictions (fb::nameLength);
    nameEditor.setText (proc.getVoiceName().trimEnd(), false);
    nameEditor.setTooltip ("Voice name (7 characters). Return to apply.");
    auto applyName = [this] { proc.setVoiceName (nameEditor.getText()); };
    nameEditor.onReturnKey = applyName;
    nameEditor.onFocusLost = applyName;
    label ("NAME", nameEditor.getBounds());

    auto& bankField = addField ({ 150, 216, 48, 26 });
    bankField.minValue = 0; bankField.maxValue = 6; bankField.defaultValue = 2;
    bankField.get = [this] { return (int) proc.getConfig()[(size_t) (fb::inst::blockBase (proc.getInstrument()) + fb::inst::bank)]; };
    bankField.set = [this] (int v) { const auto c = proc.getConfig(); const int i = proc.getInstrument();
                                     proc.selectVoice (i, v, c[(size_t) (fb::inst::blockBase (i) + fb::inst::voice)]); };
    bankField.format = [] (int v) { return juce::String (v + 1); };
    bankField.setTooltip ("Bank of the voice the instrument plays (1-2 RAM, 3-7 ROM). Changing it loads that voice.");
    label ("BANK", bankField.getBounds());
    auto& voiceField = addField ({ 208, 216, 48, 26 });
    voiceField.minValue = 0; voiceField.maxValue = 47;
    voiceField.get = [this] { return (int) proc.getConfig()[(size_t) (fb::inst::blockBase (proc.getInstrument()) + fb::inst::voice)]; };
    voiceField.set = [this] (int v) { const auto c = proc.getConfig(); const int i = proc.getInstrument();
                                      proc.selectVoice (i, c[(size_t) (fb::inst::blockBase (i) + fb::inst::bank)], v); };
    voiceField.format = [] (int v) { return juce::String (v + 1).paddedLeft ('0', 2); };
    voiceField.setTooltip ("Voice number in the bank. Changing it loads that voice into the editor.");
    label ("VOICE", voiceField.getBounds());

    for (int a = 0; a < 8; ++a)
        algRects[(size_t) a] = { 24 + (a % 4) * 77, 266 + (a / 4) * 61, 72, 56 };
    addParamField ("feedback", { 24, 410, 52, 26 });
    label ("FEEDBACK", { 24, 410, 52, 26 });
    addParamField ("transpose", { 96, 410, 60, 26 });
    label ("TRANSPOSE", { 96, 410, 60, 26 });

    // LFO
    lfoSec = { 14, 464, 330, 150 };
    const char* lfoIds[] = { "lfoSpeed", "amd", "pmd", "pms", "ams" };
    const char* lfoNames[] = { "SPEED", "AMD", "PMD", "PMS", "AMS" };
    for (int k = 0; k < 5; ++k)
    {
        const juce::Rectangle<int> r (24 + k * 62, 500, 54, 26);
        addParamField (lfoIds[k], r);
        label (lfoNames[k], r);
    }
    const char* waves[] = { "SAW", "SQUARE", "TRI", "S/H" };
    for (int k = 0; k < 4; ++k)
        addParamChip ("lfoWave", k, waves[k], { 24 + k * 62, 540, 56, 22 });
    addParamChip ("lfoSync", 1, "SYNC", { 24, 574, 56, 22 }).setTooltip ("LFO restarts at every note on");
    addParamChip ("lfoLoad", 1, "LOAD LFO", { 86, 574, 80, 22 }).setTooltip ("Selecting the voice loads its LFO settings into the unit's single LFO");

    // VOICE FUNCTION
    functionSec = { 14, 626, 330, 194 };
    addParamChip ("polyMono", 0, "POLY", { 24, 668, 56, 22 });
    addParamChip ("polyMono", 1, "MONO", { 86, 668, 56, 22 });
    addParamField ("portamento", { 162, 666, 56, 26 });
    label ("PORTA", { 162, 666, 56, 26 });
    addParamField ("pitchBend", { 230, 666, 56, 26 });
    label ("P.BEND", { 230, 666, 56, 26 });
    const char* pmdNames[] = { "OFF", "TOUCH", "WHEEL", "BREATH", "FOOT" };
    for (int k = 0; k < 5; ++k)
        addParamChip ("pmdControl", k, pmdNames[k], { 24 + k * 62, 728, 56, 22 });
    labels.push_back ({ "PMD CONTROLLER", { 24, 708, 200, 14 } });

    // OPERATORS: OP4 at the left, as in the algorithm charts that read top to bottom from OP4.
    opsSec = { 356, bodyY, 1190, 360 };
    for (int op = 0; op < 4; ++op)
    {
        const int x = opX (opColumn (op));
        addParamChip (opId (op, "enable"), 1, "ON", { x + opW - 50, 208, 42, 20 }).setTooltip ("Operator on/off");
        envRects[(size_t) op] = { x + 8, 234, opW - 16, 80 };
        const char* envIds[] = { "ar", "d1r", "sl", "d2r", "rr" };
        const char* envNames[] = { "AR", "D1R", "SL", "D2R", "RR" };
        for (int k = 0; k < 5; ++k)
        {
            const juce::Rectangle<int> r (x + 8 + k * 55, 336, 50, 24);
            addParamField (opId (op, envIds[k]), r);
            label (envNames[k], r);
        }
        addParamField (opId (op, "level"), { x + opW - 60, 368, 52, 22 });
        const char* row3[] = { "mult", "dt1", "dt2", "rateScale" };
        const char* row3n[] = { "MULT", "DT1", "DT2", "RATE SC" };
        const char* row4[] = { "klsType", "klsDepth", "velLevel", "velAttack" };
        const char* row4n[] = { "KLS TYPE", "KLS DEPTH", "VEL > LV", "VEL > AR" };
        for (int k = 0; k < 4; ++k)
        {
            const juce::Rectangle<int> r3 (x + 8 + k * 68, 412, 63, 24), r4 (x + 8 + k * 68, 456, 63, 24);
            addParamField (opId (op, row3[k]), r3);
            label (row3n[k], r3);
            addParamField (opId (op, row4[k]), r4);
            label (row4n[k], r4);
        }
        addParamChip (opId (op, "am"), 1, "AM", { x + 8, 494, 44, 22 }).setTooltip ("Amplitude modulation from the LFO (AMD, AMS)");
        addParamField (opId (op, "tlAdjust"), { x + 130, 494, 44, 22 }, 13.0f);
        labels.push_back ({ "LV ADJ", { x + 70, 498, 56, 14 } });
    }

    // CONFIGURATION: the eight instruments.
    configSec = { 356, 552, 1190, 268 };
    for (int i = 0; i < fb::numInstruments; ++i)
    {
        const int y = instRowY0 + i * instRowH;
        auto cell = [&] (int column) { return juce::Rectangle<int> (instColumnX (column), y, instColumns[column].width, 22); };
        auto instField = [&] (int column, int parameter, int minV, int maxV, std::function<juce::String (int)> fmt) -> LcdField&
        {
            auto& f = addField (cell (column));
            f.minValue = minV; f.maxValue = maxV;
            f.fontSize = 13.0f;
            f.get = [this, i, parameter] { return (int) proc.getConfig()[(size_t) (fb::inst::blockBase (i) + parameter)]; };
            f.set = [this, i, parameter] (int v) { proc.setInstrumentParameter (i, parameter, v); };
            f.format = std::move (fmt);
            return f;
        };
        instField (1, fb::inst::notes, 0, 8, nullptr).setTooltip ("Notes allocated to the instrument (0 = off; 8 in all)");
        instField (2, fb::inst::channel, 0, 15, [] (int v) { return juce::String (v + 1); });
        auto& b = instField (3, fb::inst::bank, 0, 6, [] (int v) { return juce::String (v + 1); });
        b.set = [this, i] (int v) { const auto c = proc.getConfig(); proc.selectVoice (i, v, c[(size_t) (fb::inst::blockBase (i) + fb::inst::voice)]); };
        auto& vf = instField (4, fb::inst::voice, 0, 47, [] (int v) { return juce::String (v + 1).paddedLeft ('0', 2); });
        vf.set = [this, i] (int v) { const auto c = proc.getConfig(); proc.selectVoice (i, c[(size_t) (fb::inst::blockBase (i) + fb::inst::bank)], v); };
        instField (6, fb::inst::keyLow, 0, 127, noteName);
        instField (7, fb::inst::keyHigh, 0, 127, noteName);
        instField (8, fb::inst::octave, 0, 4, [] (int v) { return (v > 2 ? "+" : "") + juce::String (v - 2); });
        instField (9, fb::inst::detune, 0, 127, nullptr);
        instField (10, fb::inst::level, 0, 127, nullptr);
        instField (11, fb::inst::pan, 0, 127, [] (int v) { return v < 32 ? juce::String ("L") : v > 96 ? juce::String ("R") : juce::String ("L+R"); });
        instField (12, fb::inst::lfoEnable, 0, 1, [] (int v) { return v != 0 ? juce::String ("ON") : juce::String ("OFF"); });
        instField (13, fb::inst::monoPoly, 0, 1, [] (int v) { return v != 0 ? juce::String ("MONO") : juce::String ("POLY"); });
        instField (14, fb::inst::pitchBend, 0, 12, nullptr);
        instField (15, fb::inst::portamento, 0, 127, nullptr);
        instField (16, fb::inst::pmdControl, 0, 4, [] (int v) { const char* n[] = { "OFF", "TOUCH", "WHEEL", "BREATH", "FOOT" };
                                                                 return juce::String (n[juce::jlimit (0, 4, v)]); });
    }

    // MIDI setup strip.
    for (auto* box : { &outBox, &inBox, &sysChBox })
        addAndMakeVisible (*box);
    for (int ch = 1; ch <= 16; ++ch)
        sysChBox.addItem (juce::String (ch), ch);
    sysChBox.setSelectedId (proc.getSysChannel(), juce::dontSendNotification);
    sysChBox.onChange = [this] { proc.setSysChannel (sysChBox.getSelectedId()); };
    sysChBox.setTooltip ("System Channel of the FB-01 (SYSTEM SET UP > System Channel Number): every SysEx uses it");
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

    for (auto* b : { &getButton, &sendButton, &presetsButton, &storeButton, &backupButton, &loadButton, &saveButton, &recallButton })
        addAndMakeVisible (*b);
    presetsButton.setButtonText ("PRESETS");
    presetsButton.setTooltip ("Voice library: your saved voices (Documents/FB-01 Editor/Voices), bank files, and the RAM banks. "
                              "A chosen voice goes to the instrument, like LOAD .SYX.");
    presetsButton.onClick = [this] { showPresetMenu(); };
    storeButton.setButtonText ("STORE");
    storeButton.setTooltip ("Writes the edited voice into a slot of RAM bank 1 or 2 on the FB-01, after a confirmation. "
                            "The bank is saved to disk first.");
    storeButton.onClick = [this] { showStoreMenu(); };
    getButton.setButtonText ("GET FROM UNIT");
    getButton.setTooltip ("Reads the voice of the selected instrument and the current configuration (nothing is written)");
    getButton.onClick = [this] { status.clear(); proc.requestGet(); };
    sendButton.setButtonText ("SEND TO UNIT");
    sendButton.setTooltip ("Sends the whole voice to the selected instrument. It replaces what the instrument plays, not a memory.");
    sendButton.onClick = [this] { status.clear(); proc.requestSendAll(); };
    backupButton.setButtonText ("BACKUP RAM");
    backupButton.setTooltip ("Reads RAM banks 1-2 and all configurations and saves them in Documents/FB-01 Editor (nothing is written to the unit)");
    backupButton.onClick = [this] { status = "Backup: reading banks 1-2 and the configurations..."; proc.requestBackup(); };
    loadButton.setButtonText ("LOAD .SYX");
    loadButton.setTooltip ("Opens an FB-01 voice or bank file. A voice goes to the instrument; a bank appears under PRESETS.");
    loadButton.onClick = [this] { loadFile(); };
    saveButton.setButtonText ("SAVE .SYX");
    saveButton.setTooltip ("Saves the edited voice as a .syx file (instrument voice dump)");
    saveButton.onClick = [this] { saveFile(); };
    recallButton.setButtonText ("RECALL ON LOAD");
    recallButton.setClickingTogglesState (true);
    recallButton.setToggleState ((bool) proc.apvts.state.getProperty (StateIDs::recallOnLoad, true), juce::dontSendNotification);
    recallButton.setTooltip ("When the project opens, send the stored voice to the instrument (total recall)");
    recallButton.onClick = [this] { proc.apvts.state.setProperty (StateIDs::recallOnLoad, recallButton.getToggleState(), nullptr); };

    startTimerHz (20);
}

Fb01Panel::~Fb01Panel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

LcdField& Fb01Panel::addField (juce::Rectangle<int> bounds)
{
    auto f = std::make_unique<LcdField>();
    addAndMakeVisible (*f);
    f->setBounds (bounds);
    fields.push_back (std::move (f));
    return *fields.back();
}

LcdField& Fb01Panel::addParamField (const juce::String& id, juce::Rectangle<int> bounds, float fontSize)
{
    auto& f = addField (bounds);
    auto* param = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (id));
    jassert (param != nullptr);
    const auto range = param->getNormalisableRange();
    f.minValue = (int) range.start;
    f.maxValue = (int) range.end;
    f.defaultValue = juce::roundToInt (range.convertFrom0to1 (param->getDefaultValue()));
    f.fontSize = fontSize;
    f.get = [this, id] { return paramValue (id); };
    f.set = [param] (int v) { param->setValueNotifyingHost (param->convertTo0to1 ((float) v)); };
    f.gesture = [param] (bool begin) { if (begin) param->beginChangeGesture(); else param->endChangeGesture(); };
    if (id.endsWith ("dt1"))
        f.format = [] (int v) { return v == 0 || v == 4 ? juce::String ("0") : v < 4 ? "+" + juce::String (v) : "-" + juce::String (v - 4); };
    else if (id == "transpose")
        f.format = [] (int v) { return (v > 0 ? "+" : "") + juce::String (v); };
    f.setTooltip (param->getName (64));
    return f;
}

Chip& Fb01Panel::addChip (const juce::String& text, juce::Rectangle<int> bounds)
{
    auto c = std::make_unique<Chip>();
    c->text = text;
    addAndMakeVisible (*c);
    c->setBounds (bounds);
    chips.push_back (std::move (c));
    return *chips.back();
}

Chip& Fb01Panel::addParamChip (const juce::String& id, int value, const juce::String& text, juce::Rectangle<int> bounds)
{
    auto& c = addChip (text, bounds);
    const bool toggle = text != "POLY" && (id.startsWith ("op") || id == "lfoSync" || id == "lfoLoad");
    c.isOn = [this, id, value] { return paramValue (id) == value; };
    c.onClick = [this, id, value, toggle] { setParam (id, toggle ? (paramValue (id) == value ? 1 - value : value) : value); };
    return c;
}

void Fb01Panel::label (const juce::String& text, juce::Rectangle<int> above)
{
    labels.push_back ({ text, { above.getX() - 10, above.getY() - 15, above.getWidth() + 20, 13 } });
}

int Fb01Panel::paramValue (const juce::String& id) const
{
    return juce::roundToInt (proc.apvts.getRawParameterValue (id)->load());
}

void Fb01Panel::setParam (const juce::String& id, int value)
{
    if (auto* p = proc.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
        p->endChangeGesture();
    }
}

juce::String Fb01Panel::voiceNameFor (int bank, int voice) const
{
    if (bank >= 2 && bank <= 6 && juce::isPositiveAndBelow (voice, 48))
        return fb::romVoiceNames[bank - 2][voice];
    if (bank < 2)
    {
        const auto voices = proc.getBank (bank);
        if (juce::isPositiveAndBelow (voice, (int) voices.size()))
        {
            char name[fb::nameLength + 1];
            fb::getName (voices[(size_t) voice], name);
            return juce::String (name).trim();
        }
        return "RAM";
    }
    return {};
}

//==============================================================================
// Front keys and menus

void Fb01Panel::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.getPosition();
    for (int a = 0; a < 8; ++a)
        if (algRects[(size_t) a].contains (pos))
        {
            setParam ("algorithm", a);
            return;
        }
    for (int k = 0; k < 8; ++k)
        if (keyRects[(size_t) k].contains (pos))
        {
            pressedKey = k;
            keyFlash = 3;
            switch (k)
            {
                case 0: showSystemMenu(); break;
                case 1: proc.setInstrument ((proc.getInstrument() + 1) % fb::numInstruments); proc.requestGet(); break;
                case 2: stepVoice (-1); break;
                case 3: stepVoice (1); break;
                case 4: case 5: flashSection = 4; flashCount = 8; break;
                case 6: flashSection = 2; flashCount = 8; break;
                case 7: showVoiceMenu(); break;
                default: break;
            }
            return;
        }
}

void Fb01Panel::stepVoice (int delta)
{
    const auto c = proc.getConfig();
    const int i = proc.getInstrument();
    int bank = c[(size_t) (fb::inst::blockBase (i) + fb::inst::bank)];
    int voice = c[(size_t) (fb::inst::blockBase (i) + fb::inst::voice)] + delta;
    if (voice < 0) { voice = 47; bank = (bank + 6) % 7; }
    if (voice > 47) { voice = 0; bank = (bank + 1) % 7; }
    proc.selectVoice (i, bank, voice);
}

void Fb01Panel::showSystemMenu()
{
    juce::PopupMenu configs;
    for (int n = 0; n < 20; ++n)
        configs.addItem (100 + n, juce::String (n + 1) + (n >= 16 ? " (ROM)" : ""));
    juce::PopupMenu menu;
    menu.addSectionHeader ("SYSTEM SET UP");
    menu.addSubMenu ("Configuration select", configs);
    menu.addItem (1, "Memory protect ON");
    menu.addItem (2, "Memory protect OFF (needed to store in RAM)");
    menu.addSeparator();
    menu.addItem (3, "Ask the unit to identify itself");
    menu.addItem (4, "Backup RAM banks and configurations");
    menu.addItem (5, "Open the backup folder");
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                            .withTargetScreenArea (localAreaToGlobal (keyRects[0])),
                        [this] (int r)
    {
        if (r >= 100) { proc.selectConfiguration (r - 100); status = "Configuration " + juce::String (r - 99) + " selected"; }
        else if (r == 1) proc.setMemoryProtect (true);
        else if (r == 2) proc.setMemoryProtect (false);
        else if (r == 3) proc.requestIdentify();
        else if (r == 4) { status = "Backup: reading banks 1-2 and the configurations..."; proc.requestBackup(); }
        else if (r == 5) { proc.getBackupFolder().createDirectory(); proc.getBackupFolder().startAsProcess(); }
    });
}

void Fb01Panel::showVoiceMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("VOICE SELECT  (instrument #" + juce::String (proc.getInstrument() + 1) + ")");
    for (int bank = 0; bank < 7; ++bank)
    {
        juce::PopupMenu sub;
        for (int v = 0; v < 48; ++v)
            sub.addItem (1 + bank * 48 + v, juce::String (v + 1).paddedLeft ('0', 2) + "  " + voiceNameFor (bank, v));
        menu.addSubMenu ("Bank " + juce::String (bank + 1) + (bank < 2 ? "  RAM" : "  ROM" + juce::String (bank - 1)), sub);
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                            .withTargetScreenArea (localAreaToGlobal (keyRects[7])),
                        [this] (int r)
    {
        if (r > 0)
            proc.selectVoice (proc.getInstrument(), (r - 1) / 48, (r - 1) % 48);
    });
}

void Fb01Panel::loadFile()
{
    proc.getLibraryFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Open an FB-01 voice or bank", proc.getLibraryFolder(), "*.syx");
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
            nameEditor.setText (proc.getVoiceName().trimEnd(), false);
        }
    });
}

void Fb01Panel::saveFile()
{
    const auto name = proc.getVoiceName().trim();
    chooser = std::make_unique<juce::FileChooser> ("Save the voice", proc.getLibraryFolder().getChildFile ((name.isEmpty() ? "voice" : name) + ".syx"), "*.syx");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
    {
        const auto file = fc.getResult();
        if (file != juce::File())
        {
            const auto data = proc.exportVoiceSysex();
            file.getParentDirectory().createDirectory();
            if (file.replaceWithData (data.getData(), data.getSize()))
                status = "Saved " + file.getFileName();
        }
    });
}

void Fb01Panel::showPresetMenu()
{
    const auto groups = proc.scanLibrary();
    std::vector<fb::Voice> flat;
    juce::PopupMenu menu;
    menu.addSectionHeader ("PRESETS");
    menu.addItem (1, "Save the edited voice to the library...");
    menu.addItem (2, "Open the library folder");
    menu.addSeparator();
    for (const auto& g : groups)
    {
        juce::PopupMenu sub;
        for (size_t v = 0; v < g.voices.size(); ++v)
        {
            char name[fb::nameLength + 1];
            fb::getName (g.voices[v], name);
            sub.addItem (1000 + (int) flat.size(), juce::String ((int) v + 1).paddedLeft ('0', 2) + "  " + juce::String (name).trim());
            flat.push_back (g.voices[v]);
        }
        menu.addSubMenu (g.name, sub);
    }
    if (groups.empty())
        menu.addItem (3, "(no voices yet: save one, or press BACKUP RAM)", false);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetsButton),
                        [safe = juce::Component::SafePointer<Fb01Panel> (this), flat] (int r)
    {
        if (safe == nullptr)
            return;
        auto& self = *safe;
        if (r == 1)
            self.askLibraryName();
        else if (r == 2)
        {
            self.proc.getLibraryFolder().createDirectory();
            self.proc.getLibraryFolder().startAsProcess();
        }
        else if (r >= 1000 && r - 1000 < (int) flat.size())
        {
            self.proc.loadPreset (flat[(size_t) (r - 1000)]);
            self.nameEditor.setText (self.proc.getVoiceName().trimEnd(), false);
            self.status = "Preset \"" + self.proc.getVoiceName().trim() + "\""
                          + (self.proc.isOutputOpen() ? " sent to instrument #" + juce::String (self.proc.getInstrument() + 1) : juce::String (" loaded"));
        }
    });
}

void Fb01Panel::askLibraryName()
{
    auto* w = new juce::AlertWindow ("Save to the library",
                                     "Name of the file. The FB-01 shows the first 7 characters.",
                                     juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.getVoiceName().trim());
    w->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe = juce::Component::SafePointer<Fb01Panel> (this), w] (int r)
    {
        if (safe == nullptr || r != 1)
            return;
        juce::File written;
        if (safe->proc.saveToLibrary (w->getTextEditorContents ("name"), written))
        {
            safe->status = "Saved to the library: " + written.getFileName();
            safe->nameEditor.setText (safe->proc.getVoiceName().trimEnd(), false);
        }
        else
            safe->status = "Not saved: empty name or the folder is not writable";
    }), true);
}

void Fb01Panel::showStoreMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("STORE \"" + proc.getVoiceName().trim() + "\" INTO THE FB-01 RAM");
    for (int bank = 0; bank < 2; ++bank)
    {
        juce::PopupMenu sub;
        for (int v = 0; v < 48; ++v)
            sub.addItem (1 + bank * 48 + v, juce::String (v + 1).paddedLeft ('0', 2) + "  " + voiceNameFor (bank, v));
        menu.addSubMenu ("Bank " + juce::String (bank + 1) + "  RAM", sub, ! proc.isStoreBusy());
    }
    if (proc.isStoreBusy())
        menu.addItem (200, "(a store is running)", false);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&storeButton),
                        [safe = juce::Component::SafePointer<Fb01Panel> (this)] (int r)
    {
        if (safe != nullptr && r >= 1 && r <= 96)
            safe->confirmStore ((r - 1) / 48, (r - 1) % 48);
    });
}

void Fb01Panel::confirmStore (int bank, int slot)
{
    const auto newName = proc.getVoiceName().trim();
    const auto oldName = voiceNameFor (bank, slot);
    const auto where = "bank " + juce::String (bank + 1) + ", voice " + juce::String (slot + 1);
    const auto options = juce::MessageBoxOptions()
        .withIconType (juce::MessageBoxIconType::WarningIcon)
        .withTitle ("Store into the FB-01")
        .withMessage ("Replace \"" + oldName + "\" in " + where + " with \"" + newName + "\"?\n\n"
                      "The editor reads the bank again, saves a copy in Documents/FB-01 Editor/Before store, "
                      "turns memory protect off for the write and back on afterwards, then checks the result.")
        .withButton ("STORE")
        .withButton ("CANCEL")
        .withAssociatedComponent (this);
    juce::AlertWindow::showAsync (options, [safe = juce::Component::SafePointer<Fb01Panel> (this), bank, slot] (int r)
    {
        if (safe == nullptr || r != 1)
            return;
        juce::String message;
        safe->proc.requestStore (bank, slot, message);
        safe->status = message;
    });
}

void Fb01Panel::refreshPortLists()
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

void Fb01Panel::timerCallback()
{
    if (const auto s = proc.takeStatus(); s.isNotEmpty())
        status = s;
    if (! nameEditor.hasKeyboardFocus (true))
    {
        const auto name = proc.getVoiceName().trimEnd();
        if (name != nameEditor.getText())
            nameEditor.setText (name, false);
    }
    if (flashCount > 0 && --flashCount == 0) flashSection = -1;
    if (keyFlash > 0 && --keyFlash == 0) pressedKey = -1;

    if (--portRefreshCountdown <= 0)
    {
        portRefreshCountdown = 40;
        if (! outBox.isPopupActive() && ! inBox.isPopupActive()
            && (juce::MidiOutput::getAvailableDevices().size() != outIds.size()
                || juce::MidiInput::getAvailableDevices().size() != inIds.size()))
            refreshPortLists();
    }
    sysChBox.setSelectedId (proc.getSysChannel(), juce::dontSendNotification);

    const int current = proc.getInstrument();
    for (int i = 0; i < fb::numInstruments; ++i)
    {
        const bool off = proc.getConfig()[(size_t) (fb::inst::blockBase (i) + fb::inst::notes)] == 0;
        for (int c = 0; c < 15; ++c)
            if (auto* f = fields[(size_t) (fields.size() - (size_t) (fb::numInstruments - i) * 15 + (size_t) c)].get())
                f->dim = off && i != current;
    }
    repaint();
}

//==============================================================================
// Painting

void Fb01Panel::drawSection (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, juce::Colour stripe) const
{
    const bool flashing = (flashSection == 2 && r == functionSec) || (flashSection == 4 && r == configSec);
    g.setColour (section);
    g.fillRoundedRectangle (r.toFloat(), 4.0f);
    g.setColour (flashing && (flashCount % 2) == 1 ? amber : line);
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 4.0f, 1.0f);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    const int tw = (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title) + 48;
    const juce::Rectangle<int> t (r.getX() + 10, r.getY(), tw, 20);
    g.setColour (juce::Colour (0xff0f1012));
    g.fillRect (t);
    g.setColour (stripe);
    g.fillRect (t.getX() + 9, t.getCentreY(), 18, 2);
    g.setColour (juce::Colours::white);
    g.drawText (title, t.withTrimmedLeft (34), juce::Justification::centredLeft);
}

void Fb01Panel::drawFront (juce::Graphics& g) const
{
    const float W = (float) designWidth;
    // Top of the case: vents.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b2c30), 0, 0, juce::Colour (0xff1f2023), 0, 34, false));
    g.fillRect (0.0f, 0.0f, W, 34.0f);
    g.setColour (juce::Colour (0xff0c0c0d));
    for (int grp = 0; grp < 2; ++grp)
        for (int i = 0; i < 14; ++i)
            g.fillRect (22 + grp * 140 + i * 7, 8, 4, 18);

    // Front.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1b1e), 0, 34, frontBlack, 0, 166, false));
    g.fillRect (0.0f, 34.0f, W, 132.0f);
    g.setColour (juce::Colours::black);
    g.fillRect (0.0f, 164.0f, W, 2.0f);

    g.setColour (textWhite);
    g.setFont (juce::FontOptions (23.0f, juce::Font::bold));
    g.drawText ("YAMAHA", 26, 54, 120, 28, juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (15.0f));
    g.drawText ("FM SOUND GENERATOR", 140, 58, 200, 24, juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (32.0f));
    g.drawText ("FB-01", 330, 50, 120, 34, juce::Justification::centredLeft);

    // Backlit amber display: "#1 3/ 1 Brass" as on the unit.
    const juce::Rectangle<float> lcd (26.0f, 96.0f, 470.0f, 54.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3b1a08), lcd.getCentreX(), lcd.getCentreY(),
                                             juce::Colour (0xff1d0a03), lcd.getX(), lcd.getY(), true));
    g.fillRoundedRectangle (lcd, 3.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (lcd, 3.0f, 2.0f);
    const auto c = proc.getConfig();
    const int i = proc.getInstrument();
    const int bank = c[(size_t) (fb::inst::blockBase (i) + fb::inst::bank)];
    const int voice = c[(size_t) (fb::inst::blockBase (i) + fb::inst::voice)];
    const juce::String text = "#" + juce::String (i + 1) + " " + juce::String (bank + 1) + "/"
                              + juce::String (voice + 1).paddedLeft (' ', 2) + " " + proc.getVoiceName();
    g.setColour (amber);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 30.0f, juce::Font::bold));
    g.drawText (text, lcd.reduced (18.0f, 0.0f), juce::Justification::centredLeft);
    if (! proc.soundKnown.load())
    {
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.setColour (amber.withAlpha (0.6f));
        g.drawText ("NOT READ", lcd.reduced (10.0f, 4.0f), juce::Justification::bottomRight);
    }

    // The eight keys with their coloured stripes.
    g.setColour (juce::Colour (0xff0f1012));
    g.fillRoundedRectangle (958.0f, 40.0f, 576.0f + 6.0f, 124.0f, 4.0f);
    for (int k = 0; k < 8; ++k)
    {
        const auto r = keyRects[(size_t) k];
        g.setColour (k == pressedKey ? juce::Colour (0xff2a2b2f) : juce::Colour (0xff1d1e21));
        g.fillRect (r);
        g.setColour (juce::Colour (0xff2c2d31));
        g.drawRect (r);
        g.setColour (textWhite);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawFittedText (keyNames[k], r.getX(), r.getY() + 4, r.getWidth(), 24, juce::Justification::centred, 2);
        g.setColour (k < 2 ? stripeGreen : k < 4 ? stripeWhite : stripeBlue);
        g.fillRect (r.getCentreX() - 48, r.getY() + 30, 96, 2);
        const juce::Rectangle<float> cap ((float) r.getCentreX() - 48.0f, (float) r.getY() + 34.0f, 96.0f, 17.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (k == pressedKey ? 0xff3a3b40 : 0xff2b2c30), 0, cap.getY(),
                                                 juce::Colour (0xff0d0d0f), 0, cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 3.0f);
    }
}

void Fb01Panel::drawEnvelope (juce::Graphics& g, juce::Rectangle<float> r, int op) const
{
    g.setColour (juce::Colour (0xff140904));
    g.fillRoundedRectangle (r, 2.0f);
    const int ar = paramValue (opId (op, "ar")), d1 = paramValue (opId (op, "d1r")), sl = paramValue (opId (op, "sl"));
    const int d2 = paramValue (opId (op, "d2r")), rr = paramValue (opId (op, "rr"));
    const float level = (float) paramValue (opId (op, "level")) / 127.0f;
    const bool on = paramValue (opId (op, "enable")) != 0;

    // Times shrink as rates grow; SL 0 = no decay, 15 = decay to silence.
    const float top = r.getY() + 6.0f, bottom = r.getBottom() - 4.0f, h = bottom - top;
    const float peakY = bottom - h * level;
    const float susY = peakY + (bottom - peakY) * (float) sl / 15.0f;
    float x = r.getX() + 4.0f;
    juce::Path p;
    p.startNewSubPath (x, bottom);
    x += ar == 0 ? 60.0f : (31.0f - (float) ar) * 1.6f + 1.0f;
    p.lineTo (x, peakY);
    x += d1 == 0 ? 50.0f : (31.0f - (float) d1) * 1.6f + 2.0f;
    p.lineTo (x, d1 == 0 ? peakY : susY);
    const float keyOff = r.getX() + r.getWidth() * 0.72f;
    const float holdY = d1 == 0 ? peakY : susY;
    const float endHold = d2 == 0 ? holdY : juce::jmin (bottom, holdY + (keyOff - x) * (float) d2 / 31.0f * 1.2f);
    if (x < keyOff)
    {
        p.lineTo (keyOff, endHold);
        x = keyOff;
    }
    p.lineTo (juce::jmin (r.getRight() - 4.0f, x + (16.0f - (float) rr) * 4.0f + 2.0f), bottom);
    g.setColour (amberDim);
    g.drawVerticalLine ((int) keyOff, r.getY() + 3.0f, r.getBottom() - 3.0f);
    g.setColour (on ? amber : amber.withAlpha (0.3f));
    g.strokePath (p, juce::PathStrokeType (2.0f));
}

void Fb01Panel::drawAlgorithm (juce::Graphics& g, juce::Rectangle<float> r, int a, bool selected) const
{
    g.setColour (juce::Colour (0xff151618));
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (selected ? amber : juce::Colour (0xff3a3b40));
    g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);
    const auto col = selected ? amber : textDim;
    g.setColour (col);
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    g.drawText (juce::String (a + 1), r.getX() + 4.0f, r.getY() + 2.0f, 12.0f, 10.0f, juce::Justification::left);
    const auto& d = algDraw[a];
    auto pt = [&] (int i) { return juce::Point<float> (r.getX() + d.p[i][0], r.getY() + d.p[i][1]); };
    for (int l = 0; l < d.numLinks; ++l)
        g.drawLine ({ pt (d.links[l][0]), pt (d.links[l][1]) }, 1.2f);
    g.setFont (juce::FontOptions (7.5f));
    for (int i = 0; i < 4; ++i)
    {
        const auto c = pt (i);
        const juce::Rectangle<float> box (c.x - 6.0f, c.y - 5.0f, 12.0f, 10.0f);
        g.setColour (juce::Colour (0xff151618));
        g.fillRect (box);
        g.setColour (col);
        g.drawRect (box, 1.0f);
        g.drawText (juce::String (4 - i), box, juce::Justification::centred);
    }
    // Feedback loop on OP4.
    const auto c4 = pt (0);
    g.drawRect (juce::Rectangle<float> (c4.x - 9.0f, c4.y - 7.0f, 18.0f, 14.0f).withTrimmedRight (0), 0.6f);
}

void Fb01Panel::paint (juce::Graphics& g)
{
    g.fillAll (caseBlack);
    drawFront (g);
    g.setColour (face);
    g.fillRect (0, 166, designWidth, barY - 166);

    drawSection (g, voiceSec, "VOICE", stripeBlue);
    drawSection (g, lfoSec, "LFO", stripeBlue);
    drawSection (g, functionSec, "VOICE FUNCTION", stripeBlue);
    drawSection (g, opsSec, "OPERATORS", stripeBlue);
    const juce::String configTitle = "CONFIGURATION  -  INST ASSIGN / INST FUNCTION"
                                     + juce::String (proc.isConfigKnown() ? "" : "   (not read: GET FROM UNIT)");
    drawSection (g, configSec, configTitle, stripeGreen);

    g.setColour (textDim);
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    g.drawText ("ALGORITHM", 24, 250, 120, 13, juce::Justification::left);

    const int algorithm = paramValue ("algorithm");
    for (int a = 0; a < 8; ++a)
        drawAlgorithm (g, algRects[(size_t) a].toFloat(), a, a == algorithm);

    for (int op = 0; op < 4; ++op)
    {
        const int x = opX (opColumn (op));
        const juce::Rectangle<float> col ((float) x, 202.0f, (float) opW, 326.0f);
        g.setColour (juce::Colour (0xff1f2024));
        g.fillRoundedRectangle (col, 3.0f);
        g.setColour (line);
        g.drawRoundedRectangle (col.reduced (0.5f), 3.0f, 1.0f);
        g.setColour (textWhite);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText ("OP " + juce::String (op + 1), x + 10, 206, 80, 24, juce::Justification::centredLeft);
        g.setColour (textDim);
        g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
        g.drawText (fb::isCarrier (algorithm, op) ? "CARRIER" : "MODULATOR", x + 90, 206, 100, 24, juce::Justification::centred);
        drawEnvelope (g, envRects[(size_t) op].toFloat(), op);

        // Output level bar.
        g.drawText ("LEVEL", x + 8, 372, 40, 14, juce::Justification::left);
        const juce::Rectangle<float> bar ((float) x + 50.0f, 374.0f, (float) opW - 120.0f, 10.0f);
        g.setColour (juce::Colour (0xff140904));
        g.fillRoundedRectangle (bar, 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff7a3a08), bar.getX(), 0, amber, bar.getRight(), 0, false));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) paramValue (opId (op, "level")) / 127.0f), 2.0f);
    }

    g.setColour (textDim);
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    for (const auto& l : labels)
        g.drawText (l.text, l.area, juce::Justification::centred);

    // Instrument table.
    g.setColour (textDim);
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    for (int c = 0; c < (int) std::size (instColumns); ++c)
        g.drawText (instColumns[c].title, instColumnX (c) - 4, 578, instColumns[c].width + 8, 14, juce::Justification::centred);
    const auto cfg = proc.getConfig();
    for (int i = 0; i < fb::numInstruments; ++i)
    {
        const int y = instRowY0 + i * instRowH;
        const bool current = i == proc.getInstrument();
        if (current)
        {
            g.setColour (amber.withAlpha (0.12f));
            g.fillRoundedRectangle (364.0f, (float) y - 2.0f, 1176.0f, 26.0f, 3.0f);
        }
        g.setColour (current ? amber : textWhite);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText ("#" + juce::String (i + 1), instColumnX (0), y, instColumns[0].width, 22, juce::Justification::centred);
        const int bank = cfg[(size_t) (fb::inst::blockBase (i) + fb::inst::bank)];
        const int voice = cfg[(size_t) (fb::inst::blockBase (i) + fb::inst::voice)];
        g.setColour (amber.withAlpha (cfg[(size_t) (fb::inst::blockBase (i))] == 0 && ! current ? 0.35f : 1.0f));
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::bold));
        g.drawText (voiceNameFor (bank, voice), instColumnX (5), y, instColumns[5].width, 22, juce::Justification::centredLeft);
    }

    // MIDI setup strip.
    g.setColour (juce::Colour (0xff0e0f10));
    g.fillRect (0, barY, designWidth, designHeight - barY);
    g.setColour (textWhite);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("MIDI OUT", 16, barY, 60, 48, juce::Justification::centredLeft);
    g.drawText ("MIDI IN", 246, barY, 54, 48, juce::Justification::centredLeft);
    g.drawText ("SYS CH", 468, barY, 50, 48, juce::Justification::centredLeft);
    juce::String info = status;
    g.setColour (juce::Colour (0xff9cf07a));
    if (info.isEmpty())
    {
        if (! proc.isOutputOpen()) { info = "Choose the MIDI ports of the FB-01"; g.setColour (amber); }
        else if (! proc.soundKnown.load()) { info = "Not read yet: press GET FROM UNIT"; g.setColour (amber); }
        else info = "Editor and unit in sync";
    }
    g.setFont (juce::FontOptions (11.0f));
    g.drawFittedText (info, 1358, barY, 190, 48, juce::Justification::centredRight, 2, 0.9f);
}

void Fb01Panel::resized()
{
    const int y = barY + 10, h = 28;
    outBox.setBounds (76, y, 160, h);
    inBox.setBounds (300, y, 160, h);
    sysChBox.setBounds (520, y, 54, h);
    getButton.setBounds (584, y, 104, h);
    sendButton.setBounds (694, y, 104, h);
    presetsButton.setBounds (804, y, 80, h);
    storeButton.setBounds (890, y, 72, h);
    backupButton.setBounds (968, y, 92, h);
    loadButton.setBounds (1066, y, 78, h);
    saveButton.setBounds (1150, y, 78, h);
    recallButton.setBounds (1234, y, 116, h);
}

//==============================================================================
Fb01Editor::Fb01Editor (Fb01Processor& p) : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, Fb01Panel::designWidth, Fb01Panel::designHeight);
    const double aspect = (double) Fb01Panel::designWidth / Fb01Panel::designHeight;
    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio (aspect);
        c->setSizeLimits (900, (int) (900 / aspect), 2400, (int) (2400 / aspect));
    }
    setSize (1300, juce::roundToInt (1300 / aspect));
}

void Fb01Editor::paint (juce::Graphics& g) { g.fillAll (juce::Colours::black); }

void Fb01Editor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) Fb01Panel::designWidth));
}
