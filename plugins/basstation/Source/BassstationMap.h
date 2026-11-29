#pragma once

// Novation BassStation Rack (1995): parameters, MIDI controllers and factory programs,
// from the original manual (MIDI Implementation Chart v1.0, pages 5-10 and 18-21).
// Only the filter and the two envelopes have controllers (CC 105-118); every other sound parameter
// lives only in the program dump (format in BassstationSysex.h, decoded from captured dumps).

namespace bs
{
inline constexpr int numPrograms = 100;
inline constexpr int numFactoryPrograms = 40;   // 00-39 in ROM, 40-99 user (RAM)
inline constexpr int defaultChannel = 2;        // Ale's unit receives on channel 2
inline constexpr int defaultTxChannel = 1;      // ...and its knobs transmit on channel 1
inline constexpr int ccVolume = 7;

enum class Kind { unipolar, bipolar, choice, number };

struct Param
{
    const char* id;
    const char* name;
    int cc;              // -1: SysEx only
    int minValue, maxValue, defaultValue;
    Kind kind;
    const char* choices; // Kind::choice: names separated by '|'
};

// Order matters only for the host's parameter list.
inline constexpr Param params[] = {
    // Master volume section
    { "volume",       "Volume",                 ccVolume, 0, 127, 100, Kind::unipolar, nullptr },
    { "portamento",   "Portamento",             -1, 0, 127,   0, Kind::unipolar, nullptr },
    // LFO
    { "lfoSpeed",     "LFO Speed",              -1, 0, 127,  64, Kind::unipolar, nullptr },
    { "lfoDelay",     "LFO Delay",              -1, 0, 127,   0, Kind::unipolar, nullptr },
    { "lfoShape",     "LFO Shape",              -1, 0,   2,   1, Kind::choice,   "R'dom|Tri|Saw" },
    // Oscillators
    { "mix",          "Osc Mix",                -1, 0, 127,  64, Kind::bipolar,  nullptr },
    { "osc1Wave",     "Osc 1 Waveform",         -1, 0,   1,   0, Kind::choice,   "Saw|Pulse" },
    { "osc2Detune",   "Osc 2 Detune",           -1, 0, 127,  64, Kind::bipolar,  nullptr },
    { "osc2Semitone", "Osc 2 Semitone",         -1, 0,  12,   0, Kind::number,   nullptr },
    { "osc2Range",    "Osc 2 Range",            -1, 0,   3,   1, Kind::choice,   "16'|8'|4'|2'" },
    { "osc2Wave",     "Osc 2 Waveform",         -1, 0,   1,   0, Kind::choice,   "Saw|Pulse" },
    // Osc 1-2 mod/sync: the OSCILLATOR switch picks which oscillator the three knobs and PWM source edit
    { "sync",         "Osc 1-2 Sync",           -1, 0,   1,   0, Kind::choice,   "Off|On" },
    { "osc1EnvMod",   "Osc 1 Envelope Mod",     -1, 0, 127,  64, Kind::bipolar,  nullptr },
    { "osc1LfoMod",   "Osc 1 LFO Mod",          -1, 0, 127,  64, Kind::bipolar,  nullptr },
    { "osc1Pw",       "Osc 1 Pulse Width",      -1, 0, 127,  64, Kind::bipolar,  nullptr },
    { "osc1PwmSrc",   "Osc 1 PWM Source",       -1, 0,   2,   1, Kind::choice,   "Env 2|Man|LFO" },
    { "osc2EnvMod",   "Osc 2 Envelope Mod",     -1, 0, 127,  64, Kind::bipolar,  nullptr },
    { "osc2LfoMod",   "Osc 2 LFO Mod",          -1, 0, 127,  64, Kind::bipolar,  nullptr },
    { "osc2Pw",       "Osc 2 Pulse Width",      -1, 0, 127,  64, Kind::bipolar,  nullptr },
    { "osc2PwmSrc",   "Osc 2 PWM Source",       -1, 0,   2,   1, Kind::choice,   "Env 2|Man|LFO" },
    // Filter
    { "filterFreq",   "Filter Frequency",      105, 0, 127, 127, Kind::unipolar, nullptr },
    { "filterRes",    "Filter Resonance",      106, 0, 127,   0, Kind::unipolar, nullptr },
    { "filterMod",    "Filter Mod Depth",      107, 0, 127,  64, Kind::bipolar,  nullptr },
    { "filterSlope",  "Filter Cut-off Slope",   -1, 0,   1,   1, Kind::choice,   "12dB|24dB" },
    { "filterModSrc", "Filter Mod Source",      -1, 0,   1,   1, Kind::choice,   "LFO|Env 2" },
    // Envelopes
    { "env1Attack",   "Env 1 Attack",          108, 0, 127,   0, Kind::unipolar, nullptr },
    { "env1Decay",    "Env 1 Decay",           109, 0, 127,  64, Kind::unipolar, nullptr },
    { "env1Sustain",  "Env 1 Sustain",         110, 0, 127, 127, Kind::unipolar, nullptr },
    { "env1Release",  "Env 1 Release",         111, 0, 127,  20, Kind::unipolar, nullptr },
    { "env1Velocity", "Env 1 Velocity",        112, 0, 127,   0, Kind::unipolar, nullptr },
    { "env2Attack",   "Env 2 Attack",          114, 0, 127,   0, Kind::unipolar, nullptr },
    { "env2Decay",    "Env 2 Decay",           115, 0, 127,  64, Kind::unipolar, nullptr },
    { "env2Sustain",  "Env 2 Sustain",         116, 0, 127,  64, Kind::unipolar, nullptr },
    { "env2Release",  "Env 2 Release",         117, 0, 127,  20, Kind::unipolar, nullptr },
    { "env2Velocity", "Env 2 Velocity",        118, 0, 127,   0, Kind::unipolar, nullptr },
    { "trigger",      "Triggering",             -1, 0,   2,   2, Kind::choice,   "Autoglide|Single|Multi" },
    // Data entry functions saved with the program (keys 1-7 in UTILITY mode)
    { "bendRange",    "Pitch Bend Range",       -1, 0,  12,   2, Kind::number,   nullptr },
    { "wheelPitch",   "Pitch Mod Depth",        -1, 0,  15,   0, Kind::number,   nullptr },
    { "wheelFilter",  "Filter Mod Depth (wheel)", -1, 0, 15,  0, Kind::number,   nullptr },
    { "atPitch",      "Aftertouch Pitch Mod",   -1, -7,  7,   0, Kind::number,   nullptr },
    { "bthPitch",     "Breath Pitch Mod",       -1, -7,  7,   0, Kind::number,   nullptr },
    { "atFilter",     "Aftertouch Filter Mod",  -1, -7,  7,   0, Kind::number,   nullptr },
    { "bthFilter",    "Breath Filter Mod",      -1, -7,  7,   0, Kind::number,   nullptr },
    { "atEgBias",     "Aftertouch EG Bias",     -1, 0,  15,   0, Kind::number,   nullptr },
    { "bthEgBias",    "Breath EG Bias",         -1, 0,  15,   0, Kind::number,   nullptr },
    { "lfoClock",     "MIDI/LFO Clock Rate",    -1, 0,  15,   0, Kind::choice,
      "Off|2|3|4|6|8|9|12|16|18|24|32|36|48|72|96" },
};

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

// Keypad functions in UTILITY mode (key -> parameter), as printed under the data entry keys.
// Keys 8 (CV/Gate), 9 (Tuning) and 0 (Poly mode) are global settings, not part of a program.
inline constexpr const char* keypadParams[10] = {
    nullptr, "bendRange", "wheelPitch", "wheelFilter", "atPitch", "atFilter", "atEgBias", "lfoClock", nullptr, nullptr
};
// Second press of keys 4-6 switches to the breath version, as on the unit.
inline constexpr const char* keypadAltParams[10] = {
    nullptr, nullptr, nullptr, nullptr, "bthPitch", "bthFilter", "bthEgBias", nullptr, nullptr, nullptr
};
// Two-letter codes the unit shows for each function.
inline constexpr const char* keypadCodes[10]    = { "PL", "Pb", "Pd", "Fd", "AP", "AF", "AE", "LF", "CH", "tn" };
inline constexpr const char* keypadAltCodes[10] = { "",   "",   "",   "",   "bP", "bF", "bE", "",   "Ct", ""   };

inline constexpr const char* factoryProgramNames[numFactoryPrograms] = {
    "Moogbass", "Wow Bass", "Jacko Bass", "Soft Bass", "Electric Bass",
    "Birdland Bass", "Percussive Bass", "Eow Bass", "Power Bass", "Freakpower Bass",
    "TB303 Autoglide Bass", "Spitsine Bass", "TB303 Eow Bass", "TB303 Square Bass", "Thud Bass",
    "Ambient TB303", "Trance 1", "Trance 2", "Spit", "Rainman",
    "Yazoo Lead", "Organ Bass", "Clavy Lead", "Pluck Lead", "LFO Filter Fade Bass",
    "Square Bass", "Wow Bass 2", "Woweow Bass", "Hard Sync Lead", "Square Porta Lead",
    "Sync 0 Lead", "Sync 1 Lead", "PT Power Lead", "Love Don't Lead", "Duck Lead",
    "Olave Lead", "Whistle Lead", "Yaz2 Lead", "Sync 3 Lead", "Resonant Lead"
};
} // namespace bs
