#pragma once

// BassStation Rack single-program dump ("Sr" from MODE > SAVE), decoded on 29/11/2026 from dumps
// captured control by control (/mnt/project-files/basstation/dumps/formato-dump.md):
//   F0 00 20 29 01 03 22, 68 nibbles (high nibble first) = 34 program bytes P0-P33, F7.
// Knobs with a controller hold about CC x 2. Bytes not mapped yet (P25, P29, P31 and the low nibbles
// of P27/P28) are kept from the last dump received, so they go back to the unit unchanged.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
#include "BassstationMap.h"

namespace bs::sysex
{
inline constexpr int bodyBytes = 34;
inline constexpr size_t singleMessageSize = 7 + bodyBytes * 2 + 1;   // 76
inline constexpr uint8_t header[7] = { 0xf0, 0x00, 0x20, 0x29, 0x01, 0x03, 0x22 };

using Body = std::array<uint8_t, bodyBytes>;

// Program 00 of Ale's unit as it came out of the first dump (a plausible starting point).
inline Body defaultBody()
{
    return { 0x03, 0x8F, 0x03, 0xAF, 0x82, 0x7B, 0x03, 0x9E, 0xB6, 0x03, 0x50, 0x77, 0x0B, 0x40, 0xFC, 0x7B, 0x03,
             0x32, 0xBC, 0x1F, 0x63, 0x81, 0x80, 0x7E, 0x05, 0xE9, 0x05, 0x00, 0x00, 0x00, 0x02, 0x00, 0xA9, 0x01 };
}

inline bool decodeSingle (const uint8_t* data, size_t size, Body& out)
{
    if (size != singleMessageSize || std::memcmp (data, header, sizeof (header)) != 0 || data[size - 1] != 0xf7)
        return false;
    for (int i = 0; i < bodyBytes; ++i)
    {
        const uint8_t hi = data[7 + 2 * i], lo = data[8 + 2 * i];
        if (hi > 0x0f || lo > 0x0f)
            return false;
        out[(size_t) i] = (uint8_t) ((hi << 4) | lo);
    }
    return true;
}

inline std::vector<uint8_t> encodeSingle (const Body& b)
{
    std::vector<uint8_t> m (header, header + sizeof (header));
    for (auto v : b)
    {
        m.push_back ((uint8_t) (v >> 4));
        m.push_back ((uint8_t) (v & 0x0f));
    }
    m.push_back (0xf7);
    return m;
}

// Where each parameter lives in the program.
enum class Field { byte7bit, semitone, bits, nibbleSigned, nibble, whole };

struct Location
{
    const char* id;
    int byteIndex;
    Field field;
    int shift = 0, width = 8;
    const int* codes = nullptr;   // Field::bits: code stored for each choice index (nullptr = index itself)
};

// Code tables always have 4 entries so getValue can scan them safely.
inline constexpr int triggerCodes[4] = { 2, 1, 0, 3 };   // Autoglide 10, Single 01, Multi 00
inline constexpr int waveCodes[4]    = { 1, 0, 2, 3 };   // Saw 1, Pulse 0 (capture-67, 29/11)

inline constexpr Location locations[] = {
    { "portamento",   0, Field::byte7bit },
    { "osc2Detune",   1, Field::byte7bit },
    { "osc2Semitone", 2, Field::semitone },
    { "mix",          3, Field::byte7bit },
    { "osc1EnvMod",   4, Field::byte7bit },
    { "osc1LfoMod",   5, Field::byte7bit },
    { "osc1Pw",       6, Field::byte7bit },
    { "lfoSpeed",     7, Field::byte7bit },
    { "lfoDelay",     8, Field::byte7bit },
    { "filterFreq",   9, Field::byte7bit },
    { "filterRes",   10, Field::byte7bit },
    { "filterMod",   11, Field::byte7bit },
    { "env1Attack",  12, Field::byte7bit },
    { "env1Decay",   13, Field::byte7bit },
    { "env1Sustain", 14, Field::byte7bit },
    { "env1Release", 15, Field::byte7bit },
    { "env1Velocity",16, Field::byte7bit },
    { "env2Attack",  17, Field::byte7bit },
    { "env2Decay",   18, Field::byte7bit },
    { "env2Sustain", 19, Field::byte7bit },
    { "env2Release", 20, Field::byte7bit },
    { "env2Velocity",21, Field::byte7bit },
    { "osc2EnvMod",  22, Field::byte7bit },
    { "osc2LfoMod",  23, Field::byte7bit },
    { "osc2Pw",      24, Field::byte7bit },
    { "wheelPitch",  26, Field::nibble, 0, 4 },
    { "wheelFilter", 26, Field::nibble, 4, 4 },
    { "atPitch",     27, Field::nibbleSigned, 4, 4 },
    { "bthPitch",    27, Field::nibbleSigned, 0, 4 },
    { "atFilter",    28, Field::nibbleSigned, 4, 4 },   // capture-61: AF 3 -> 6
    { "bthFilter",   28, Field::nibbleSigned, 0, 4 },   // capture-62: bF 0 -> 3
    { "atEgBias",    29, Field::nibble, 4, 4 },         // capture-63: AE 0 -> 3
    { "bthEgBias",   29, Field::nibble, 0, 4 },         // capture-64: bE 0 -> 3
    { "bendRange",   30, Field::whole },
    { "lfoClock",    31, Field::whole },                // capture-66: LF 04 = 0x04, Off = 0
    // P32: switches
    { "osc1Wave",    32, Field::bits, 7, 1, waveCodes },
    { "osc2Range",   32, Field::bits, 5, 2 },       // 16' 00, 8' 01, 4' 10, 2' 11 (capture-76..79)
    { "osc2Wave",    32, Field::bits, 4, 1, waveCodes },
    { "filterModSrc",32, Field::bits, 3, 1 },
    { "filterSlope", 32, Field::bits, 2, 1 },
    { "lfoShape",    32, Field::bits, 0, 2 },
    // P33: switches
    { "sync",        33, Field::bits, 6, 1 },
    { "trigger",     33, Field::bits, 4, 2, triggerCodes },
    { "osc1PwmSrc",  33, Field::bits, 2, 2 },       // Env 2 00, Man 01, LFO 10 (capture-70/71)
    { "osc2PwmSrc",  33, Field::bits, 0, 2 },
};

inline constexpr int numLocations = (int) (sizeof (locations) / sizeof (locations[0]));

// Parameter value (in the parameter's own range) -> program, and back.
inline void setValue (Body& b, const Location& l, int value)
{
    auto& byte = b[(size_t) l.byteIndex];
    const int mask = ((1 << l.width) - 1) << l.shift;
    switch (l.field)
    {
        case Field::byte7bit: byte = (uint8_t) (value < 0 ? 0 : value > 127 ? 254 : value * 2); break;
        case Field::semitone: byte = (uint8_t) (255 - (value * 255 + 6) / 12); break;
        case Field::whole:    byte = (uint8_t) value; break;
        case Field::nibble:
        case Field::nibbleSigned:
        case Field::bits:
        {
            int code = value;
            if (l.field == Field::bits && l.codes != nullptr)
                code = l.codes[value];
            byte = (uint8_t) ((byte & ~mask) | ((code << l.shift) & mask));
            break;
        }
    }
}

inline int getValue (const Body& b, const Location& l)
{
    const int byte = b[(size_t) l.byteIndex];
    const int raw = (byte >> l.shift) & ((1 << l.width) - 1);
    switch (l.field)
    {
        case Field::byte7bit: return byte >> 1;
        case Field::semitone: return ((255 - byte) * 12 + 127) / 255;
        case Field::whole:    return byte;
        case Field::nibble:   return raw;
        case Field::nibbleSigned: return raw >= 8 ? raw - 16 : raw;
        case Field::bits:
            if (l.codes != nullptr)
            {
                for (int i = 0; i < 4; ++i)
                    if (l.codes[i] == raw)
                        return i;
                return 0;
            }
            return raw;
    }
    return 0;
}
} // namespace bs::sysex
