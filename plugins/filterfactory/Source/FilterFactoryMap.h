#pragma once

// Electrix Filter Factory (1999): front-panel controls and their MIDI controllers, from the original
// owner's manual v1.1 (section 4.2, MIDI Implementation Chart). The unit has no SysEx, no program memory
// and no program change: every control is a controller, sent and received on one channel (rear switch).
// CC 18 asks the unit to transmit the state of every control; CC 67 is Tap Tempo.

namespace ff
{
inline constexpr int defaultChannel = 15;   // Ale's unit (rear MIDI channel switch)
inline constexpr int ccDumpRequest = 18;
inline constexpr int ccTapTempo = 67;

enum class Kind { knob, choice, toggle };

struct Param
{
    const char* id;
    const char* name;
    int cc;
    int numValues;         // knob 128, choice its number of entries, toggle 2
    int defaultValue;
    Kind kind;
    const char* choices;   // Kind::choice: names separated by '|'
};

// Toggles go out as 0 / 127 and read 64 and above as on (manual: CC 11 and 16).
inline constexpr int toggleOn = 127;

inline constexpr Param params[] = {
    // BUZZ
    { "buzz",        "Buzz",             2, 128,   0, Kind::knob,   nullptr },
    { "trim",        "Buzz Trim",        3, 128,  64, Kind::knob,   nullptr },
    { "buzzEngage",  "Buzz Engage",      4,   2,   0, Kind::toggle, nullptr },
    // STEREO FILTER
    { "frequency",   "Frequency",        5, 128,  64, Kind::knob,   nullptr },
    { "resonance",   "Resonance",        7, 128,  32, Kind::knob,   nullptr },
    { "filterType",  "Filter Type",      8,   4,   0, Kind::choice, "Low Pass|High Pass|Band Pass|Notch" },
    { "filterEngage","Filter Engage",    9,   2,   1, Kind::toggle, nullptr },
    { "fourPole",    "4 Pole Mono",     16,   2,   0, Kind::toggle, nullptr },
    // LFO
    { "lfoWave",     "LFO Waveform",    10,   6,   2, Kind::choice, "Sawtooth|Inverse Sawtooth|Triangle|Square|Random|Env Follow" },
    { "singleShot",  "LFO Single Shot", 11,   2,   0, Kind::toggle, nullptr },
    { "lfoSpeed",    "LFO Speed",       12, 128,  40, Kind::knob,   nullptr },
    { "lfoDivision", "LFO Division",    13,   7,   0, Kind::choice, "1:1|2:1|3:1|4:1|6:1|1:2|1:4" },
    { "lfoDepth",    "LFO Depth",        1, 128,   0, Kind::knob,   nullptr },
    // GLOBAL
    { "mix",         "Effect Mix",       6, 128, 127, Kind::knob,   nullptr },
    { "bypass",      "Bypass",          17,   2,   0, Kind::toggle, nullptr },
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

// Parameter value (knob 0-127, choice index, toggle 0/1) to controller value and back.
inline int toController (const Param& p, int v) { return p.kind == Kind::toggle ? (v != 0 ? toggleOn : 0) : v; }

inline int fromController (const Param& p, int cc)
{
    if (p.kind == Kind::toggle)
        return cc >= 64 ? 1 : 0;
    if (p.kind == Kind::choice)
        return cc < p.numValues ? cc : p.numValues - 1;
    return cc;
}
} // namespace ff

namespace ff
{
// The "Artist Applications" of the owner's manual (section 3.2), turned into values. The manual gives
// knob positions: the Frequency legend is logarithmic (20 Hz-27 kHz over the travel), the other knobs
// are linear 0-10; "9 to 12 o'clock" is a third of the travel. Where it says "optional", "off" or
// "to taste" the preset takes the plain choice (buzz off, division 1:1, mix 100 % or 80 %).
struct Preset
{
    const char* name;
    // Values in the order of params[]: buzz, trim, buzzEngage, frequency, resonance, filterType,
    // filterEngage, fourPole, lfoWave, singleShot, lfoSpeed, lfoDivision, lfoDepth, mix, bypass.
    int values[15];
};

inline constexpr Preset presets[] = {
    { "Tap Tempo Filter Swoosh", { 0, 64, 0,  61, 51, 0, 1, 1, 1, 1, 42, 0,  64, 127, 0 } },
    { "Phase Shifter",           { 0, 64, 0,  44,  0, 3, 1, 1, 2, 0, 25, 0, 127, 127, 0 } },
    { "Funk Drum FX",            { 0, 64, 0,  31, 32, 2, 1, 0, 5, 0,  0, 0, 102, 100, 0 } },
};
inline constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));
static_assert (numParams == 15, "presets list one value per parameter");
} // namespace ff
