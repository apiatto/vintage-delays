#pragma once

// Roland MKS-70 (Super JX) with the Vecoven 3.x firmware: tone and patch data, and the SysEx messages.
// Source: Vecoven JX-10/MKS-70 manual v3.21, section 7.0c (MIDI implementation), cross-checked against
// the PG-800 Online editor (pg-800.com) for the 3.x waveform order and channel use.
//
//   F0 41 op ch 24 lv gg ... F7      op 34 PGR, 35 APR (all parameters), 36 IPR (one parameter), 37 BLD (bulk dump)
//                                    ch = control channel - 1, lv 20 = tone, 30 = patch, gg tone 01 = A (upper), 02 = B (lower)
//   IPR tone    F0 41 36 ch 24 20 gg pp vv F7
//   IPR patch   F0 41 36 ch 24 30 01 pp vv F7
//   APR tone    F0 41 35 ch 24 20 gg [59 bytes: addresses 00-3A] F7
//   APR patch   F0 41 35 ch 24 30 01 [51 bytes: addresses 00-32] F7
//   BLD tone    F0 41 37 ch 24 20 grp 00 tn [59 bytes] F7          grp 01 internal, 02 cartridge
//   BLD patch   F0 41 37 ch 24 30 grp 00 pn [96 nibbles] F7
// No checksum, no handshake. Stepped values use the top two bits (00, 20, 40, 60).

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace mks
{
constexpr int toneBytes = 0x3b;        // 59: addresses 00-3A
constexpr int patchBytes = 0x35;       // 53: addresses 00-34 (33 and 34 travel only as IPR)
constexpr int patchAprBytes = 0x33;    // 51: what a patch APR carries
constexpr int toneNameLength = 10;
constexpr int patchNameLength = 18;

using Tone = std::array<uint8_t, toneBytes>;
using Patch = std::array<uint8_t, patchBytes>;

enum class Type
{
    value,      // 0-127, raw byte
    steps,      // a choice, written as one of `raw`
    onOff,      // 0/1
    number,     // 0..maxValue, raw byte (tone number, chase mode)
    shift,      // chromatic shift -24..+24: 00-18 up, 68-7F down
    keyMode,    // patch 18 + 33 together
    bendRange   // patch 17 + 34 together
};

struct Field
{
    const char* key;
    const char* name;
    int address;
    Type type;
    const char* choices;          // steps / keyMode / bendRange: names separated by '|'
    std::array<uint8_t, 6> raw;   // steps: the byte written for each choice
    int maxValue;                 // number: the highest value
    int defaultValue;             // in host terms (choice index, value, semitones)
};

constexpr std::array<uint8_t, 6> q4 { 0x00, 0x20, 0x40, 0x60, 0, 0 };
constexpr std::array<uint8_t, 6> q3 { 0x00, 0x20, 0x40, 0, 0, 0 };

inline constexpr Field toneFields[] = {
    { "dco1Range",  "DCO-1 Range",        0x0b, Type::steps, "16'|8'|4'|2'", q4, 0, 1 },
    { "dco1Wave",   "DCO-1 Waveform",     0x0c, Type::steps, "Noise|Square|Pulse|Saw", q4, 0, 3 },
    { "dco1Tune",   "DCO-1 Tune",         0x0d, Type::value, nullptr, {}, 0, 64 },
    { "dco1Lfo",    "DCO-1 LFO Depth",    0x0e, Type::value, nullptr, {}, 0, 0 },
    { "dco1Env",    "DCO-1 Env Depth",    0x0f, Type::value, nullptr, {}, 0, 0 },
    { "dco2Range",  "DCO-2 Range",        0x10, Type::steps, "16'|8'|4'|2'", q4, 0, 1 },
    { "dco2Wave",   "DCO-2 Waveform",     0x11, Type::steps, "Noise|Square|Pulse|Saw", q4, 0, 3 },
    { "xmod",       "DCO Cross Mod",      0x12, Type::steps, "Off|Sync 1|Sync 2|X-Mod", q4, 0, 0 },
    { "dco2Tune",   "DCO-2 Tune",         0x13, Type::value, nullptr, {}, 0, 64 },
    { "dco2Fine",   "DCO-2 Fine Tune",    0x14, Type::value, nullptr, {}, 0, 64 },
    { "dco2Lfo",    "DCO-2 LFO Depth",    0x15, Type::value, nullptr, {}, 0, 0 },
    { "dco2Env",    "DCO-2 Env Depth",    0x16, Type::value, nullptr, {}, 0, 0 },
    { "dcoDyn",     "DCO Dynamics",       0x1a, Type::steps, "Off|1|2|3", q4, 0, 0 },
    { "dcoEnvMode", "DCO Env Mode",       0x1b, Type::steps, "ENV2-|ENV2+|ENV1-|ENV1+", q4, 0, 3 },
    { "mixDco1",    "Mixer DCO-1",        0x1c, Type::value, nullptr, {}, 0, 100 },
    { "mixDco2",    "Mixer DCO-2",        0x1d, Type::value, nullptr, {}, 0, 0 },
    { "mixEnv",     "Mixer Env Depth",    0x1e, Type::value, nullptr, {}, 0, 0 },
    { "mixDyn",     "Mixer Dynamics",     0x1f, Type::steps, "Off|1|2|3", q4, 0, 0 },
    { "mixEnvMode", "Mixer Env Mode",     0x20, Type::steps, "ENV2-|ENV2+|ENV1-|ENV1+", q4, 0, 3 },
    { "hpf",        "HPF Cutoff",         0x21, Type::steps, "0|1|2|3", q4, 0, 0 },
    { "cutoff",     "VCF Cutoff",         0x22, Type::value, nullptr, {}, 0, 127 },
    { "res",        "VCF Resonance",      0x23, Type::value, nullptr, {}, 0, 0 },
    { "vcfLfo",     "VCF LFO Depth",      0x24, Type::value, nullptr, {}, 0, 0 },
    { "vcfEnv",     "VCF Env Depth",      0x25, Type::value, nullptr, {}, 0, 0 },
    { "vcfKey",     "VCF Key Follow",     0x26, Type::value, nullptr, {}, 0, 0 },
    { "vcfDyn",     "VCF Dynamics",       0x27, Type::steps, "Off|1|2|3", q4, 0, 0 },
    { "vcfEnvMode", "VCF Env Mode",       0x28, Type::steps, "ENV2-|ENV2+|ENV1-|ENV1+", q4, 0, 3 },
    { "vcaLevel",   "VCA Level",          0x29, Type::value, nullptr, {}, 0, 100 },
    { "vcaDyn",     "VCA Dynamics",       0x2a, Type::steps, "Off|1|2|3", q4, 0, 0 },
    { "chorus",     "Chorus",             0x2b, Type::steps, "Off|1|2", q3, 0, 0 },
    { "lfoWave",    "LFO Waveform",       0x2c, Type::steps, "Random|Square|Triangle", q3, 0, 2 },
    { "lfoDelay",   "LFO Delay",          0x2d, Type::value, nullptr, {}, 0, 0 },
    { "lfoRate",    "LFO Rate",           0x2e, Type::value, nullptr, {}, 0, 64 },
    { "env1A",      "ENV-1 Attack",       0x2f, Type::value, nullptr, {}, 0, 0 },
    { "env1D",      "ENV-1 Decay",        0x30, Type::value, nullptr, {}, 0, 0 },
    { "env1S",      "ENV-1 Sustain",      0x31, Type::value, nullptr, {}, 0, 127 },
    { "env1R",      "ENV-1 Release",      0x32, Type::value, nullptr, {}, 0, 0 },
    { "env1Key",    "ENV-1 Key Follow",   0x33, Type::steps, "Off|1|2|3", q4, 0, 0 },
    { "env2A",      "ENV-2 Attack",       0x34, Type::value, nullptr, {}, 0, 0 },
    { "env2D",      "ENV-2 Decay",        0x35, Type::value, nullptr, {}, 0, 0 },
    { "env2S",      "ENV-2 Sustain",      0x36, Type::value, nullptr, {}, 0, 127 },
    { "env2R",      "ENV-2 Release",      0x37, Type::value, nullptr, {}, 0, 20 },
    { "env2Key",    "ENV-2 Key Follow",   0x38, Type::steps, "Off|1|2|3", q4, 0, 0 },
    { "vcaEnvMode", "VCA Env Mode",       0x3a, Type::steps, "Gate|ENV2", { 0x00, 0x40, 0, 0, 0, 0 }, 0, 1 },
};
constexpr int numToneFields = (int) (sizeof (toneFields) / sizeof (toneFields[0]));

constexpr std::array<uint8_t, 6> assignRaw { 0x00, 0x01, 0x02, 0x04, 0x05, 0x06 };

inline constexpr Field patchFields[] = {
    { "keyMode",    "Key Mode",           0x18, Type::keyMode, "Dual|Split|Whole A|Whole B|X-Fade|T-Voice", {}, 0, 0 },
    { "balance",    "A/B Balance",        0x12, Type::value, nullptr, {}, 0, 64 },
    { "dualDetune", "Dual Detune",        0x13, Type::value, nullptr, {}, 0, 0 },
    { "splitA",     "Split Point A",      0x14, Type::value, nullptr, {}, 0, 60 },
    { "splitB",     "Split Point B",      0x15, Type::value, nullptr, {}, 0, 59 },
    { "portaTime",  "Portamento Time",    0x16, Type::value, nullptr, {}, 0, 0 },
    { "bendRange",  "Bend Range",         0x17, Type::bendRange, "2|3|4|7|12", {}, 0, 0 },
    { "volume",     "Total Volume",       0x19, Type::value, nullptr, {}, 0, 100 },
    { "atVibrato",  "AT Vibrato",         0x1a, Type::value, nullptr, {}, 0, 0 },
    { "atBrill",    "AT Brilliance",      0x1b, Type::value, nullptr, {}, 0, 0 },
    { "atVolume",   "AT Volume",          0x1c, Type::value, nullptr, {}, 0, 0 },
    { "aTone",      "Tone A Number",      0x1d, Type::number, nullptr, {}, 99, 0 },
    { "aShift",     "Tone A Shift",       0x1e, Type::shift, nullptr, {}, 0, 0 },
    { "aAssign",    "Tone A Assign",      0x1f, Type::steps, "Poly 1|Unison 1|Mono 1|Poly 2|Unison 2|Mono 2", assignRaw, 0, 0 },
    { "aUnison",    "Tone A Unison Detune", 0x20, Type::value, nullptr, {}, 0, 0 },
    { "aHold",      "Tone A Hold",        0x21, Type::onOff, "Off|On", {}, 0, 1 },
    { "aLfo",       "Tone A LFO Depth",   0x22, Type::value, nullptr, {}, 0, 0 },
    { "aPorta",     "Tone A Portamento",  0x23, Type::onOff, "Off|On", {}, 0, 0 },
    { "aBender",    "Tone A Bender",      0x24, Type::onOff, "Off|On", {}, 0, 1 },
    { "bTone",      "Tone B Number",      0x26, Type::number, nullptr, {}, 99, 0 },
    { "bShift",     "Tone B Shift",       0x27, Type::shift, nullptr, {}, 0, 0 },
    { "bAssign",    "Tone B Assign",      0x28, Type::steps, "Poly 1|Unison 1|Mono 1|Poly 2|Unison 2|Mono 2", assignRaw, 0, 0 },
    { "bUnison",    "Tone B Unison Detune", 0x29, Type::value, nullptr, {}, 0, 0 },
    { "bHold",      "Tone B Hold",        0x2a, Type::onOff, "Off|On", {}, 0, 1 },
    { "bLfo",       "Tone B LFO Depth",   0x2b, Type::value, nullptr, {}, 0, 0 },
    { "bPorta",     "Tone B Portamento",  0x2c, Type::onOff, "Off|On", {}, 0, 0 },
    { "bBender",    "Tone B Bender",      0x2d, Type::onOff, "Off|On", {}, 0, 1 },
    { "chaseLevel", "Chase Level",        0x2f, Type::value, nullptr, {}, 0, 0 },
    { "chaseMode",  "Chase Mode",         0x30, Type::steps, "A-B|A-B-B|A-B-A", { 0, 1, 2, 0, 0, 0 }, 0, 0 },
    { "chaseTime",  "Chase Time",         0x31, Type::value, nullptr, {}, 0, 40 },
    { "chasePlay",  "Chase Play",         0x32, Type::onOff, "Off|On", {}, 0, 0 },
};
constexpr int numPatchFields = (int) (sizeof (patchFields) / sizeof (patchFields[0]));

inline int numChoices (const Field& f)
{
    if (f.choices == nullptr)
        return 0;
    int n = 1;
    for (const char* c = f.choices; *c != 0; ++c)
        if (*c == '|') ++n;
    return n;
}

// Host range of a field.
inline int minOf (const Field& f) { return f.type == Type::shift ? -24 : 0; }
inline int maxOf (const Field& f)
{
    switch (f.type)
    {
        case Type::value:     return 127;
        case Type::number:    return f.maxValue;
        case Type::shift:     return 24;
        case Type::onOff:     return 1;
        case Type::steps: case Type::keyMode: case Type::bendRange: return numChoices (f) - 1;
    }
    return 127;
}

template <size_t N>
int getField (const std::array<uint8_t, N>& d, const Field& f)
{
    const int b = d[(size_t) f.address] & 0x7f;
    switch (f.type)
    {
        case Type::value:   return b;
        case Type::number:  return b > f.maxValue ? f.maxValue : b;
        case Type::onOff:   return b != 0 ? 1 : 0;
        case Type::shift:   return b <= 0x18 ? b : (b >= 0x68 ? b - 0x80 : 0);
        case Type::steps:
        {
            // The choice whose byte is the largest one not above the stored byte.
            const int n = numChoices (f);
            int best = 0;
            for (int i = 0; i < n; ++i)
                if (f.raw[(size_t) i] <= b && f.raw[(size_t) i] >= f.raw[(size_t) best])
                    best = i;
            return best;
        }
        case Type::keyMode:
        {
            if constexpr (N > 0x33)
            {
                const int bb = d[0x33];
                if (bb == 1) return 4;
                if (bb == 2) return 5;
            }
            return b <= 3 ? b : 0;
        }
        case Type::bendRange:
        {
            if constexpr (N > 0x34)
                if (d[0x34] == 1) return 4;
            return (b >> 5) & 3;
        }
    }
    return b;
}

template <size_t N>
void setField (std::array<uint8_t, N>& d, const Field& f, int v)
{
    auto& b = d[(size_t) f.address];
    switch (f.type)
    {
        case Type::value:   b = (uint8_t) (v < 0 ? 0 : v > 127 ? 127 : v); break;
        case Type::number:  b = (uint8_t) (v < 0 ? 0 : v > f.maxValue ? f.maxValue : v); break;
        case Type::onOff:   b = (uint8_t) (v != 0 ? 1 : 0); break;
        case Type::shift:   v = v < -24 ? -24 : v > 24 ? 24 : v; b = (uint8_t) (v >= 0 ? v : 0x80 + v); break;
        case Type::steps:   v = v < 0 ? 0 : v >= numChoices (f) ? numChoices (f) - 1 : v; b = f.raw[(size_t) v]; break;
        case Type::keyMode:
            if constexpr (N > 0x33)
            {
                b = (uint8_t) (v <= 3 ? v : 0);
                d[0x33] = (uint8_t) (v == 4 ? 1 : v == 5 ? 2 : 0);
            }
            break;
        case Type::bendRange:
            if constexpr (N > 0x34)
            {
                if (v >= 4) d[0x34] = 1;
                else { d[0x34] = 0; b = (uint8_t) (v << 5); }
            }
            break;
    }
}

inline void setName (uint8_t* d, int length, const char* text)
{
    bool ended = false;
    for (int i = 0; i < length; ++i)
    {
        char c = ended ? ' ' : text[i];
        if (c == 0) { ended = true; c = ' '; }
        if (c < 32 || c > 126) c = ' ';
        d[i] = (uint8_t) c;
    }
}

// Firmware before Vecoven 3.0 stored the digits of names typed on the panel as 00-09: those become '0'-'9'.
inline uint8_t nameChar (uint8_t c)
{
    if (c <= 9) return (uint8_t) ('0' + c);
    return (c >= 32 && c < 127) ? c : (uint8_t) ' ';
}

inline void repairName (uint8_t* d, int length)
{
    for (int i = 0; i < length; ++i)
        d[i] = nameChar (d[i]);
}

inline void getName (const uint8_t* d, int length, char* out)
{
    for (int i = 0; i < length; ++i)
        out[i] = (char) nameChar (d[i]);
    out[length] = 0;
}

inline Tone initTone()
{
    Tone t {};
    for (const auto& f : toneFields)
        setField (t, f, f.defaultValue);
    setName (t.data(), toneNameLength, "INIT TONE");
    return t;
}

inline Patch initPatch()
{
    Patch p {};
    for (const auto& f : patchFields)
        setField (p, f, f.defaultValue);
    setName (p.data(), patchNameLength, "INIT PATCH");
    return p;
}

//==============================================================================
namespace sysex
{
using Bytes = std::vector<uint8_t>;
constexpr uint8_t PGR = 0x34, APR = 0x35, IPR = 0x36, BLD = 0x37;
constexpr uint8_t levelTone = 0x20, levelPatch = 0x30;

inline Bytes ipr (int ch, uint8_t level, int group, int address, int value)
{
    return { 0xf0, 0x41, IPR, (uint8_t) (ch & 15), 0x24, level, (uint8_t) (group & 0x7f),
             (uint8_t) (address & 0x7f), (uint8_t) (value & 0x7f), 0xf7 };
}
inline Bytes toneParameter (int ch, int tone, int address, int value)  { return ipr (ch, levelTone, tone == 0 ? 1 : 2, address, value); }
inline Bytes patchParameter (int ch, int address, int value)           { return ipr (ch, levelPatch, 1, address, value); }

inline Bytes toneApr (int ch, int tone, const Tone& t)
{
    Bytes b { 0xf0, 0x41, APR, (uint8_t) (ch & 15), 0x24, levelTone, (uint8_t) (tone == 0 ? 1 : 2) };
    for (auto v : t) b.push_back (v & 0x7f);
    b.push_back (0xf7);
    return b;
}

inline Bytes patchApr (int ch, const Patch& p)
{
    Bytes b { 0xf0, 0x41, APR, (uint8_t) (ch & 15), 0x24, levelPatch, 0x01 };
    for (int i = 0; i < patchAprBytes; ++i) b.push_back (p[(size_t) i] & 0x7f);
    b.push_back (0xf7);
    return b;
}

enum class Kind { none, other, toneApr, patchApr, toneIpr, patchIpr, tonePgr, patchPgr, toneBld, patchBld };

struct Parsed
{
    Kind kind = Kind::none;
    int channel = 0;
    int group = 0;       // tone: 1 = A, 2 = B; BLD: 1 internal, 2 cartridge
    int address = 0;     // IPR
    int value = 0;       // IPR value, PGR / BLD number
    std::vector<uint8_t> data;
};

inline Parsed parse (const uint8_t* m, size_t n)
{
    Parsed p;
    if (n < 2 || m[0] != 0xf0)
        return p;
    if (n < 8 || m[1] != 0x41 || m[4] != 0x24 || m[n - 1] != 0xf7)
    {
        p.kind = Kind::other;
        return p;
    }
    p.kind = Kind::other;
    p.channel = m[3] & 15;
    const uint8_t op = m[2], level = m[5];
    p.group = m[6];
    const bool tone = level == levelTone, patch = level == levelPatch;
    if (! tone && ! patch)
        return p;
    const uint8_t* body = m + 7;
    const size_t bodyLen = n - 8;
    switch (op)
    {
        case IPR:
            if (bodyLen >= 2)
            {
                p.kind = tone ? Kind::toneIpr : Kind::patchIpr;
                p.address = body[0] & 0x7f;
                p.value = body[1] & 0x7f;
            }
            break;
        case PGR:
            if (bodyLen >= 1)
            {
                p.kind = tone ? Kind::tonePgr : Kind::patchPgr;
                p.value = body[0] & 0x7f;
            }
            break;
        case APR:
            p.kind = tone ? Kind::toneApr : Kind::patchApr;
            p.data.assign (body, body + bodyLen);
            break;
        case BLD:
            if (bodyLen >= 2)
            {
                p.kind = tone ? Kind::toneBld : Kind::patchBld;
                p.value = body[1] & 0x7f;
                p.data.assign (body + 2, body + bodyLen);
            }
            break;
        default: break;
    }
    return p;
}

// Data of a tone APR or tone BLD into a tone image. Shorter data keeps the rest of the image.
inline bool toneFromData (const std::vector<uint8_t>& data, Tone& t)
{
    if (data.size() < (size_t) toneBytes - 1)
        return false;
    for (size_t i = 0; i < (size_t) toneBytes && i < data.size(); ++i)
        t[i] = data[i] & 0x7f;
    repairName (t.data(), toneNameLength);
    return true;
}

inline bool patchFromData (const std::vector<uint8_t>& data, Patch& p)
{
    if (data.size() < (size_t) patchAprBytes - 2)
        return false;
    for (size_t i = 0; i < (size_t) patchBytes && i < data.size(); ++i)
        p[i] = data[i] & 0x7f;
    repairName (p.data(), patchNameLength);
    return true;
}

// A patch of a bulk dump: 96 nibbles (high first) = 48 bytes, packed. The layout is not documented by
// Roland or Vecoven; it was worked out on Ale's unit by comparing the bulk dump with the APR the unit
// sends for the same patch (62 patches, every field matched). b[n] = byte n of the 48:
//   0-17 name; 18-22 = 12-16 (bit 7 of 18 = bend bit 5); 20/21 bit 7 = key mode bits 1/0;
//   23-26 = 19-1C (bit 7 of 25 = 33 X-Fade, bit 7 of 26 = bend bit 6); 27 = 1D, bit 7 = 21 hold A;
//   28 = 1E; 29 = 20; 30 = 22, bit 7 = 23 porta A; 31 bit 0 = 24 bender A;
//   32 = 26, bit 7 = 2A hold B; 33 = 27; 34 = 29; 35 = 2B, bit 7 = 2C porta B; 36 bit 0 = 2D bender B;
//   37 = 2F, bit 7 = chase mode bit 1; 38 = 31, bit 7 = chase mode bit 0; 39/40 bits 5-7 = 1F/28 assign;
//   45 bit 7 = 32 chase play; 47 bit 0 = 34 bend 12. The rest is not part of the APR.
inline bool patchFromBld (const std::vector<uint8_t>& nibbles, Patch& p)
{
    if (nibbles.size() < 96)
        return false;
    uint8_t b[48];
    for (int i = 0; i < 48; ++i)
        b[i] = (uint8_t) (((nibbles[(size_t) (2 * i)] & 15) << 4) | (nibbles[(size_t) (2 * i + 1)] & 15));
    auto lo = [&] (int n) { return (uint8_t) (b[n] & 0x7f); };
    auto hi = [&] (int n) { return (b[n] >> 7) & 1; };
    p = Patch {};
    for (int i = 0; i < patchNameLength; ++i)
        p[(size_t) i] = b[i];
    repairName (p.data(), patchNameLength);
    for (int i = 0; i < 5; ++i)
        p[(size_t) (0x12 + i)] = lo (18 + i);
    p[0x17] = (uint8_t) ((hi (18) << 5) | (hi (26) << 6));
    p[0x18] = (uint8_t) (hi (21) | (hi (20) << 1));
    for (int i = 0; i < 4; ++i)
        p[(size_t) (0x19 + i)] = lo (23 + i);
    p[0x1d] = lo (27);  p[0x1e] = lo (28);  p[0x1f] = (uint8_t) ((b[39] >> 5) & 7);
    p[0x20] = lo (29);  p[0x21] = (uint8_t) hi (27);  p[0x22] = lo (30);  p[0x23] = (uint8_t) hi (30);
    p[0x24] = (uint8_t) (b[31] & 1);
    p[0x26] = lo (32);  p[0x27] = lo (33);  p[0x28] = (uint8_t) ((b[40] >> 5) & 7);
    p[0x29] = lo (34);  p[0x2a] = (uint8_t) hi (32);  p[0x2b] = lo (35);  p[0x2c] = (uint8_t) hi (35);
    p[0x2d] = (uint8_t) (b[36] & 1);
    p[0x2f] = lo (37);  p[0x30] = (uint8_t) (hi (38) | (hi (37) << 1));  p[0x31] = lo (38);
    p[0x32] = (uint8_t) hi (45);
    p[0x33] = (uint8_t) hi (25);
    p[0x34] = (uint8_t) (b[47] & 1);
    return true;
}
} // namespace sysex
} // namespace mks
