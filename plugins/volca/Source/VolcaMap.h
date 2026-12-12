#pragma once

// Korg volca bass and volca keys (2013): the sound parameters they receive as MIDI controllers, from Korg's
// MIDI Implementation Charts (volca bass ver. 1.01, volca keys ver. 1.02, both 10/6/2013). Both units only
// receive: no MIDI out, no SysEx, no program change, and no sound memories. Several panel controls have no
// controller at all; the editor keeps them as "panel" parameters (cc = -1) that are never sent, only stored
// with the preset as a reminder of how to set the knob or switch by hand.
//
// One source, two plug-ins: VOLCA_KEYS=0 builds the volca bass editor, VOLCA_KEYS=1 the volca keys editor.

#ifndef VOLCA_KEYS
 #define VOLCA_KEYS 0
#endif

namespace volca
{
enum class Kind { knob, bipolar, choice, toggle };

struct Param
{
    const char* id;
    const char* name;        // host parameter name
    const char* label;       // panel label
    int cc;                  // -1: not received over MIDI (panel reminder only)
    int numValues;           // knob 128, choice its number of entries, toggle 2
    int defaultValue;
    Kind kind;
    const char* choices;     // Kind::choice: names separated by '|'
    const int* ccValues;     // Kind::choice: controller value sent for each entry (centre of its zone)
};

// Six-position selectors: 0-127 split in six zones (midi.guide for the keys; the bass octave knob is
// assumed to use the same zones). The editor sends the centre of each zone.
inline constexpr int sixZones[] = { 10, 32, 54, 76, 98, 118 };
inline constexpr int voiceZones[] = { 6, 25, 50, 75, 100, 120 };   // keys VOICE: 0-12, 13-37, ... 113-127

#if VOLCA_KEYS
inline constexpr const char* modelName = "volca keys";
inline constexpr const char* defaultPortName = "DrumStation";   // Ale: on the DrumStation's MIDI THRU
inline constexpr int defaultChannel = 4;

inline constexpr Param params[] = {
    // VOICE / VCO
    { "voice",        "Voicing",          "VOICING",    40, 6,   0, Kind::choice,  "POLY|UNISON|OCTAVE|FIFTH|UNI RING|POLY RING", voiceZones },
    { "octave",       "Octave",           "OCTAVE",     41, 6,   2, Kind::choice,  "32'|16'|8'|4'|2'|1'", sixZones },
    { "detune",       "Detune",           "DETUNE",     42, 128, 0, Kind::knob,    nullptr, nullptr },
    { "vcoEgInt",     "VCO EG Int",       "EG INT",     43, 128, 0, Kind::knob,    nullptr, nullptr },
    // VCF
    { "cutoff",       "Cutoff",           "CUTOFF",     44, 128, 80, Kind::knob,   nullptr, nullptr },
    { "peak",         "Peak (panel)",     "PEAK",       -1, 128, 30, Kind::knob,   nullptr, nullptr },
    { "vcfEgInt",     "VCF EG Int",       "EG INT",     45, 128, 64, Kind::knob,   nullptr, nullptr },
    // LFO
    { "lfoRate",      "LFO Rate",         "RATE",       46, 128, 64, Kind::knob,   nullptr, nullptr },
    { "lfoPitchInt",  "LFO Pitch Int",    "PITCH INT",  47, 128, 0, Kind::knob,    nullptr, nullptr },
    { "lfoCutoffInt", "LFO Cutoff Int",   "CUT INT",    48, 128, 0, Kind::knob,    nullptr, nullptr },
    { "lfoWave",      "LFO Wave (panel)", "WAVE",       -1, 3,   1, Kind::choice,  "SAW|TRI|SQR", nullptr },
    { "trigSync",     "Trigger Sync (panel)", "TRIG SYNC", -1, 2, 0, Kind::toggle, nullptr, nullptr },
    // EG
    { "attack",       "EG Attack",        "ATTACK",     49, 128, 0, Kind::knob,    nullptr, nullptr },
    { "decayRelease", "EG Decay/Release", "DECAY/REL",  50, 128, 64, Kind::knob,   nullptr, nullptr },
    { "sustain",      "EG Sustain",       "SUSTAIN",    51, 128, 127, Kind::knob,  nullptr, nullptr },
    // DELAY
    { "delayTime",    "Delay Time",       "TIME",       52, 128, 64, Kind::knob,   nullptr, nullptr },
    { "delayFeedback","Delay Feedback",   "FEEDBACK",   53, 128, 0, Kind::knob,    nullptr, nullptr },
    { "tempoDelay",   "Tempo Delay (panel)", "TEMPO DELAY", -1, 2, 0, Kind::toggle, nullptr, nullptr },
    // MIDI only
    { "portamento",   "Portamento",       "PORTAMENTO",  5, 128, 0, Kind::knob,    nullptr, nullptr },
    { "expression",   "Expression",       "EXPRESSION", 11, 128, 127, Kind::knob,  nullptr, nullptr },
};
#else
inline constexpr const char* modelName = "volca bass";
inline constexpr const char* defaultPortName = "Novation Nova";   // Ale: on the Nova's MIDI THRU
inline constexpr int defaultChannel = 15;

inline constexpr Param params[] = {
    // LFO
    { "lfoRate",      "LFO Rate",         "RATE",       41, 128, 64, Kind::knob,   nullptr, nullptr },
    { "lfoInt",       "LFO Int",          "INT",        42, 128, 0, Kind::knob,    nullptr, nullptr },
    { "lfoWave",      "LFO Wave (panel)", "WAVE",       -1, 2,   0, Kind::choice,  "TRI|SQR", nullptr },
    { "lfoAmp",       "LFO > Amp (panel)",    "AMP",    -1, 2,   0, Kind::toggle,  nullptr, nullptr },
    { "lfoPitch",     "LFO > Pitch (panel)",  "PITCH",  -1, 2,   0, Kind::toggle,  nullptr, nullptr },
    { "lfoCutoff",    "LFO > Cutoff (panel)", "CUTOFF", -1, 2,   1, Kind::toggle,  nullptr, nullptr },
    // VCO
    { "octave",       "Octave",           "OCTAVE",     40, 6,   2, Kind::choice,  "1|2|3|4|5|6", sixZones },
    { "pitch1",       "VCO1 Pitch",       "PITCH 1",    43, 128, 64, Kind::bipolar, nullptr, nullptr },
    { "pitch2",       "VCO2 Pitch",       "PITCH 2",    44, 128, 64, Kind::bipolar, nullptr, nullptr },
    { "pitch3",       "VCO3 Pitch",       "PITCH 3",    45, 128, 64, Kind::bipolar, nullptr, nullptr },
    { "wave1",        "VCO1 Wave (panel)", "1",         -1, 2,   0, Kind::choice,  "SAW|SQR", nullptr },
    { "wave2",        "VCO2 Wave (panel)", "2",         -1, 2,   0, Kind::choice,  "SAW|SQR", nullptr },
    { "wave3",        "VCO3 Wave (panel)", "3",         -1, 2,   0, Kind::choice,  "SAW|SQR", nullptr },
    // VCF
    { "cutoff",       "Cutoff (panel)",   "CUTOFF",     -1, 128, 64, Kind::knob,   nullptr, nullptr },
    { "peak",         "Peak (panel)",     "PEAK",       -1, 128, 30, Kind::knob,   nullptr, nullptr },
    // EG
    { "attack",       "EG Attack",        "ATTACK",     46, 128, 0, Kind::knob,    nullptr, nullptr },
    { "decayRelease", "EG Decay/Release", "DECAY/REL",  47, 128, 64, Kind::knob,   nullptr, nullptr },
    { "cutoffEgInt",  "Cutoff EG Int",    "CUT EG INT", 48, 128, 64, Kind::knob,   nullptr, nullptr },
    { "sustainOn",    "Sustain (panel)",  "SUSTAIN",    -1, 2,   0, Kind::toggle,  nullptr, nullptr },
    { "ampEg",        "Amp EG (panel)",   "AMP EG",     -1, 2,   1, Kind::toggle,  nullptr, nullptr },
    // MIDI only
    { "slideTime",    "Slide Time",       "SLIDE TIME",  5, 128, 64, Kind::knob,   nullptr, nullptr },
    { "gateTime",     "Gate Time",        "GATE TIME",  49, 128, 100, Kind::knob,  nullptr, nullptr },
    { "expression",   "Expression",       "EXPRESSION", 11, 128, 127, Kind::knob,  nullptr, nullptr },
};
#endif

inline constexpr int numParams = (int) (sizeof (params) / sizeof (params[0]));

inline int findParam (const char* id)
{
    for (int i = 0; i < numParams; ++i)
    {
        const char* a = params[i].id;
        const char* b = id;
        while (*a != 0 && *a == *b) { ++a; ++b; }
        if (*a == 0 && *b == 0)
            return i;
    }
    return -1;
}

// Parameter value (knob 0-127, choice index, toggle 0/1) to the controller value sent.
inline int toController (const Param& p, int v)
{
    if (p.kind == Kind::toggle)
        return v != 0 ? 127 : 0;
    if (p.kind == Kind::choice && p.ccValues != nullptr)
        return p.ccValues[v < 0 ? 0 : (v >= p.numValues ? p.numValues - 1 : v)];
    return v < 0 ? 0 : (v > 127 ? 127 : v);
}

//==============================================================================
// Starting presets. Values in the order of params[]; panel entries are what to set by hand.
struct Preset
{
    const char* name;
    int values[numParams];
};

#if VOLCA_KEYS
// voice octave detune vcoEg | cutoff peak vcfEg | rate pitchInt cutInt wave trig | A DR S | time fb tempoDly | porta expr
inline constexpr Preset presets[] = {
    { "Init",              { 0, 2,   0,  0,  100,  0,  64,  64,  0,  0, 1, 0,   0,  64, 127,  64,   0, 0,   0, 127 } },
    { "Poly Pad",          { 0, 2,  25,  0,   70, 20,  40,  30,  8, 20, 1, 0,  70,  90, 110,  80,  60, 0,   0, 127 } },
    { "Fifth Lead Delay",  { 3, 3,  30, 20,   60, 80,  85,  48, 10, 35, 1, 0,   5,  70,  90,  72,  64, 0,  20, 127 } },
    { "Unison Bass",       { 1, 1,  40,  0,   45, 60, 100,  64,  0,  0, 1, 0,   0,  50,  40,   0,   0, 0,  10, 127 } },
    { "Ring Bells",        { 4, 3,  10, 70,   90, 40,  30,  64,  0,  0, 1, 0,   0,  80,   0,  90,  70, 1,   0, 127 } },
    { "Octave Pluck",      { 2, 2,  15, 10,   50, 70, 110,  64,  0,  0, 1, 0,   0,  35,   0, 100,  45, 1,   0, 127 } },
};
#else
// rate int wave amp pitch cut | octave p1 p2 p3 w1 w2 w3 | cutoff peak | A DR egInt sus ampEg | slide gate expr
inline constexpr Preset presets[] = {
    { "Init",              { 64,  0, 0, 0, 0, 1,  2, 64, 64, 64, 0, 0, 0,  64,  30,   0, 64,  64, 0, 1,  64, 100, 127 } },
    { "Acid 303-ish",      { 70, 40, 1, 0, 0, 1,  2, 64, 66, 62, 1, 0, 0,  50,  95,   0, 45, 100, 0, 1,  50,  90, 127 } },
    { "Fat Unison",        { 64,  0, 0, 0, 0, 1,  2, 64, 66, 61, 0, 0, 0,  70,  30,   0, 60,  70, 1, 1,  30, 110, 127 } },
    { "Sub Octaves",       { 64,  0, 0, 0, 0, 1,  1, 64, 64, 64, 1, 0, 1,  40,  20,   0, 80,  40, 1, 1,  20, 120, 127 } },
    { "Wobble",            { 90, 90, 0, 0, 0, 1,  2, 64, 65, 63, 0, 1, 0,  45,  80,   0, 70,  50, 1, 1,  40, 110, 127 } },
    { "Square Pluck",       { 64,  0, 0, 0, 0, 1,  3, 64, 64, 64, 1, 1, 0,  35,  60,   0, 30, 110, 0, 1,  60,  60, 127 } },
};
#endif

inline constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));
} // namespace volca
