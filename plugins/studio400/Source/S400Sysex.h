#pragma once

// SysEx for the DigiTech Studio 400, from "MIDI System Exclusive Documentation, Studio Quad & Studio 400"
// (DigiTech, v1.0, 1996). Header F0 00 00 10 0n 47, n = SysEx device channel - 1. Data bytes travel as
// "split bytes": two MIDI bytes per byte, bit 7 first (00/01), then bits 0-6. The two key-scan
// procedures (54h, 55h) are the exception and carry plain single bytes.
//
// The document leaves the layout of 24h (all current values) partly open: the parser below follows
// the printed format and reports whether the message length agrees with it, so a capture from the
// unit can confirm or correct it. Everything here is pure C++ so the test runs without hardware.

#include <cstdint>
#include <string>
#include <vector>

namespace s400::sysex
{
using Bytes = std::vector<uint8_t>;

inline constexpr uint8_t manufacturer[3] = { 0x00, 0x00, 0x10 };
inline constexpr uint8_t deviceStudio400 = 0x47;
inline constexpr uint8_t deviceStudioQuad = 0x46;

namespace proc
{
inline constexpr uint8_t requestProgram = 0x01, program = 0x42, requestBulk = 0x49, bulk = 0x48, bulkAlt = 0x57,
                         requestUtilities = 0x11, utilities = 0x12, requestInputLevels = 0x13, inputLevels = 0x14,
                         requestParam = 0x17, param = 0x18, selectProgram = 0x1f, resetProgram = 0x20,
                         requestAllParams = 0x23, allParams = 0x24, requestConfig = 0x25, config = 0x26,
                         keyScan = 0x54, holdKey = 0x55, keyAccepted = 0x56;
// Deliberately absent: 21h (reset device) and 22h (factory reset, erases the User programs).
} // namespace proc

namespace key
{
inline constexpr uint8_t button1 = 0x01, fxEdit = 0x05, prevPage = 0x06, nextPage = 0x07, inLevels = 0x08,
                         store = 0x09, bypass = 0x0a, utility = 0x0b, program = 0x0c, compare = 0x0d,
                         wheelUp = 0x0e, wheelDown = 0x0f;
}

inline void putSplit (Bytes& b, int value)
{
    b.push_back ((uint8_t) ((value >> 7) & 0x01));
    b.push_back ((uint8_t) (value & 0x7f));
}

inline int getSplit (const uint8_t* p) { return ((p[0] & 0x01) << 7) | (p[1] & 0x7f); }

inline Bytes header (int sysexChannel, uint8_t procedure)   // sysexChannel 1-16
{
    Bytes b { 0xf0, manufacturer[0], manufacturer[1], manufacturer[2], (uint8_t) ((sysexChannel - 1) & 0x0f),
              deviceStudio400, procedure };
    return b;
}

inline Bytes finish (Bytes b) { b.push_back (0xf7); return b; }

inline Bytes simple (int ch, uint8_t procedure) { return finish (header (ch, procedure)); }

// bank 0 = User (program 0-99), 1 = Factory (0-190).
inline Bytes requestProgram (int ch, int bank, int program)
{
    auto b = header (ch, proc::requestProgram);
    putSplit (b, bank);
    putSplit (b, program);
    return finish (b);
}

inline Bytes selectProgram (int ch, int bank, int program)
{
    auto b = header (ch, proc::selectProgram);
    putSplit (b, bank);
    putSplit (b, program);
    return finish (b);
}

inline Bytes requestParam (int ch, int module, int parameter)
{
    auto b = header (ch, proc::requestParam);
    putSplit (b, module);
    putSplit (b, parameter);
    return finish (b);
}

inline Bytes setParam (int ch, int module, int parameter, int value)
{
    auto b = header (ch, proc::param);
    putSplit (b, module);
    putSplit (b, parameter);
    putSplit (b, value & 0xff);
    return finish (b);
}

// module -1 = all modules (7Fh), otherwise the 0-based module position.
inline Bytes requestAllParams (int ch, int module = -1)
{
    auto b = header (ch, proc::requestAllParams);
    putSplit (b, module < 0 ? 0x7f : module);
    return finish (b);
}

inline Bytes keyScan (int ch, uint8_t code)
{
    auto b = header (ch, proc::keyScan);
    b.push_back (code & 0x7f);
    return finish (b);
}

inline Bytes holdKey (int ch, uint8_t code, int tenthsOfSecond)
{
    auto b = header (ch, proc::holdKey);
    b.push_back (code & 0x7f);
    b.push_back ((uint8_t) (tenthsOfSecond & 0x7f));
    return finish (b);
}

//==============================================================================
// Parsing

struct Module
{
    int classId = 0;    // 26h class (01 Modifiers, 02-06 mixers, 07-0A In Mode, 0B-0D effects, 0E digital I/O)
    int effectId = 0;   // 26h effect ID, see S400FxTable.h
    int marker = 0;     // 24h "mm" (start of module: meaning to be confirmed)
    std::vector<int> values;
};

struct Parsed
{
    enum class Kind { none, foreign, program, bulk, utilities, inputLevels, param, allParams, config, keyAccepted, other };
    Kind kind = Kind::none;
    int channel = 0;        // 1-16
    int procedure = -1;
    bool layoutOk = false;  // the length matches the documented layout

    // param (18h)
    int module = 0, parameter = 0, value = 0;
    // allParams (24h) and config (26h)
    int moduleCount = 0, requested = 0;
    std::vector<Module> modules;
    // inputLevels (14h): 30-100
    std::vector<int> levels;
    // utilities (12h)
    int version = 0, contrast = 0, midiMerge = 0, autoload = 0;
    std::vector<std::pair<int, int>> programMap;   // 128 x (bank, program)
    // program (42h)
    int bank = 0, program = 0;
    std::string name;
    // keyAccepted (56h)
    int keyCode = 0;
    // the split-byte payload after the procedure byte, decoded
    std::vector<int> data;
};

inline bool isStudio400 (const uint8_t* d, size_t n)
{
    return n >= 8 && d[0] == 0xf0 && d[1] == manufacturer[0] && d[2] == manufacturer[1] && d[3] == manufacturer[2]
           && d[5] == deviceStudio400 && d[n - 1] == 0xf7;
}

inline Parsed parse (const uint8_t* d, size_t n)
{
    Parsed r;
    if (! isStudio400 (d, n))
    {
        r.kind = n > 0 && d[0] == 0xf0 ? Parsed::Kind::foreign : Parsed::Kind::none;
        return r;
    }
    r.channel = (d[4] & 0x0f) + 1;
    r.procedure = d[6];
    const uint8_t* p = d + 7;
    const size_t payload = n - 8;   // between the procedure byte and F7

    if (r.procedure == proc::keyAccepted && payload >= 2)
    {
        r.kind = Parsed::Kind::keyAccepted;
        r.keyCode = getSplit (p);
        r.layoutOk = payload == 2;
        return r;
    }

    for (size_t i = 0; i + 1 < payload; i += 2)
        r.data.push_back (getSplit (p + i));
    const bool even = payload % 2 == 0;
    const auto& v = r.data;

    switch (r.procedure)
    {
        case proc::param:
            r.kind = Parsed::Kind::param;
            if (v.size() >= 3) { r.module = v[0]; r.parameter = v[1]; r.value = v[2]; }
            r.layoutOk = even && v.size() == 3;
            break;

        case proc::config:
        {
            r.kind = Parsed::Kind::config;
            if (v.empty()) break;
            r.moduleCount = v[0];
            for (int m = 0; m < r.moduleCount; ++m)
            {
                const size_t at = 1 + 2 * (size_t) m;
                if (at + 1 >= v.size())
                    break;
                Module mod;
                mod.classId = v[at];
                mod.effectId = v[at + 1];
                r.modules.push_back (mod);
            }
            r.layoutOk = even && v.size() == 1 + 2 * (size_t) r.moduleCount && (int) r.modules.size() == r.moduleCount;
            break;
        }

        case proc::allParams:
        {
            // nn (module count), ww (requested: 7F = all), then per module: mm, aa (count), aa values.
            r.kind = Parsed::Kind::allParams;
            if (v.size() < 2) break;
            r.moduleCount = v[0];
            r.requested = v[1];
            size_t at = 2;
            const int expected = r.requested == 0x7f ? r.moduleCount : 1;
            bool ok = even;
            for (int m = 0; m < expected; ++m)
            {
                if (at + 2 > v.size()) { ok = false; break; }
                Module mod;
                mod.marker = v[at];
                const int count = v[at + 1];
                at += 2;
                if (at + (size_t) count > v.size()) { ok = false; break; }
                mod.values.assign (v.begin() + (long) at, v.begin() + (long) at + count);
                at += (size_t) count;
                r.modules.push_back (std::move (mod));
            }
            r.layoutOk = ok && at == v.size();
            break;
        }

        case proc::inputLevels:
            r.kind = Parsed::Kind::inputLevels;
            r.levels = v;
            r.layoutOk = even && v.size() == 4;
            break;

        case proc::utilities:
            r.kind = Parsed::Kind::utilities;
            // vv vv (version, 2 bytes), cc, nn, pp, pp (the PDF prints autoload twice), then 128 x (yy, zz).
            if (v.size() >= 6)
            {
                r.version = (v[0] << 8) | v[1];
                r.contrast = v[2];
                r.midiMerge = v[3];
                r.autoload = v[4];
                const size_t mapStart = v.size() >= 6 + 256 ? v.size() - 256 : 6;
                for (size_t i = mapStart; i + 1 < v.size(); i += 2)
                    r.programMap.emplace_back (v[i], v[i + 1]);
            }
            r.layoutOk = even && (v.size() == 6 + 256 || v.size() == 5 + 256);
            break;

        case proc::program:
        {
            // vv vv (version), yy (bank), zz (program), lo hi (byte count), n, n x module ID, algorithm,
            // n, n x class, name (ASCII, 00-terminated), then undocumented data.
            r.kind = Parsed::Kind::program;
            if (v.size() < 8) break;
            r.version = (v[0] << 8) | v[1];
            r.bank = v[2];
            r.program = v[3];
            size_t at = 6;
            const int n1 = v[at++];
            if (at + (size_t) n1 + 2 > v.size()) break;
            for (int i = 0; i < n1; ++i) { Module m; m.effectId = v[at++]; r.modules.push_back (m); }
            at++;   // algorithm
            const int n2 = v[at++];
            if (at + (size_t) n2 > v.size()) break;
            for (int i = 0; i < n2 && i < (int) r.modules.size(); ++i) r.modules[(size_t) i].classId = v[at + (size_t) i];
            at += (size_t) n2;
            while (at < v.size() && v[at] != 0 && r.name.size() < 24)
                r.name += (char) (v[at] >= 32 && v[at] < 127 ? v[at] : '?'), ++at;
            r.layoutOk = even && at < v.size() && v[at] == 0;
            break;
        }

        case proc::bulk:
        case proc::bulkAlt:
            r.kind = Parsed::Kind::bulk;
            r.layoutOk = even;
            break;

        default:
            r.kind = Parsed::Kind::other;
            r.layoutOk = even;
            break;
    }
    return r;
}

inline Parsed parse (const Bytes& b) { return parse (b.data(), b.size()); }

//==============================================================================
// Names for the module classes of 26h (Studio 400 numbering).

inline const char* className (int c)
{
    switch (c)
    {
        case 0x01: return "Modifiers";
        case 0x02: return "Out Mixer 2";
        case 0x03: return "Out Mixer 4";
        case 0x04: return "Out Mixer 6";
        case 0x05: return "Out Mixer 8";
        case 0x06: return "Sub Mixer 4x2";
        case 0x07: return "In Mode 1";
        case 0x08: return "In Mode 2";
        case 0x09: return "In Mode 3";
        case 0x0a: return "In Mode 4";
        case 0x0b: return "1/4";
        case 0x0c: return "1/2";
        case 0x0d: return "Full";
        case 0x0e: return "Digital I/O";
        default:   return "?";
    }
}

inline bool isEffectClass (int c) { return c >= 0x0b && c <= 0x0d; }
} // namespace s400::sysex
