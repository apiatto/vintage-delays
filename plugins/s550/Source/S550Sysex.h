// Roland S-550 system exclusive: addresses, nibble coding, message builders and parameter tables.
// Source: Roland S-550 Owner's Manual, "MIDI Implementation" v1.00 (1 Sep 1987), sections 3 and 4.
// See s550/s550-midi-spec.md in the project folder. Points marked [E] still have to be checked on the unit.
//
// Everything on the S-550 lives in RAM: a DT1 changes the working memory, never the floppy.
// Every 8-bit parameter takes two addresses: high nibble first, then low nibble (0000 aaaa, 0000 bbbb).
// Sample points take six nibbles (24 bits). Addresses and sizes are 4 bytes of 7 bits.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace s5
{
using Bytes = std::vector<uint8_t>;

constexpr uint8_t rolandId = 0x41, modelId = 0x1e;

enum Cmd : uint8_t
{
    RQ1 = 0x11, DT1 = 0x12,
    WSD = 0x40, RQD = 0x41, DAT = 0x42, ACK = 0x43, EOD = 0x45, ERR = 0x4e, RJC = 0x4f
};

// ---- Addresses ---------------------------------------------------------------------------------
// A linear address is the 28-bit value of the 4 seven-bit bytes.
constexpr uint32_t addr (int a, int b, int c, int d) { return (uint32_t) ((a << 21) | (b << 14) | (c << 7) | d); }

inline void putAddr (Bytes& m, uint32_t a)
{
    m.push_back ((uint8_t) ((a >> 21) & 0x7f));
    m.push_back ((uint8_t) ((a >> 14) & 0x7f));
    m.push_back ((uint8_t) ((a >> 7) & 0x7f));
    m.push_back ((uint8_t) (a & 0x7f));
}

inline uint32_t getAddr (const uint8_t* p)
{
    return (uint32_t) (((p[0] & 0x7f) << 21) | ((p[1] & 0x7f) << 14) | ((p[2] & 0x7f) << 7) | (p[3] & 0x7f));
}

constexpr int numPatches = 32, numTones = 64, patchesPerBlock = 16, tonesPerBlock = 32;
constexpr int patchBytes = 256, toneBytes = 128, functionBytes = 512, midiBytes = 256, swBytes = 4;
constexpr int numWaveBanks = 4, segmentsPerBank = 18, samplesPerSegment = 12288;
constexpr int samplesPerBank = segmentsPerBank * samplesPerSegment;   // 221184

// Sizes in addresses are twice the data bytes (one nibble per address).
constexpr uint32_t patchBase = addr (0, 0, 0, 0),  patchSpan = 2 * patchBytes;          // 00 00 04 00
constexpr uint32_t functionBase = addr (0, 1, 0, 0), functionSpan = 2 * functionBytes;  // 00 00 08 00
constexpr uint32_t midiBase = addr (0, 2, 0, 0),   midiSpan = 2 * midiBytes;            // 00 00 04 00
constexpr uint32_t toneBase = addr (0, 3, 0, 0),   toneSpan = 2 * toneBytes;            // 00 00 02 00
constexpr uint32_t swBase = addr (0, 4, 0, 0),     swSpan = 2 * swBytes;                // 00 00 00 08
constexpr uint32_t waveBase = addr (1, 0, 0, 0),   waveBankSpan = addr (0, 0x20, 0, 0);
constexpr uint32_t segmentSpan = 2 * samplesPerSegment;                                 // 00 01 40 00

constexpr uint32_t patchAddr (int n) { return patchBase + (uint32_t) n * patchSpan; }
constexpr uint32_t toneAddr (int n) { return toneBase + (uint32_t) n * toneSpan; }
constexpr uint32_t segmentAddr (int bank, int seg) { return waveBase + (uint32_t) bank * waveBankSpan + (uint32_t) seg * segmentSpan; }

static_assert (patchAddr (31) == addr (0, 0, 0x7c, 0), "patch 31");
static_assert (toneAddr (63) == addr (0, 3, 0x7e, 0), "tone 63");
static_assert (segmentSpan == addr (0, 1, 0x40, 0), "segment span");
static_assert (segmentAddr (1, 0) == addr (1, 0x20, 0, 0), "wave B");

// Display names: block I/II, then two octal-like digits. Patches: I-11..I-28, tones: I-11..I-48. [E]
inline std::string patchName (int n)
{
    const int b = n / patchesPerBlock, i = n % patchesPerBlock;
    return std::string (b ? "II-" : "I-") + char ('1' + i / 8) + char ('1' + i % 8);
}
inline std::string toneName (int n)
{
    const int b = n / tonesPerBlock, i = n % tonesPerBlock;
    return std::string (b ? "II-" : "I-") + char ('1' + i / 8) + char ('1' + i % 8);
}

// ---- Checksum and messages ---------------------------------------------------------------------
inline uint8_t checksum (const uint8_t* p, size_t n)
{
    int s = 0;
    for (size_t i = 0; i < n; ++i)
        s += p[i];
    return (uint8_t) ((128 - (s & 0x7f)) & 0x7f);
}

inline Bytes header (int dev, uint8_t cmd) { return { 0xf0, rolandId, (uint8_t) (dev & 0x0f), modelId, cmd }; }

// RQ1 / WSD / RQD: address + size (in addresses).
inline Bytes addressSize (int dev, uint8_t cmd, uint32_t a, uint32_t size)
{
    auto m = header (dev, cmd);
    putAddr (m, a);
    putAddr (m, size);
    m.push_back (checksum (m.data() + 5, 8));
    m.push_back (0xf7);
    return m;
}
inline Bytes rq1 (int dev, uint32_t a, uint32_t size) { return addressSize (dev, RQ1, a, size); }

// DT1 / DAT with raw nibble data (already split).
inline Bytes dataMessage (int dev, uint8_t cmd, uint32_t a, const uint8_t* nibbles, size_t n)
{
    auto m = header (dev, cmd);
    putAddr (m, a);
    m.insert (m.end(), nibbles, nibbles + n);
    m.push_back (checksum (m.data() + 5, 4 + n));
    m.push_back (0xf7);
    return m;
}

inline Bytes shortMessage (int dev, uint8_t cmd) { auto m = header (dev, cmd); m.push_back (0xf7); return m; }

// Bytes <-> nibbles.
inline Bytes toNibbles (const uint8_t* bytes, size_t n)
{
    Bytes out;
    out.reserve (n * 2);
    for (size_t i = 0; i < n; ++i)
    {
        out.push_back ((uint8_t) (bytes[i] >> 4));
        out.push_back ((uint8_t) (bytes[i] & 0x0f));
    }
    return out;
}

inline Bytes fromNibbles (const uint8_t* nib, size_t n)
{
    Bytes out;
    out.reserve (n / 2);
    for (size_t i = 0; i + 1 < n; i += 2)
        out.push_back ((uint8_t) (((nib[i] & 0x0f) << 4) | (nib[i + 1] & 0x0f)));
    return out;
}

// One parameter (one byte) at a block address + byte offset.
inline Bytes dt1Byte (int dev, uint32_t blockAddr, int byteOffset, uint8_t value)
{
    const uint8_t nib[2] = { (uint8_t) (value >> 4), (uint8_t) (value & 0x0f) };
    return dataMessage (dev, DT1, blockAddr + (uint32_t) (2 * byteOffset), nib, 2);
}

// A whole block (or a part of one), split into DT1 messages of at most maxNibbles data bytes.
inline std::vector<Bytes> dt1Block (int dev, uint32_t blockAddr, const uint8_t* bytes, size_t n, size_t maxNibbles = 256)
{
    std::vector<Bytes> out;
    const Bytes nib = toNibbles (bytes, n);
    for (size_t at = 0; at < nib.size(); at += maxNibbles)
    {
        const size_t len = std::min (maxNibbles, nib.size() - at);
        out.push_back (dataMessage (dev, DT1, blockAddr + (uint32_t) at, nib.data() + at, len));
    }
    return out;
}

// Samples: 12-bit two's complement in two bytes, 0aaa aaaa + 0bbb bb00.
inline void putSample (uint8_t* p, int s)
{
    const int u = s & 0xfff;
    p[0] = (uint8_t) ((u >> 5) & 0x7f);
    p[1] = (uint8_t) ((u & 0x1f) << 2);
}
inline int getSample (const uint8_t* p)
{
    int u = ((p[0] & 0x7f) << 5) | ((p[1] >> 2) & 0x1f);
    return u >= 2048 ? u - 4096 : u;
}

// ---- Parsing -----------------------------------------------------------------------------------
struct Parsed
{
    int dev = 0;
    uint8_t cmd = 0;
    uint32_t address = 0, size = 0;   // size: for RQ1/WSD/RQD
    Bytes nibbles;                    // DT1/DAT payload as received
    bool checksumOk = true;
};

inline std::optional<Parsed> parse (const uint8_t* d, size_t n)
{
    if (n < 6 || d[0] != 0xf0 || d[1] != rolandId || d[3] != modelId || d[n - 1] != 0xf7)
        return std::nullopt;
    Parsed p;
    p.dev = d[2];
    p.cmd = d[4];
    if (p.cmd == DT1 || p.cmd == DAT)
    {
        if (n < 12)
            return std::nullopt;
        p.address = getAddr (d + 5);
        p.nibbles.assign (d + 9, d + n - 2);
        p.checksumOk = checksum (d + 5, n - 7) == d[n - 2];
        return p;
    }
    if (p.cmd == RQ1 || p.cmd == WSD || p.cmd == RQD)
    {
        if (n != 15)
            return std::nullopt;
        p.address = getAddr (d + 5);
        p.size = getAddr (d + 9);
        p.checksumOk = checksum (d + 5, 8) == d[13];
        return p;
    }
    if (n == 6)
        return p;   // ACK, EOD, ERR, RJC
    return std::nullopt;
}

// Where an address falls.
enum class Area { none, patch, function, midi, tone, sw, wave };
struct Location { Area area = Area::none; int index = 0; int byteOffset = 0; };

inline Location locate (uint32_t a)
{
    if (a < functionBase)
        return { Area::patch, (int) (a / patchSpan), (int) (a % patchSpan) / 2 };
    if (a < functionBase + functionSpan)
        return { Area::function, 0, (int) (a - functionBase) / 2 };
    if (a >= midiBase && a < midiBase + midiSpan)
        return { Area::midi, 0, (int) (a - midiBase) / 2 };
    if (a >= toneBase && a < toneBase + numTones * toneSpan)
        return { Area::tone, (int) ((a - toneBase) / toneSpan), (int) ((a - toneBase) % toneSpan) / 2 };
    if (a >= swBase && a < swBase + swSpan)
        return { Area::sw, 0, (int) (a - swBase) / 2 };
    if (a >= waveBase)
        return { Area::wave, (int) ((a - waveBase) / waveBankSpan), (int) ((a - waveBase) % waveBankSpan) / 2 };
    return {};
}

// ---- Parameter tables --------------------------------------------------------------------------
// Offsets are BYTE offsets inside the block (manual offset / 2). "size" is 1, or 3 for 24-bit sample points.
enum class Kind { number, signedNumber, list, text, point, note };

struct Param
{
    const char* id;
    const char* name;
    int offset;      // byte offset
    int size;        // bytes
    Kind kind;
    int min, max;
    const char* const* items = nullptr;   // for lists
};

namespace lists
{
inline const char* const offOn[] = { "Off", "On" };
inline const char* const keyMode[] = { "Normal", "V-Sw", "X-Fade", "V-Mix", "Unison" };
inline const char* const atAssign[] = { "Modulation", "Volume", "Bend +", "Bend -", "Filter" };
inline const char* const keyAssign[] = { "Rotary", "Fix" };
inline const char* const patchOut[] = { "1", "2", "3", "4", "5", "6", "7", "8", "Tone" };
inline const char* const toneOut[] = { "1", "2", "3", "4", "5", "6", "7", "8" };
inline const char* const origSub[] = { "Original", "Sub" };
inline const char* const freq[] = { "30 kHz", "15 kHz" };
inline const char* const bank[] = { "A", "B" };
inline const char* const loopMode[] = { "Fwd", "Alt", "1Shot", "Reverse" };
inline const char* const lfoMode[] = { "Normal", "One shot" };
inline const char* const lfoPol[] = { "Sine", "Peak hold" };
inline const char* const egPol[] = { "Normal", "Reverse" };
inline const char* const preTrig[] = { "0 ms", "10 ms", "50 ms", "100 ms" };
inline const char* const extCtrl[] = { "Off", "Mouse", "RC-100" };
inline const char* const kbdDisp[] = { "A", "B", "C", "D", "E", "F", "G", "H", "All" };
} // namespace lists

// Patch: name 0-11, tone-to-key #1 at 17..125, #2 at 126..234 (109 keys each, notes 12-120).
constexpr int patchNameLen = 12, toneNameLen = 8, numKeys = 109, firstKey = 12;
constexpr int patchKey1 = 0x11, patchKey2 = 0x7e;   // byte offsets (manual 00 22H and 01 7CH)
constexpr int keyOff = -1;                           // [E] coding of "OFF" in tone to key #2

inline const std::vector<Param>& patchParams()
{
    using namespace lists;
    static const std::vector<Param> p {
        { "bendRange",   "Bend Range",       0x0c, 1, Kind::number, 0, 12 },
        { "atSense",     "After Touch Sense",0x0e, 1, Kind::number, 0, 127 },
        { "keyMode",     "Key Mode",         0x0f, 1, Kind::list, 0, 4, keyMode },
        { "velThresh",   "Velocity SW Threshold", 0x10, 1, Kind::number, 0, 127 },
        { "copySource",  "Copy Source",      0xeb, 1, Kind::number, 0, 7 },
        { "octShift",    "Octave Shift",     0xec, 1, Kind::signedNumber, -2, 2 },
        { "outLevel",    "Output Level",     0xed, 1, Kind::number, 0, 127 },
        { "detune",      "Detune",           0xef, 1, Kind::signedNumber, -64, 63 },
        { "velMix",      "Velocity Mix Ratio",0xf0, 1, Kind::number, 0, 127 },
        { "atAssign",    "After Touch Assign",0xf1, 1, Kind::list, 0, 4, atAssign },
        { "keyAssign",   "Key Assign",       0xf2, 1, Kind::list, 0, 1, keyAssign },
        { "outAssign",   "Output Assign",    0xf3, 1, Kind::list, 0, 8, patchOut },
    };
    return p;
}

inline const std::vector<Param>& toneParams()
{
    using namespace lists;
    static const std::vector<Param> p {
        { "outAssign",   "Output Assign",    0x08, 1, Kind::list, 0, 7, toneOut },
        { "sourceTone",  "Source Tone",      0x09, 1, Kind::number, 0, 31 },
        { "origSub",     "Orig/Sub Tone",    0x0a, 1, Kind::list, 0, 1, origSub },
        { "sampFreq",    "Sampling Frequency",0x0b, 1, Kind::list, 0, 1, freq },
        { "origKey",     "Orig Key",         0x0c, 1, Kind::note, 11, 120 },
        { "waveBank",    "Wave Bank",        0x0d, 1, Kind::list, 0, 1, bank },
        { "segTop",      "Wave Segment Top", 0x0e, 1, Kind::number, 0, 17 },
        { "segLen",      "Wave Segment Length",0x0f, 1, Kind::number, 0, 18 },
        { "startPoint",  "Start Point",      0x10, 3, Kind::point, 0, 221180 },
        { "endPoint",    "End Point",        0x13, 3, Kind::point, 4, 221184 },
        { "loopPoint",   "Loop Point",       0x16, 3, Kind::point, 0, 221184 },
        { "loopMode",    "Loop Mode",        0x19, 1, Kind::list, 0, 3, loopMode },
        { "tvaLfoDepth", "TVA LFO Depth",    0x1a, 1, Kind::number, 0, 127 },
        { "lfoRate",     "LFO Rate",         0x1c, 1, Kind::number, 0, 127 },
        { "lfoSync",     "LFO Sync",         0x1d, 1, Kind::list, 0, 1, offOn },
        { "lfoDelay",    "LFO Delay",        0x1e, 1, Kind::number, 0, 127 },
        { "lfoMode",     "LFO Mode",         0x20, 1, Kind::list, 0, 1, lfoMode },
        { "oscLfoDepth", "OSC LFO Depth",    0x21, 1, Kind::number, 0, 127 },
        { "lfoPolarity", "LFO Polarity",     0x22, 1, Kind::list, 0, 1, lfoPol },
        { "lfoOffset",   "LFO Offset",       0x23, 1, Kind::number, 0, 127 },
        { "transpose",   "Transpose",        0x24, 1, Kind::number, 0, 127 },
        { "fineTune",    "Fine Tune",        0x25, 1, Kind::signedNumber, -64, 63 },
        { "tvfCutoff",   "TVF Cutoff",       0x26, 1, Kind::number, 0, 127 },
        { "tvfReso",     "TVF Resonance",    0x27, 1, Kind::number, 0, 127 },
        { "tvfKeyFollow","TVF Key Follow",   0x28, 1, Kind::number, 0, 127 },
        { "tvfLfoDepth", "TVF LFO Depth",    0x2a, 1, Kind::number, 0, 127 },
        { "tvfEgDepth",  "TVF EG Depth",     0x2b, 1, Kind::number, 0, 127 },
        { "tvfEgPol",    "TVF EG Polarity",  0x2c, 1, Kind::list, 0, 1, egPol },
        { "tvfLevelCurve","TVF Level Curve", 0x2d, 1, Kind::number, 0, 5 },
        { "tvfKeyRate",  "TVF Key Rate Follow", 0x2e, 1, Kind::number, 0, 127 },
        { "tvfVelRate",  "TVF Velocity Rate Follow", 0x2f, 1, Kind::number, 0, 127 },
        { "tvfSwitch",   "TVF Switch",       0x31, 1, Kind::list, 0, 1, offOn },
        { "benderSw",    "Bender Switch",    0x32, 1, Kind::list, 0, 1, offOn },
        { "tvaSus",      "TVA Env Sustain Point", 0x33, 1, Kind::number, 0, 7 },
        { "tvaEnd",      "TVA Env End Point",0x34, 1, Kind::number, 1, 7 },
        { "tvaL1", "TVA Env Level 1", 0x35, 1, Kind::number, 0, 127 }, { "tvaR1", "TVA Env Rate 1", 0x36, 1, Kind::number, 1, 127 },
        { "tvaL2", "TVA Env Level 2", 0x37, 1, Kind::number, 0, 127 }, { "tvaR2", "TVA Env Rate 2", 0x38, 1, Kind::number, 1, 127 },
        { "tvaL3", "TVA Env Level 3", 0x39, 1, Kind::number, 0, 127 }, { "tvaR3", "TVA Env Rate 3", 0x3a, 1, Kind::number, 1, 127 },
        { "tvaL4", "TVA Env Level 4", 0x3b, 1, Kind::number, 0, 127 }, { "tvaR4", "TVA Env Rate 4", 0x3c, 1, Kind::number, 1, 127 },
        { "tvaL5", "TVA Env Level 5", 0x3d, 1, Kind::number, 0, 127 }, { "tvaR5", "TVA Env Rate 5", 0x3e, 1, Kind::number, 1, 127 },
        { "tvaL6", "TVA Env Level 6", 0x3f, 1, Kind::number, 0, 127 }, { "tvaR6", "TVA Env Rate 6", 0x40, 1, Kind::number, 1, 127 },
        { "tvaL7", "TVA Env Level 7", 0x41, 1, Kind::number, 0, 127 }, { "tvaR7", "TVA Env Rate 7", 0x42, 1, Kind::number, 1, 127 },
        { "tvaL8", "TVA Env Level 8", 0x43, 1, Kind::number, 0, 127 }, { "tvaR8", "TVA Env Rate 8", 0x44, 1, Kind::number, 1, 127 },
        { "tvaKeyRate",  "TVA Env Key-Rate", 0x46, 1, Kind::number, 0, 127 },
        { "level",       "Level",            0x47, 1, Kind::number, 0, 127 },
        { "envVelRate",  "Env Vel-Rate",     0x48, 1, Kind::number, 0, 127 },
        { "recThresh",   "Rec Threshold",    0x49, 1, Kind::number, 0, 127 },
        { "recPreTrig",  "Rec Pre-Trigger",  0x4a, 1, Kind::list, 0, 3, preTrig },
        { "recFreq",     "Rec Sampling Frequency", 0x4b, 1, Kind::list, 0, 1, freq },
        { "recStart",    "Rec Start Point",  0x4c, 3, Kind::point, 0, 221180 },
        { "recEnd",      "Rec End Point",    0x4f, 3, Kind::point, 4, 221184 },
        { "recLoop",     "Rec Loop Point",   0x52, 3, Kind::point, 0, 221184 },
        { "zoomT",       "Zoom T",           0x55, 1, Kind::number, 0, 5 },
        { "zoomL",       "Zoom L",           0x56, 1, Kind::number, 0, 5 },
        { "copySource",  "Copy Source",      0x57, 1, Kind::number, 0, 31 },
        { "loopTune",    "Loop Tune",        0x58, 1, Kind::signedNumber, -64, 63 },
        { "tvaLevelCurve","TVA Level Curve", 0x59, 1, Kind::number, 0, 5 },
        { "loopLength",  "Loop Length",      0x66, 3, Kind::point, 4, 221184 },
        { "pitchFollow", "Pitch Follow",     0x69, 1, Kind::list, 0, 1, offOn },
        { "envZoom",     "Env Zoom",         0x6a, 1, Kind::number, 0, 5 },
        { "tvfSus",      "TVF Env Sustain Point", 0x6b, 1, Kind::number, 0, 7 },
        { "tvfEnd",      "TVF Env End Point",0x6c, 1, Kind::number, 1, 7 },
        { "tvfL1", "TVF Env Level 1", 0x6d, 1, Kind::number, 0, 127 }, { "tvfR1", "TVF Env Rate 1", 0x6e, 1, Kind::number, 1, 127 },
        { "tvfL2", "TVF Env Level 2", 0x6f, 1, Kind::number, 0, 127 }, { "tvfR2", "TVF Env Rate 2", 0x70, 1, Kind::number, 1, 127 },
        { "tvfL3", "TVF Env Level 3", 0x71, 1, Kind::number, 0, 127 }, { "tvfR3", "TVF Env Rate 3", 0x72, 1, Kind::number, 1, 127 },
        { "tvfL4", "TVF Env Level 4", 0x73, 1, Kind::number, 0, 127 }, { "tvfR4", "TVF Env Rate 4", 0x74, 1, Kind::number, 1, 127 },
        { "tvfL5", "TVF Env Level 5", 0x75, 1, Kind::number, 0, 127 }, { "tvfR5", "TVF Env Rate 5", 0x76, 1, Kind::number, 1, 127 },
        { "tvfL6", "TVF Env Level 6", 0x77, 1, Kind::number, 0, 127 }, { "tvfR6", "TVF Env Rate 6", 0x78, 1, Kind::number, 1, 127 },
        { "tvfL7", "TVF Env Level 7", 0x79, 1, Kind::number, 0, 127 }, { "tvfR7", "TVF Env Rate 7", 0x7a, 1, Kind::number, 1, 127 },
        { "tvfL8", "TVF Env Level 8", 0x7b, 1, Kind::number, 0, 127 }, { "tvfR8", "TVF Env Rate 8", 0x7c, 1, Kind::number, 1, 127 },
        { "atSwitch",    "After Touch Switch", 0x7d, 1, Kind::list, 0, 1, offOn },
    };
    return p;
}

// Function block (read-only in v0.1): byte offsets.
// Envelope graphs: the time drawn for a segment grows as its rate (1-127) falls; and back, clamped to 1-127.
inline float envSegLen (int rate) { return 132.0f - (float) (rate < 1 ? 1 : rate > 127 ? 127 : rate); }
inline int envRateForLength (float len)
{
    const int r = (int) std::lround (132.0f - len);
    return r < 1 ? 1 : r > 127 ? 127 : r;
}

constexpr int fnMasterTune = 0x00, fnVoiceMode = 0x10, fnMultiCh = 0x11, fnMultiPatch = 0x19,
              fnKbdDisplay = 0x2a, fnMultiLevel = 0x2b, fnLabel1 = 0x33, fnExtCtrl = 0x73, fnLabel2 = 0x133;
constexpr int fnLabelLen = 60;
// MIDI block (read-only in v0.1): byte offsets.
constexpr int miRxCh = 0x20, miRxPc = 0x28, miRxBend = 0x30, miRxMod = 0x38, miRxHold = 0x40,
              miRxAt = 0x48, miRxVol = 0x50, miRxBendRange = 0x58, miSysex = 0x61, miDeviceId = 0x62, miPcMap = 0x63;   // PC map: 32 entries [E] (manual ends it at 02 06H)

// Value of a parameter inside a block image (bytes).
inline int readParam (const uint8_t* block, const Param& p)
{
    if (p.size == 3)
        return (block[p.offset] << 16) | (block[p.offset + 1] << 8) | block[p.offset + 2];
    const int v = block[p.offset];
    if (p.kind == Kind::signedNumber)
        return (int8_t) v;   // [E] two's complement on 8 bits
    return v;
}

inline void writeParam (uint8_t* block, const Param& p, int v)
{
    if (p.size == 3)
    {
        block[p.offset] = (uint8_t) ((v >> 16) & 0xff);
        block[p.offset + 1] = (uint8_t) ((v >> 8) & 0xff);
        block[p.offset + 2] = (uint8_t) (v & 0xff);
        return;
    }
    block[p.offset] = (uint8_t) (v & 0xff);
}

inline std::string readText (const uint8_t* block, int offset, int len)
{
    std::string s;
    for (int i = 0; i < len; ++i)
        s += (block[offset + i] >= 32 && block[offset + i] < 127) ? (char) block[offset + i] : ' ';
    return s;
}

} // namespace s5
