#pragma once

// Roland D-10 (LA synthesis): the tone and patch layouts, value display and the SysEx of the
// MIDI Implementation (owner's manual, v1.00 21/12/1987, section 5-6). Model ID 16H, RQ1 11H, DT1 12H,
// addresses of 3 x 7 bits, Roland checksum. The device ID is the Unit Number less 1 (17-32, default 17).
//
// A tone is a Common block (0EH bytes) and four Partial blocks (3AH bytes each): 246 bytes in all.
// The editor edits the Tone Temporary area of one part (Upper/Lower in Performance mode, part 1-8 in
// Multi Timbral mode) with one DT1 per changed byte: the unit plays the change at once, its memory
// stays as it is until a Write Request.

#include <array>
#include <cstdint>
#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

namespace d10
{
//==============================================================================
// Layout

constexpr int commonBytes = 0x0e, partialBytes = 0x3a, numPartials = 4;
constexpr int toneBytes = commonBytes + numPartials * partialBytes;   // 246
constexpr int patchBytes = 0x26;                                      // 38
constexpr int toneNameLength = 10, patchNameLength = 16;

using Tone = std::array<uint8_t, toneBytes>;
using Patch = std::array<uint8_t, patchBytes>;

inline int partialBase (int p) { return commonBytes + p * partialBytes; }

namespace common
{
constexpr int name = 0x00, structure12 = 0x0a, structure34 = 0x0b, mute = 0x0c, envMode = 0x0d;
}

namespace partial
{
constexpr int pitchCoarse = 0x00, pitchFine = 0x01, pitchKeyf = 0x02, bender = 0x03, waveform = 0x04, pcmWave = 0x05,
              pulseWidth = 0x06, pwVelo = 0x07,
              penvDepth = 0x08, penvVelo = 0x09, penvTimeKeyf = 0x0a, penvT1 = 0x0b, penvT2 = 0x0c, penvT3 = 0x0d, penvT4 = 0x0e,
              penvL0 = 0x0f, penvL1 = 0x10, penvL2 = 0x11, penvEnd = 0x13,
              lfoRate = 0x14, lfoDepth = 0x15, modSens = 0x16,
              cutoff = 0x17, resonance = 0x18, tvfKeyf = 0x19, tvfBiasPoint = 0x1a, tvfBiasLevel = 0x1b,
              tvfEnvDepth = 0x1c, tvfEnvVelo = 0x1d, tvfDepthKeyf = 0x1e, tvfTimeKeyf = 0x1f,
              tvfT1 = 0x20, tvfT2 = 0x21, tvfT3 = 0x22, tvfT4 = 0x24, tvfL1 = 0x25, tvfL2 = 0x26, tvfSustain = 0x28,
              tvaLevel = 0x29, tvaVelo = 0x2a, tvaBiasPoint1 = 0x2b, tvaBiasLevel1 = 0x2c, tvaBiasPoint2 = 0x2d,
              tvaBiasLevel2 = 0x2e, tvaTimeKeyf = 0x2f, tvaTimeVelo = 0x30,
              tvaT1 = 0x31, tvaT2 = 0x32, tvaT3 = 0x33, tvaT4 = 0x35, tvaL1 = 0x36, tvaL2 = 0x37, tvaSustain = 0x39;
}

namespace patchOff
{
constexpr int keyMode = 0x00, split = 0x01, lowerGroup = 0x02, lowerNumber = 0x03, upperGroup = 0x04, upperNumber = 0x05,
              lowerShift = 0x06, upperShift = 0x07, lowerFine = 0x08, upperFine = 0x09, lowerBender = 0x0a, upperBender = 0x0b,
              lowerAssign = 0x0c, upperAssign = 0x0d, lowerReverb = 0x0e, upperReverb = 0x0f, reverbMode = 0x10,
              reverbTime = 0x11, reverbLevel = 0x12, balance = 0x13, level = 0x14, name = 0x15;
}

//==============================================================================
// Value display

enum class Show
{
    plain,       // the number as it is
    plus1,       // 0-n shown 1-n+1
    center50,    // 0-100 shown -50..+50
    center7,     // 0-14 shown -7..+7
    center24,    // 0-48 shown -24..+24
    minus12,     // 0-12 shown -12..0
    note,        // 0-96 = C1..C9
    biasPoint,   // 0-63 <A1..<C7, 64-127 >A1..>C7
    choices      // a list
};

struct Field
{
    const char* id;      // AU parameter id part
    const char* name;    // shown on the panel and in the host
    int offset;          // in the Common block, or in a Partial block
    int minValue, maxValue, defaultValue;
    Show show;
    const char* choices; // "|"-separated when show == choices
};

inline const char* const keyfollowChoices = "-1|-1/2|-1/4|0|1/8|1/4|3/8|1/2|5/8|3/4|7/8|1|5/4|3/2|2|s1|s2";
inline const char* const structureChoices = "1 S+S|2 S+R(SS)|3 P+S|4 P+R(PS)|5 S+R(SP)|6 P+P|7 P+R(PP)|8 S,S|9 P,P|10 R(SS)|11 R(PS)|12 R(SP)|13 R(PP)";

inline const std::vector<Field>& commonFields()
{
    static const std::vector<Field> f {
        { "struct12", "Structure 1&2", common::structure12, 0, 12, 0, Show::choices, structureChoices },
        { "struct34", "Structure 3&4", common::structure34, 0, 12, 0, Show::choices, structureChoices },
        { "envmode",  "ENV Mode",      common::envMode,     0, 1, 0,  Show::choices, "Normal|No sustain" },
    };
    return f;
}

inline const std::vector<Field>& partialFields()
{
    using namespace partial;
    static const std::vector<Field> f {
        { "coarse",  "Pitch Coarse",     pitchCoarse, 0, 96, 36, Show::note, nullptr },
        { "fine",    "Pitch Fine",       pitchFine, 0, 100, 50, Show::center50, nullptr },
        { "keyf",    "Pitch Keyfollow",  pitchKeyf, 0, 16, 11, Show::choices, keyfollowChoices },
        { "bender",  "Bender",           bender, 0, 1, 1, Show::choices, "Off|On" },
        { "wave",    "Waveform/Bank",    waveform, 0, 3, 0, Show::choices, "SQU/1|SAW/1|SQU/2|SAW/2" },
        { "pcm",     "PCM Wave",         pcmWave, 0, 127, 0, Show::plus1, nullptr },
        { "pw",      "Pulse Width",      pulseWidth, 0, 100, 0, Show::plain, nullptr },
        { "pwvelo",  "PW Velo Sens",     pwVelo, 0, 14, 7, Show::center7, nullptr },
        { "pdepth",  "P-ENV Depth",      penvDepth, 0, 10, 0, Show::plain, nullptr },
        { "pvelo",   "P-ENV Velo Sens",  penvVelo, 0, 3, 0, Show::plain, nullptr },
        { "ptkf",    "P-ENV Time Keyf",  penvTimeKeyf, 0, 4, 0, Show::plain, nullptr },
        { "pt1",     "P-ENV Time 1",     penvT1, 0, 100, 0, Show::plain, nullptr },
        { "pt2",     "P-ENV Time 2",     penvT2, 0, 100, 0, Show::plain, nullptr },
        { "pt3",     "P-ENV Time 3",     penvT3, 0, 100, 0, Show::plain, nullptr },
        { "pt4",     "P-ENV Time 4",     penvT4, 0, 100, 0, Show::plain, nullptr },
        { "pl0",     "P-ENV Level 0",    penvL0, 0, 100, 50, Show::center50, nullptr },
        { "pl1",     "P-ENV Level 1",    penvL1, 0, 100, 50, Show::center50, nullptr },
        { "pl2",     "P-ENV Level 2",    penvL2, 0, 100, 50, Show::center50, nullptr },
        { "pend",    "P-ENV End Level",  penvEnd, 0, 100, 50, Show::center50, nullptr },
        { "lforate", "LFO Rate",         lfoRate, 0, 100, 0, Show::plain, nullptr },
        { "lfodep",  "LFO Depth",        lfoDepth, 0, 100, 0, Show::plain, nullptr },
        { "modsens", "Mod Sens",         modSens, 0, 100, 0, Show::plain, nullptr },
        { "cutoff",  "TVF Cutoff",       cutoff, 0, 100, 100, Show::plain, nullptr },
        { "reso",    "TVF Resonance",    resonance, 0, 30, 0, Show::plain, nullptr },
        { "fkeyf",   "TVF Keyfollow",    tvfKeyf, 0, 14, 3, Show::choices, "-1|-1/2|-1/4|0|1/8|1/4|3/8|1/2|5/8|3/4|7/8|1|5/4|3/2|2" },
        { "fbiasp",  "TVF Bias Point",   tvfBiasPoint, 0, 127, 64, Show::biasPoint, nullptr },
        { "fbiasl",  "TVF Bias Level",   tvfBiasLevel, 0, 14, 7, Show::center7, nullptr },
        { "fdepth",  "TVF ENV Depth",    tvfEnvDepth, 0, 100, 0, Show::plain, nullptr },
        { "fvelo",   "TVF ENV Velo",     tvfEnvVelo, 0, 100, 0, Show::plain, nullptr },
        { "fdkf",    "TVF Depth Keyf",   tvfDepthKeyf, 0, 4, 0, Show::plain, nullptr },
        { "ftkf",    "TVF Time Keyf",    tvfTimeKeyf, 0, 4, 0, Show::plain, nullptr },
        { "ft1",     "TVF Time 1",       tvfT1, 0, 100, 0, Show::plain, nullptr },
        { "ft2",     "TVF Time 2",       tvfT2, 0, 100, 0, Show::plain, nullptr },
        { "ft3",     "TVF Time 3",       tvfT3, 0, 100, 0, Show::plain, nullptr },
        { "ft4",     "TVF Time 4",       tvfT4, 0, 100, 0, Show::plain, nullptr },
        { "fl1",     "TVF Level 1",      tvfL1, 0, 100, 100, Show::plain, nullptr },
        { "fl2",     "TVF Level 2",      tvfL2, 0, 100, 100, Show::plain, nullptr },
        { "fsus",    "TVF Sustain",      tvfSustain, 0, 100, 100, Show::plain, nullptr },
        { "level",   "TVA Level",        tvaLevel, 0, 100, 80, Show::plain, nullptr },
        { "avelo",   "TVA Velo Sens",    tvaVelo, 0, 100, 50, Show::center50, nullptr },
        { "abiasp1", "TVA Bias Point 1", tvaBiasPoint1, 0, 127, 64, Show::biasPoint, nullptr },
        { "abiasl1", "TVA Bias Level 1", tvaBiasLevel1, 0, 12, 12, Show::minus12, nullptr },
        { "abiasp2", "TVA Bias Point 2", tvaBiasPoint2, 0, 127, 0, Show::biasPoint, nullptr },
        { "abiasl2", "TVA Bias Level 2", tvaBiasLevel2, 0, 12, 12, Show::minus12, nullptr },
        { "atkf",    "TVA Time Keyf",    tvaTimeKeyf, 0, 4, 0, Show::plain, nullptr },
        { "atvelo",  "TVA Time Velo",    tvaTimeVelo, 0, 4, 0, Show::plain, nullptr },
        { "at1",     "TVA Time 1",       tvaT1, 0, 100, 0, Show::plain, nullptr },
        { "at2",     "TVA Time 2",       tvaT2, 0, 100, 0, Show::plain, nullptr },
        { "at3",     "TVA Time 3",       tvaT3, 0, 100, 0, Show::plain, nullptr },
        { "at4",     "TVA Time 4",       tvaT4, 0, 100, 30, Show::plain, nullptr },
        { "al1",     "TVA Level 1",      tvaL1, 0, 100, 100, Show::plain, nullptr },
        { "al2",     "TVA Level 2",      tvaL2, 0, 100, 100, Show::plain, nullptr },
        { "asus",    "TVA Sustain",      tvaSustain, 0, 100, 100, Show::plain, nullptr },
    };
    return f;
}

inline int findPartialField (int offset)
{
    const auto& f = partialFields();
    for (size_t i = 0; i < f.size(); ++i)
        if (f[i].offset == offset)
            return (int) i;
    return -1;
}

inline std::string noteName (int n)   // 0 = C1
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return std::string (names[n % 12]) + std::to_string (n / 12 + 1);
}

inline std::string choiceAt (const char* list, int index)
{
    std::string s (list);
    size_t start = 0;
    for (int i = 0; i < index; ++i)
    {
        start = s.find ('|', start);
        if (start == std::string::npos)
            return std::to_string (index);
        ++start;
    }
    const auto end = s.find ('|', start);
    return s.substr (start, end == std::string::npos ? std::string::npos : end - start);
}

inline std::string signedText (int v) { return v > 0 ? "+" + std::to_string (v) : std::to_string (v); }

inline std::string display (const Field& f, int v)
{
    switch (f.show)
    {
        case Show::plus1:    return std::to_string (v + 1);
        case Show::center50: return signedText (v - 50);
        case Show::center7:  return signedText (v - 7);
        case Show::center24: return signedText (v - 24);
        case Show::minus12:  return std::to_string (v - 12);
        case Show::note:     return noteName (v);
        case Show::biasPoint:
        {
            // 0-63 "<" (below the point), 64-127 ">" (above), the point from A1 (= key 33) up.
            const int key = 33 + (v & 63);
            static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            return std::string (v < 64 ? "<" : ">") + names[key % 12] + std::to_string (key / 12 - 1);
        }
        case Show::choices:  return f.choices != nullptr ? choiceAt (f.choices, v) : std::to_string (v);
        case Show::plain:
        default:             return std::to_string (v);
    }
}

//==============================================================================
// Structures: what each partial of a pair is (synth or PCM) and how the pair is combined.

struct Structure { bool firstPcm, secondPcm; enum Mix { mixed, ringMix, stereo, ringOnly } pairing; };

inline Structure structure (int value)   // 0-12
{
    static const Structure s[13] {
        { false, false, Structure::mixed },     { false, false, Structure::ringMix }, { true, false, Structure::mixed },
        { true, false, Structure::ringMix },  { false, true, Structure::ringMix },  { true, true, Structure::mixed },
        { true, true, Structure::ringMix },   { false, false, Structure::stereo },  { true, true, Structure::stereo },
        { false, false, Structure::ringOnly },{ true, false, Structure::ringOnly }, { false, true, Structure::ringOnly },
        { true, true, Structure::ringOnly },
    };
    return s[value < 0 ? 0 : (value > 12 ? 12 : value)];
}

inline bool isPcmPartial (const Tone& t, int p)
{
    const auto s = structure (t[(size_t) (p < 2 ? common::structure12 : common::structure34)]);
    return (p % 2 == 0) ? s.firstPcm : s.secondPcm;
}

inline std::string toneName (const Tone& t)
{
    std::string s;
    for (int i = 0; i < toneNameLength; ++i)
    {
        const auto c = t[(size_t) (common::name + i)];
        s += (c >= 32 && c < 127) ? (char) c : ' ';
    }
    return s;
}

inline void setToneName (Tone& t, const std::string& name)
{
    for (int i = 0; i < toneNameLength; ++i)
    {
        const char c = i < (int) name.size() ? name[(size_t) i] : ' ';
        t[(size_t) (common::name + i)] = (uint8_t) ((c >= 32 && c < 127) ? c : ' ');
    }
}

inline std::string patchName (const Patch& p)
{
    std::string s;
    for (int i = 0; i < patchNameLength; ++i)
    {
        const auto c = p[(size_t) (patchOff::name + i)];
        s += (c >= 32 && c < 127) ? (char) c : ' ';
    }
    return s;
}

// A plain starting tone: one synth partial (structure 1, partial 1 only), saw wave, open filter.
inline Tone initTone()
{
    Tone t {};
    setToneName (t, "Init Tone");
    t[common::structure12] = 0;
    t[common::structure34] = 0;
    t[common::mute] = 0x01;
    t[common::envMode] = 0;
    for (int p = 0; p < numPartials; ++p)
        for (const auto& f : partialFields())
            t[(size_t) (partialBase (p) + f.offset)] = (uint8_t) f.defaultValue;
    return t;
}

//==============================================================================
// Names from the owner's manual (appendix tables d, g)

inline const char* presetToneName (int group, int number)   // group 0 = a, 1 = b; number 0-63
{
    static const char* a[64] = {
        "AcouPiano1", "AcouPiano2", "AcouPiano3", "Honky-Tonk", "ElecPiano1", "ElecPiano2", "ElecPiano3", "ElecPiano4",
        "ElecOrgan1", "ElecOrgan2", "ElecOrgan3", "ElecOrgan4", "PipeOrgan1", "PipeOrgan2", "PipeOrgan3", "Accordion",
        "Harpsi 1", "Harpsi 2", "Harpsi 3", "Clav 1", "Clav 2", "Clav 3", "Celesta 1", "Celesta 2",
        "Violin 1", "Violin 2", "Cello 1", "Cello 2", "Contrabass", "Pizzicato", "Harp 1", "Harp 2",
        "Strings 1", "Strings 2", "Strings 3", "Strings 4", "Brass 1", "Brass 2", "Brass 3", "Brass 4",
        "Trumpet 1", "Trumpet 2", "Trombone 1", "Trombone 2", "Horn", "Fr Horn", "Engl Horn", "Tuba",
        "Flute 1", "Flute 2", "Piccolo", "Recorder", "Pan Pipes", "Bottleblow", "Breathpipe", "Whistle",
        "Sax 1", "Sax 2", "Sax 3", "Clarinet 1", "Clarinet 2", "Oboe", "Bassoon", "Harmonica" };
    static const char* b[64] = {
        "Fantasy", "Harmo Pan", "Chorale", "Glasses", "Soundtrack", "Atmosphere", "Warm Bell", "Space Horn",
        "Echo Bell", "Ice Rains", "Oboe 2002", "Echo Pan", "Bell Swing", "Reso Synth", "Steam Pad", "VibeString",
        "Syn Lead 1", "Syn Lead 2", "Syn Lead 3", "Syn Lead 4", "Syn Bass 1", "Syn Bass 2", "Syn Bass 3", "Syn Bass 4",
        "AcouBass 1", "AcouBass 2", "ElecBass 1", "ElecBass 2", "SlapBass 1", "SlapBass 2", "Fretless 1", "Fretless 2",
        "Vibe", "Glock", "Marimba", "Xylophone", "Guitar 1", "Guitar 2", "Elec Gtr 1", "Elec Gtr 2",
        "Koto", "Shamisen", "Jamisen", "Sho", "Shakuhachi", "WadaikoSet", "Sitar", "Steel Drum",
        "Tech Snare", "Elec Tom", "Revrse Cym", "Ethno Hit", "Timpani", "Triangle", "Wind Bell", "Tube Bell",
        "Orche Hit", "Bird Tweet", "OneNoteJam", "Telephone", "Typewriter", "Insect", "WaterBells", "JungleTune" };
    if (number < 0 || number > 63) return "";
    return group == 0 ? a[number] : (group == 1 ? b[number] : "");
}

inline std::string pcmName (int bank, int wave)   // bank 0/1, wave 0-127
{
    static const char* b1[128] = {
        "Bass Drum-1", "Bass Drum-2", "Bass Drum-3", "Snare Drum-1", "Snare Drum-2", "Snare Drum-3", "Snare Drum-4", "Tom Tom-1",
        "Tom Tom-2", "High-Hat", "High-Hat (Loop)", "Crash Cymbal-1", "Crash Cymbal-2 (Loop)", "Ride Cymbal-1", "Ride Cymbal-2 (Loop)", "Cup",
        "China Cymbal-1", "China Cymbal-2 (Loop)", "Rim Shot", "Hand Clap", "Mute High Conga", "Conga", "Bongo", "Cowbell",
        "Tambourine", "Agogo", "Claves", "Timbale High", "Timbale Low", "Cabasa", "Timpani Attack", "Timpani",
        "Acoustic Piano High", "Acoustic Piano Low", "Piano Forte Thump", "Organ Percussion", "Trumpet", "Lips", "Trombone", "Clarinet",
        "Flute High", "Flute Low", "Steamer", "Indian Flute", "Breath", "Vibraphone High", "Vibraphone Low", "Marimba",
        "Xylophone High", "Xylophone Low", "Kalimba", "Wind Bell", "Chime Bar", "Hammer", "Guiro", "Chink",
        "Nails", "Fretless Bass", "Pull Bass", "Slap Bass", "Thump Bass", "Acoustic Bass", "Electric Bass", "Gut Guitar",
        "Steel Guitar", "Dirty Guitar", "Pizzicato", "Harp", "Contrabass", "Cello", "Violin-1", "Violin-2",
        "Koto", "Draw bars (Loop)", "High Organ (Loop)", "Low Organ (Loop)", "Trumpet (Loop)", "Trombone (Loop)", "Sax-1 (Loop)", "Sax-2 (Loop)",
        "Reed (Loop)", "Slap Bass (Loop)", "Acoustic Bass (Loop)", "Electric Bass-1 (Loop)", "Electric Bass-2 (Loop)", "Gut Guitar (Loop)", "Steel Guitar (Loop)", "Electric Guitar (Loop)",
        "Clav (Loop)", "Cello (Loop)", "Violin (Loop)", "Electric Piano-1 (Loop)", "Electric Piano-2 (Loop)", "Harpsichord-1 (Loop)", "Harpsichord-2 (Loop)", "Telephone Bell (Loop)",
        "Female Voice-1 (Loop)", "Female Voice-2 (Loop)", "Male Voice-1 (Loop)", "Male Voice-2 (Loop)", "Spectrum-1 (Loop)", "Spectrum-2 (Loop)", "Spectrum-3 (Loop)", "Spectrum-4 (Loop)",
        "Spectrum-5 (Loop)", "Spectrum-6 (Loop)", "Spectrum-7 (Loop)", "Spectrum-8 (Loop)", "Spectrum-9 (Loop)", "Spectrum-10 (Loop)", "Noise (Loop)", "Shot-1",
        "Shot-2", "Shot-3", "Shot-4", "Shot-5", "Shot-6", "Shot-7", "Shot-8", "Shot-9",
        "Shot-10", "Shot-11", "Shot-12", "Shot-13", "Shot-14", "Shot-15", "Shot-16", "Shot-17" };
    if (wave < 0 || wave > 127) return "";
    if (bank == 0) return b1[wave];
    // Bank 2: the rhythm sounds again (pitch not affected by master tuning), then loops and jams.
    if (wave < 30) return std::string (b1[wave]) + "*";
    if (wave < 94) return "Loop-" + std::to_string (wave - 29);
    return "Jam-" + std::to_string (wave - 93) + " (Loop)";
}

// "a01", "b64", "i12", "r05"
inline std::string toneRef (int group, int number)
{
    static const char g[] = { 'a', 'b', 'i', 'r' };
    const int n = number + 1;
    return std::string (1, g[group & 3]) + (n < 10 ? "0" : "") + std::to_string (n);
}

// Patch / timbre memory number 0-127 as on the panel: A11..A88, B11..B88
inline std::string memoryRef (int n)
{
    const int bank = n / 64, group = (n % 64) / 8 + 1, number = n % 8 + 1;
    return std::string (1, bank == 0 ? 'A' : 'B') + std::to_string (group) + std::to_string (number);
}

//==============================================================================
// SysEx

namespace sysex
{
using Bytes = std::vector<uint8_t>;

constexpr uint8_t roland = 0x41, model = 0x16, rq1 = 0x11, dt1 = 0x12;

// 7-bit addresses as a single number: AA BB CC = AA*16384 + BB*128 + CC.
constexpr int addr (int a, int b, int c) { return (a << 14) | (b << 7) | c; }

constexpr int toneTempBase = addr (0x04, 0x00, 0x00);
constexpr int patchTemp = addr (0x03, 0x04, 0x00);
constexpr int timbreTempBase = addr (0x03, 0x00, 0x00);
constexpr int timbreMemory = addr (0x05, 0x00, 0x00);
constexpr int patchMemory = addr (0x07, 0x00, 0x00);
constexpr int toneMemory = addr (0x08, 0x00, 0x00);
constexpr int rhythmSetup = addr (0x09, 0x00, 0x00);
constexpr int systemArea = addr (0x10, 0x00, 0x00);
constexpr int display = addr (0x20, 0x00, 0x00);
constexpr int writeRequest = addr (0x40, 0x00, 0x00);
constexpr int writeResult = addr (0x40, 0x10, 0x00);

inline int toneTemp (int part) { return toneTempBase + part * toneBytes; }   // part 0-7 (0 = Upper, 1 = Lower)
inline int toneMemorySlot (int slot) { return toneMemory + slot * 0x100; }    // i01-i64, 256 bytes apart

inline void putAddr (Bytes& b, int a)
{
    b.push_back ((uint8_t) ((a >> 14) & 0x7f));
    b.push_back ((uint8_t) ((a >> 7) & 0x7f));
    b.push_back ((uint8_t) (a & 0x7f));
}

// Roland checksum over address and data (or size): the low 7 bits of the total plus the checksum are 0.
inline uint8_t checksum (const uint8_t* from, const uint8_t* to)
{
    int sum = 0;
    for (auto* p = from; p != to; ++p)
        sum += *p;
    return (uint8_t) ((128 - (sum & 0x7f)) & 0x7f);
}

inline Bytes header (int device, uint8_t command) { return { 0xf0, roland, (uint8_t) (device & 0x7f), model, command }; }

inline Bytes finish (Bytes b)
{
    b.push_back (checksum (b.data() + 5, b.data() + b.size()));
    b.push_back (0xf7);
    return b;
}

inline Bytes request (int device, int address, int size)
{
    auto b = header (device, rq1);
    putAddr (b, address);
    putAddr (b, size);
    return finish (std::move (b));
}

inline Bytes dataSet (int device, int address, const uint8_t* data, size_t n)
{
    auto b = header (device, dt1);
    putAddr (b, address);
    b.insert (b.end(), data, data + n);
    return finish (std::move (b));
}

inline Bytes dataSet (int device, int address, std::initializer_list<uint8_t> data)
{
    const std::vector<uint8_t> v (data);
    return dataSet (device, address, v.data(), v.size());
}

// A block as one DT1 per chunk (128 bytes at most, as the family's own dumps).
inline std::vector<Bytes> dataSetChunks (int device, int address, const uint8_t* data, size_t n, size_t chunk = 128)
{
    std::vector<Bytes> out;
    for (size_t i = 0; i < n; i += chunk)
        out.push_back (dataSet (device, address + (int) i, data + i, std::min (chunk, n - i)));
    return out;
}

// Write Request: tone of part p into internal tone i01-i64; patch (Performance) into A11-B88.
inline Bytes writeTone (int device, int part, int slot) { return dataSet (device, writeRequest + 2 * part, { (uint8_t) slot, 0 }); }
inline Bytes writePatch (int device, int number) { return dataSet (device, addr (0x40, 0x03, 0x00), { (uint8_t) number, 0 }); }
inline Bytes showText (int device, const std::string& text)
{
    std::vector<uint8_t> v (32, ' ');
    for (size_t i = 0; i < text.size() && i < 32; ++i)
        v[i] = (uint8_t) text[i];
    return dataSet (device, display, v.data(), v.size());
}

struct Parsed
{
    bool valid = false, checksumOk = false;
    int device = -1, command = -1, address = 0;
    Bytes data;   // DT1 payload
};

inline Parsed parse (const uint8_t* m, size_t n)
{
    Parsed p;
    if (n < 6 || m[0] != 0xf0 || m[1] != roland || m[3] != model || m[n - 1] != 0xf7)
        return p;
    p.valid = true;
    p.device = m[2];
    p.command = m[4];
    if ((p.command == dt1 || p.command == rq1) && n >= 10)
    {
        p.address = (m[5] << 14) | (m[6] << 7) | m[7];
        p.checksumOk = checksum (m + 5, m + n - 2) == m[n - 2];
        p.data.assign (m + 8, m + n - 2);   // DT1: the data; RQ1: the three size bytes
    }
    return p;
}
inline Parsed parse (const Bytes& b) { return parse (b.data(), b.size()); }

// Every complete F0..F7 message in a .syx file or a stream.
inline std::vector<Bytes> split (const uint8_t* d, size_t n)
{
    std::vector<Bytes> out;
    Bytes cur;
    bool in = false;
    for (size_t i = 0; i < n; ++i)
    {
        if (d[i] == 0xf0) { cur.assign (1, 0xf0); in = true; }
        else if (in) { cur.push_back (d[i]); if (d[i] == 0xf7) { out.push_back (cur); in = false; } }
    }
    return out;
}

// The tone in a set of DT1 messages that cover [base, base + 246), from any address that holds a tone
// (temporary area of a part or a tone memory slot). Returns false if any byte is missing.
inline bool collectBlock (const std::vector<Bytes>& messages, int base, uint8_t* out, int size)
{
    std::vector<bool> have ((size_t) size, false);
    for (const auto& m : messages)
    {
        const auto p = parse (m);
        if (! p.valid || p.command != dt1 || ! p.checksumOk)
            continue;
        for (size_t i = 0; i < p.data.size(); ++i)
        {
            const int a = p.address + (int) i - base;
            if (a >= 0 && a < size)
            {
                out[a] = p.data[i];
                have[(size_t) a] = true;
            }
        }
    }
    for (auto h : have)
        if (! h) return false;
    return true;
}
} // namespace sysex
} // namespace d10
