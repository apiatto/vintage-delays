// SysEx program dump of the Novation DrumStation, decoded from dumps of the owner's unit
// (28 Nov 2026): known controller patterns were sent, then the panel dump (MODE > SAVE > SS) was read.
// The format is not documented by Novation. No JUCE dependency.
//
// Message: F0 00 20 29 02 01 <type> <data nibbles, high nibble first> F7
//   type 22 = one program (the edit buffer), 280 nibbles = 140 bytes
//   type 11 = all user programs (25-39), 15 x 136 bytes + 8 bytes
//
// Program (136 bytes): 27 blocks, one per sound, in the order of `blockVoices`, then 7 bytes we
// keep as they are (utility settings). The single dump adds 4 more bytes, also kept.
//
// Block: [tune] [level] [b1] [b2] [front cut] [dist|pan], b1/b2 only where the sound has them.
// (808 cymbal: level first, then tone.) Tune, level, b1, b2 hold the 7-bit value in bits 0-6;
// bit 7 is a flag of the unit that is kept as received. Front cut is 0-99 (the unit clamps the
// controller). The last byte holds distortion in the high nibble (controller / 8) and pan in the
// low nibble (controller / 16, rounded: 0-8, 4 = centre).
// There is no checksum.

#pragma once

#include "DrumstationMap.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace ds::sysex
{

inline constexpr uint8_t header[] = { 0xf0, 0x00, 0x20, 0x29, 0x02, 0x01 };
inline constexpr int headerSize = 6;
inline constexpr uint8_t typeSingle = 0x22;
inline constexpr uint8_t typeAll = 0x11;
inline constexpr int singleBodyBytes = 140;
inline constexpr int singleMessageSize = headerSize + 1 + singleBodyBytes * 2 + 1;   // 288
inline constexpr int programBytes = 136;
inline constexpr int numBlocks = 27;

using Body = std::array<uint8_t, singleBodyBytes>;

// Voice ids in dump order.
inline constexpr const char* blockVoices[numBlocks] = {
    "k909_bd", "k909_rs", "k909_sd", "k909_cp", "k909_lt", "k909_mt", "k909_ch", "k909_ht", "k909_cr",
    "k909_ri", "k909_oh",
    "k808_bd", "k808_rs", "k808_cp", "k808_sd", "k808_ch", "k808_lt", "k808_oh", "k808_mt", "k808_cy",
    "k808_ht", "k808_cb", "k808_hc", "k808_mc", "k808_lc", "k808_ma", "k808_cl",
};

inline int voiceIndex (const char* id)
{
    for (int i = 0; i < numVoices; ++i)
        if (std::strcmp (voices[i].id, id) == 0)
            return i;
    return -1;
}

inline int blockSize (const Voice& v)
{
    return 4 + (v.ccB1 >= 0 ? 1 : 0) + (v.ccB2 >= 0 ? 1 : 0);
}

// Offset of each voice's block in the body, indexed by voice (-1: not in the dump).
inline std::array<int, numVoices> blockOffsets()
{
    std::array<int, numVoices> offsets {};
    offsets.fill (-1);
    int o = 0;
    for (auto* id : blockVoices)
    {
        const int v = voiceIndex (id);
        offsets[(size_t) v] = o;
        o += blockSize (voices[v]);
    }
    return offsets;
}

inline bool isCymbal808 (const Voice& v) { return std::strcmp (v.id, "k808_cy") == 0; }

// Byte of a control inside the body, -1 if the sound does not have it.
inline int byteFor (int voice, Control c)
{
    static const auto offsets = blockOffsets();
    const auto& v = voices[voice];
    const int o = offsets[(size_t) voice];
    if (o < 0)
        return -1;
    const int size = blockSize (v);
    switch (c)
    {
        case ctlTune:       return o + (isCymbal808 (v) ? 1 : 0);
        case ctlLevel:      return o + (isCymbal808 (v) ? 0 : 1);
        case ctlB1:         return v.ccB1 >= 0 ? o + 2 : -1;
        case ctlB2:         return v.ccB2 >= 0 ? o + 3 : -1;
        case ctlFrontCut:   return v.ccFrontCut >= 0 ? o + size - 2 : -1;
        case ctlPan:        return o + size - 1;
        case ctlDistortion: return v.ccDistortion >= 0 ? o + size - 1 : -1;
        case numControls:   break;
    }
    return -1;
}

// Value 0-127 of a control as the editor holds it.
inline int getValue (const Body& b, int voice, Control c)
{
    const int i = byteFor (voice, c);
    if (i < 0)
        return -1;
    const uint8_t x = b[(size_t) i];
    if (c == ctlPan)
    {
        const int p = x & 0x0f;
        return p >= 8 ? 127 : p * 16;
    }
    if (c == ctlDistortion)
        return (x >> 4) * 8;
    return x & 0x7f;
}

inline void setValue (Body& b, int voice, Control c, int value)
{
    const int i = byteFor (voice, c);
    if (i < 0)
        return;
    value = value < 0 ? 0 : (value > 127 ? 127 : value);
    uint8_t& x = b[(size_t) i];
    if (c == ctlPan)
    {
        const int p = (value + 8) >> 4;
        x = (uint8_t) ((x & 0xf0) | (p > 8 ? 8 : p));
    }
    else if (c == ctlDistortion)
        x = (uint8_t) (((value >> 3) << 4) | (x & 0x0f));
    else if (c == ctlFrontCut)
        x = (uint8_t) (value > 99 ? 99 : value);
    else
        x = (uint8_t) ((x & 0x80) | value);
}

// The "basic kit" found in the unused user programs of the owner's unit, used until a dump arrives:
// levels at maximum, the other controls at their resting position.
inline Body defaultBody()
{
    static constexpr uint8_t basicKit[programBytes] = {
        0x40,0xff,0x40,0x40,0x00,0x04,0x40,0xff,0x00,0x04,0x40,0xff,0x40,0x40,0x00,0x04,0x40,
        0xff,0x00,0x04,0x40,0xff,0x40,0x00,0x04,0x40,0xff,0x40,0x00,0x04,0x40,0xff,0x40,0x00,
        0x04,0x40,0xff,0x40,0x00,0x04,0x40,0xff,0x40,0x00,0x04,0x40,0xff,0x40,0x00,0x04,0x40,
        0xff,0x40,0x00,0x04,0x40,0xff,0x40,0x40,0x00,0x04,0x40,0xff,0x00,0x04,0x40,0xff,0x00,
        0x04,0x40,0xff,0x40,0x40,0x00,0x04,0x40,0xff,0x40,0x00,0x04,0x40,0xff,0x40,0x00,0x04,
        0x40,0xff,0x40,0x00,0x04,0x40,0xff,0x40,0x00,0x04,0xff,0x40,0x40,0x00,0x04,0x40,0xff,
        0x40,0x00,0x04,0x40,0xff,0x00,0x04,0x40,0xff,0x00,0x04,0x40,0xff,0x00,0x04,0x40,0xff,
        0x00,0x04,0x40,0xff,0x00,0x04,0x40,0xff,0x00,0x04,0x20,0x2c,0x06,0xc2,0x59,0x6c,0x06,
    };
    Body b {};
    std::memcpy (b.data(), basicKit, programBytes);
    b[136] = 0x0b; b[137] = 0x0c; b[138] = 0x13; b[139] = 0x00;
    return b;
}

// Decodes a single-program message (F0 ... F7). False if it is anything else.
inline bool decodeSingle (const uint8_t* m, size_t size, Body& out)
{
    if (size != (size_t) singleMessageSize || std::memcmp (m, header, headerSize) != 0
        || m[headerSize] != typeSingle || m[size - 1] != 0xf7)
        return false;
    const uint8_t* n = m + headerSize + 1;
    for (int i = 0; i < singleBodyBytes; ++i)
    {
        if ((n[2 * i] | n[2 * i + 1]) > 0x0f)
            return false;
        out[(size_t) i] = (uint8_t) ((n[2 * i] << 4) | n[2 * i + 1]);
    }
    return true;
}

// Decodes an all-programs message into the user programs 25-39 (index 0 = program 25).
// The utility bytes after the 15 programs are not part of a program and are not returned.
inline constexpr int numUserPrograms = 15;
inline constexpr int firstUserProgram = 25;
inline constexpr int allMessageSize = headerSize + 1 + (numUserPrograms * programBytes + 8) * 2 + 1;   // 4104

inline bool decodeAll (const uint8_t* m, size_t size, std::array<Body, numUserPrograms>& out)
{
    if (size != (size_t) allMessageSize || std::memcmp (m, header, headerSize) != 0
        || m[headerSize] != typeAll || m[size - 1] != 0xf7)
        return false;
    const uint8_t* n = m + headerSize + 1;
    const Body base = defaultBody();
    for (int p = 0; p < numUserPrograms; ++p)
    {
        Body b = base;
        for (int i = 0; i < programBytes; ++i)
        {
            const uint8_t hi = n[(p * programBytes + i) * 2], lo = n[(p * programBytes + i) * 2 + 1];
            if ((hi | lo) > 0x0f)
                return false;
            b[(size_t) i] = (uint8_t) ((hi << 4) | lo);
        }
        out[(size_t) p] = b;
    }
    return true;
}

inline std::vector<uint8_t> encodeSingle (const Body& b)
{
    std::vector<uint8_t> m (header, header + headerSize);
    m.push_back (typeSingle);
    for (auto x : b)
    {
        m.push_back ((uint8_t) (x >> 4));
        m.push_back ((uint8_t) (x & 0x0f));
    }
    m.push_back (0xf7);
    return m;
}

} // namespace ds::sysex
