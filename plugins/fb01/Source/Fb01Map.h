#pragma once

// Yamaha FB-01 (1986): voice and configuration data, from the owner's manual, section 6 "MIDI"
// (printed pages 47-57, /mnt/project-files/fb01/fb01-midi-spec.md).
//
// A voice is 64 bytes; the operator data sits in four 8-byte blocks at $10, $18, $20, $28. Every voice
// parameter is a bit field of one byte, sent as a "parameter change" with the byte's offset + $40 and the
// byte value split into two nibbles. The editor keeps the whole 64-byte image so reserved bytes and the user
// code go back to the unit unchanged.
//
// The FB-01 front panel cannot edit any of this: the editor is the only way to program a sound.

#include <array>
#include <cstdint>
#include <cstring>

namespace fb
{
inline constexpr int voiceBytes = 64;
inline constexpr int configBytes = 160;
inline constexpr int instrumentBytes = 16;
inline constexpr int numInstruments = 8;
inline constexpr int nameLength = 7;          // voice name: 7 ASCII characters
inline constexpr int configNameLength = 8;

using Voice = std::array<uint8_t, voiceBytes>;
using Config = std::array<uint8_t, configBytes>;

// Operators as the algorithm charts number them (OP1 = the carrier of algorithm 1) and the data block
// that holds each one. Verified on 2/12/2026 with Ale's RAM banks (DX21_3, DX21_4): the block at $28 has
// total level 0 in 23 of 24 voices (OP1, a carrier in every algorithm), and in algorithm 5 the loud blocks
// are $18 and $28 (OP3 and OP1, its carriers). So the blocks run OP4, OP3, OP2, OP1 (OPM M1, C1, M2, C2).
inline constexpr int blockOfOperator[4] = { 3, 2, 1, 0 };   // OP1..OP4 -> data block #0..#3
inline constexpr int operatorBlockBase (int block) { return 0x10 + 8 * block; }

// Carriers of each algorithm (bit n = OP n+1), as on the DX21/TX81Z charts that share these algorithms.
inline constexpr int carrierMask[8] = { 0x1, 0x1, 0x1, 0x1, 0x5, 0x7, 0x7, 0xf };
inline bool isCarrier (int algorithm, int op) { return (carrierMask[algorithm & 7] >> op) & 1; }

enum class Format { plain, level, signedTranspose, detune1, choice, onOff };

// A bit field of the voice. op < 0: a voice-wide parameter at absolute byte `offset`;
// op 0-3: an operator parameter at `offset` inside that operator's block.
struct Field
{
    const char* key;       // parameter id suffix ("ar") or full id ("algorithm")
    const char* name;
    int op;                // -1 voice, 0-3 = OP1-OP4 (filled in for the operator table)
    int offset, shift, bits;
    int minValue, maxValue, defaultValue;
    Format format;
    const char* choices;   // Format::choice / onOff: names separated by '|'
};

inline constexpr Field voiceFields[] = {
    { "algorithm",  "Algorithm",          -1, 0x0c, 0, 3, 0, 7,   0, Format::plain, nullptr },
    { "feedback",   "Feedback",           -1, 0x0c, 3, 3, 0, 7,   0, Format::plain, nullptr },
    { "transpose",  "Transpose",          -1, 0x0f, 0, 8, -24, 24, 0, Format::signedTranspose, nullptr },
    { "lfoSpeed",   "LFO Speed",          -1, 0x08, 0, 8, 0, 255, 0, Format::plain, nullptr },
    { "amd",        "LFO AMD",            -1, 0x09, 0, 7, 0, 127, 0, Format::plain, nullptr },
    { "lfoLoad",    "LFO Load",           -1, 0x09, 7, 1, 0, 1,   1, Format::onOff, "Off|On" },
    { "pmd",        "LFO PMD",            -1, 0x0a, 0, 7, 0, 127, 0, Format::plain, nullptr },
    { "lfoSync",    "LFO Sync",           -1, 0x0a, 7, 1, 0, 1,   0, Format::onOff, "Off|On" },
    { "lfoWave",    "LFO Wave",           -1, 0x0e, 5, 2, 0, 3,   2, Format::choice, "Saw|Square|Triangle|S/H" },
    { "pms",        "PMS",                -1, 0x0d, 4, 3, 0, 7,   0, Format::plain, nullptr },
    { "ams",        "AMS",                -1, 0x0d, 0, 2, 0, 3,   0, Format::plain, nullptr },
    { "polyMono",   "Poly/Mono",          -1, 0x3a, 7, 1, 0, 1,   0, Format::choice, "Poly|Mono" },
    { "portamento", "Portamento Time",    -1, 0x3a, 0, 7, 0, 127, 0, Format::plain, nullptr },
    { "pmdControl", "PMD Controller",     -1, 0x3b, 4, 3, 0, 4,   0, Format::choice, "Off|Touch|Wheel|Breath|Foot" },
    { "pitchBend",  "Pitch Bend Range",   -1, 0x3b, 0, 4, 0, 12,  2, Format::plain, nullptr },
};

// Operator parameters; offsets inside the 8-byte block. "enable" lives in voice byte $0B (see below).
inline constexpr Field operatorFields[] = {
    { "enable",   "On",               0, 0x0b, 3, 1, 0, 1,   1, Format::onOff, "Off|On" },
    { "level",    "Level",            0, 0,    0, 7, 0, 127, 127, Format::level, nullptr },   // 127 - TL
    { "ar",       "Attack Rate",      0, 4,    0, 5, 0, 31,  31, Format::plain, nullptr },
    { "d1r",      "Decay 1 Rate",     0, 5,    0, 5, 0, 31,  0, Format::plain, nullptr },
    { "sl",       "Sustain Level",    0, 7,    4, 4, 0, 15,  0, Format::plain, nullptr },
    { "d2r",      "Decay 2 Rate",     0, 6,    0, 5, 0, 31,  0, Format::plain, nullptr },
    { "rr",       "Release Rate",     0, 7,    0, 4, 0, 15,  7, Format::plain, nullptr },
    { "mult",     "Multiple",         0, 3,    0, 4, 0, 15,  1, Format::plain, nullptr },
    { "dt1",      "Detune 1",         0, 3,    4, 3, 0, 7,   0, Format::detune1, nullptr },
    { "dt2",      "Detune 2",         0, 6,    6, 2, 0, 3,   0, Format::plain, nullptr },
    { "rateScale","Rate Scaling",     0, 4,    6, 2, 0, 3,   0, Format::plain, nullptr },
    { "klsType",  "Level Scaling Type", 0, -1, 0, 2, 0, 3,   0, Format::plain, nullptr },  // bits in $01.7 and $03.7
    { "klsDepth", "Level Scaling Depth", 0, 2, 4, 4, 0, 15,  0, Format::plain, nullptr },
    { "tlAdjust", "Level Adjust",     0, 2,    0, 4, 0, 15,  0, Format::plain, nullptr },
    { "velLevel", "Velocity > Level", 0, 1,    4, 3, 0, 7,   0, Format::plain, nullptr },
    { "velAttack","Velocity > Attack",0, 5,    5, 2, 0, 3,   0, Format::plain, nullptr },
    { "am",       "AM Enable",        0, 5,    7, 1, 0, 1,   0, Format::onOff, "Off|On" },
};

inline constexpr int numVoiceFields = (int) (sizeof (voiceFields) / sizeof (voiceFields[0]));
inline constexpr int numOperatorFields = (int) (sizeof (operatorFields) / sizeof (operatorFields[0]));
inline constexpr int numParams = numVoiceFields + 4 * numOperatorFields;

// Host parameter n: the voice fields first, then OP1's fields, OP2's, ...
struct ParamRef { const Field* field; int op; };
inline ParamRef paramRef (int index)
{
    if (index < numVoiceFields)
        return { &voiceFields[index], -1 };
    index -= numVoiceFields;
    return { &operatorFields[index % numOperatorFields], index / numOperatorFields };
}

inline int fieldMask (const Field& f) { return (1 << f.bits) - 1; }

// Absolute byte of a field for an operator (OP1-4) or the voice.
inline int fieldByte (const Field& f, int op)
{
    if (op < 0) return f.offset;
    if (std::strcmp (f.key, "enable") == 0) return 0x0b;
    return operatorBlockBase (blockOfOperator[op]) + f.offset;
}

inline int getField (const Voice& v, const Field& f, int op)
{
    if (op >= 0 && std::strcmp (f.key, "enable") == 0)
        return (v[0x0b] >> (3 + blockOfOperator[op])) & 1;
    if (op >= 0 && std::strcmp (f.key, "klsType") == 0)
    {
        const int base = operatorBlockBase (blockOfOperator[op]);
        return ((v[(size_t) base + 1] >> 7) & 1) | (((v[(size_t) base + 3] >> 7) & 1) << 1);
    }
    const int raw = (v[(size_t) fieldByte (f, op)] >> f.shift) & fieldMask (f);
    switch (f.format)
    {
        case Format::level:           return 127 - raw;
        case Format::signedTranspose: return (int) (int8_t) (uint8_t) raw;
        case Format::plain: case Format::detune1: case Format::choice: case Format::onOff:
        default:                      return raw;
    }
}

inline void setField (Voice& v, const Field& f, int op, int value)
{
    if (value < f.minValue) value = f.minValue;
    if (value > f.maxValue) value = f.maxValue;
    if (op >= 0 && std::strcmp (f.key, "enable") == 0)
    {
        const int bit = 3 + blockOfOperator[op];
        v[0x0b] = (uint8_t) ((v[0x0b] & ~(1 << bit)) | ((value & 1) << bit));
        return;
    }
    if (op >= 0 && std::strcmp (f.key, "klsType") == 0)
    {
        const size_t base = (size_t) operatorBlockBase (blockOfOperator[op]);
        v[base + 1] = (uint8_t) ((v[base + 1] & 0x7f) | ((value & 1) << 7));
        v[base + 3] = (uint8_t) ((v[base + 3] & 0x7f) | (((value >> 1) & 1) << 7));
        return;
    }
    int raw = value;
    if (f.format == Format::level) raw = 127 - value;
    if (f.format == Format::signedTranspose) raw = (uint8_t) (int8_t) value;
    const int mask = fieldMask (f) << f.shift;
    auto& b = v[(size_t) fieldByte (f, op)];
    b = (uint8_t) ((b & ~mask) | ((raw << f.shift) & mask));
}

// Name: 7 characters at $00.
inline void getName (const Voice& v, char out[nameLength + 1])
{
    for (int i = 0; i < nameLength; ++i)
        out[i] = (v[(size_t) i] >= 0x20 && v[(size_t) i] < 0x7f) ? (char) v[(size_t) i] : ' ';
    out[nameLength] = 0;
}

inline void setName (Voice& v, const char* name)
{
    bool ended = false;
    for (int i = 0; i < nameLength; ++i)
    {
        if (name[i] == 0) ended = true;
        const char c = ended ? ' ' : name[i];
        v[(size_t) i] = (uint8_t) ((c >= 0x20 && c < 0x7f) ? c : ' ');
    }
}

// A plain sine on OP1 (algorithm 1, the other operators silent): the starting point of a new instance.
inline Voice initVoice()
{
    Voice v {};
    setName (v, "INIT   ");
    for (int i = 0; i < numVoiceFields; ++i)
        setField (v, voiceFields[i], -1, voiceFields[i].defaultValue);
    for (int op = 0; op < 4; ++op)
        for (int i = 0; i < numOperatorFields; ++i)
            setField (v, operatorFields[i], op, operatorFields[i].defaultValue);
    for (int op = 1; op < 4; ++op)
        setField (v, operatorFields[1], op, 0);   // level 0 = silent modulators
    return v;
}

// Configuration: 8-character name, combine/LFO/key-code mode, then 8 instrument blocks of 16 bytes at $20.
namespace inst
{
enum : int { notes = 0, channel, keyHigh, keyLow, bank, voice, detune, octave, level, pan, lfoEnable,
             portamento, pitchBend, monoPoly, pmdControl };
inline constexpr int blockBase (int instrument) { return 0x20 + instrumentBytes * instrument; }
} // namespace inst

inline Config defaultConfig()
{
    // Configuration 17 ("single") as the manual describes it: instrument #1 with 8 notes on channel 1,
    // the others off, every voice from bank 3 (ROM1).
    Config c {};
    const char* name = "single  ";
    for (int i = 0; i < configNameLength; ++i) c[(size_t) i] = (uint8_t) name[i];
    for (int i = 0; i < numInstruments; ++i)
    {
        auto* b = c.data() + inst::blockBase (i);
        b[inst::notes] = i == 0 ? 8 : 0;
        b[inst::channel] = (uint8_t) i;
        b[inst::keyHigh] = 127;
        b[inst::keyLow] = 0;
        b[inst::bank] = 2;
        b[inst::voice] = (uint8_t) i;
        b[inst::detune] = 0;
        b[inst::octave] = 2;
        b[inst::level] = 127;
        b[inst::pan] = 64;
        b[inst::lfoEnable] = 1;
        b[inst::pitchBend] = 2;
    }
    return c;
}

// Factory ROM voices (manual page 7): banks 3-7 = ROM1-ROM5, 48 voices each.
inline constexpr const char* romVoiceNames[5][48] = {
    { "Brass", "Horn", "Trumpet", "LoStrig", "Strings", "Piano", "NewEP", "EGrand", "Jazz Gt", "EBass", "WodBass", "EOrgan1",
      "EOrgan2", "POrgan1", "POrgan2", "Flute", "Picolo", "Oboe", "Clarine", "Glocken", "Vibes", "Xylophn", "Koto", "Zither",
      "Clav", "Harpsic", "Bells", "Harp", "SmadSyn", "Harmoni", "SteelDr", "Timpani", "LoStrg2", "Horn Lo", "Whistle", "zingPlp",
      "Metal", "Heavy", "FunkSyn", "Voices", "Marimba", "EBass2", "SnareDr", "RD Cymb", "Tom Tom", "Mars to", "Storm", "Windbel" },
    { "UpPiano", "Spiano", "Piano2", "Piano3", "Piano4", "Piano5", "PhGrand", "Grand", "DpGrand", "LPiano1", "LPiano2", "EGrand2",
      "Honkey1", "Honkey2", "Pfbell", "PfVibe", "NewEP2", "NewEP3", "NewEP4", "NewEP5", "EPiano1", "EPiano2", "EPiano3", "EPiano4",
      "EPiano5", "HighTin", "HardTin", "PercPf", "WoodPf", "EPStrng", "EPBrass", "Clav2", "Clav3", "Clav4", "FuzzClv", "MuteClv",
      "MuteCl2", "SynClv1", "SynClv2", "SynClv3", "SynClv4", "Harpsi2", "Harpsi3", "Harpsi4", "Harpsi5", "Circust", "Celeste", "Squeeze" },
    { "Horn2", "Horn3", "Horns", "Flugelh", "Trombon", "Trumpt2", "Brass2", "Brass3", "HardBr1", "HardBr2", "HardBr3", "HardBr4",
      "HuffBrs", "PercBr1", "PercBr2", "String1", "String2", "String3", "String4", "SoloVio", "RichSt1", "RichSt2", "RichSt3", "RichSt4",
      "Cello1", "Cello2", "LoStrg3", "LoStrg4", "LoStrg5", "Orchest", "5th Str", "Pizzic1", "Pizzic2", "Flute2", "Flute3", "Flute4",
      "Pan Flt", "SlowFlt", "5th Flt", "Oboe2", "Bassoon", "Reed", "Harmon2", "Harmon3", "Harmon4", "MonoSax", "Sax 1", "Sax 2" },
    { "FnkSyn2", "FnkSyn3", "SynOrgn", "SynFeed", "SynHarm", "SynClar", "SynLead", "HuffTak", "SoHeavy", "Hollow", "Schmooh", "MonoSyn",
      "Cheeky", "SynBell", "SynPluk", "EBass3", "RubBass", "SolBass", "PlukBas", "UprtBas", "Fretles", "FlapBs", "MonoBas", "SynBas1",
      "SynBas2", "SynBas3", "SynBas4", "SynBas5", "SynBas6", "SynBas7", "Marimb2", "Marimb3", "Xyloph2", "Vibe2", "Vibe3", "Glockn2",
      "TubeBe1", "TubeBe2", "Bells 2", "TempleG", "SteelDr", "ElectDr", "HandDr", "SynTimp", "clock", "Heifer", "SnareD2", "SnareD3" },
    { "JOrgan1", "JOrgan2", "COrgan1", "COrgan2", "EOrgan3", "EOrgan4", "EOrgan5", "EOrgan6", "EOrgan7", "EOrgan8", "SmlPipe", "MidPipe",
      "BigPipe", "SftPipe", "Organ", "Guitar", "Folk Gt", "PluckGt", "BriteGt", "Fuzz Gt", "Zither2", "Lute", "Banjo", "SftHarp",
      "Harp2", "Harp3", "SftKoto", "HitKoto", "Sitar1", "Sitar2", "HuffSyn", "Fantasy", "Synvoic", "M.Voice", "VSAR", "Racing",
      "Water", "WildWar", "Ghostie", "Wave", "Space 1", "SpChime", "SpTalk", "Winds", "Smash", "Alarm", "Helicop", "SineWav" },
};
} // namespace fb
