// Korg microKORG (MS2000 family) system exclusive: message builders, 7-to-8 packing, parsing and the
// program layout. Sources: microKORG owner's manual (MIDI chapter) and the "micro KORG MIDI
// Implementation" tables, cross-checked with the offsets used by Edisyn and midispa on real dumps.
// See docs in the project folder: microkorg/microkorg-midi-spec.md.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mk
{
using Bytes = std::vector<uint8_t>;

constexpr uint8_t korgId = 0x42, modelId = 0x58;
constexpr int programBytes = 254, globalBytes = 200, numPrograms = 128;
constexpr int timbreBytes = 108, timbre1Offset = 38, timbre2Offset = 146;
using Program = std::array<uint8_t, programBytes>;

enum Func : uint8_t
{
    globalRequest = 0x0e, allRequest = 0x0f, currentRequest = 0x10, writeRequest = 0x11, programsRequest = 0x1c,
    writeCompleted = 0x21, writeError = 0x22, loadCompleted = 0x23, loadError = 0x24, formatError = 0x26,
    currentDump = 0x40, programsDump = 0x4c, allDump = 0x50, globalDump = 0x51
};

// Korg packing: every 7 data bytes go out as 8 MIDI bytes, the first one carrying bit 7 of the
// seven that follow (bit 0 = first byte). A trailing partial group is packed short.
inline Bytes pack (const uint8_t* d, size_t n)
{
    Bytes out;
    out.reserve (n + n / 7 + 2);
    for (size_t i = 0; i < n; i += 7)
    {
        const size_t g = std::min<size_t> (7, n - i);
        uint8_t hi = 0;
        for (size_t j = 0; j < g; ++j)
            hi |= (uint8_t) (((d[i + j] >> 7) & 1) << j);
        out.push_back (hi);
        for (size_t j = 0; j < g; ++j)
            out.push_back (d[i + j] & 0x7f);
    }
    return out;
}

inline Bytes unpack (const uint8_t* d, size_t n)
{
    Bytes out;
    out.reserve (n);
    for (size_t i = 0; i < n; i += 8)
    {
        const uint8_t hi = d[i];
        for (size_t j = 1; j < 8 && i + j < n; ++j)
            out.push_back ((uint8_t) ((d[i + j] & 0x7f) | (((hi >> (j - 1)) & 1) << 7)));
    }
    return out;
}

inline size_t packedSize (size_t n) { return n / 7 * 8 + (n % 7 ? n % 7 + 1 : 0); }

inline Bytes header (int channel, uint8_t func) { return { 0xf0, korgId, (uint8_t) (0x30 | (channel & 0x0f)), modelId, func }; }

inline Bytes request (int channel, Func f)
{
    auto m = header (channel, f);
    m.push_back (0xf7);
    return m;
}

// Writes the edit buffer into program slot 0-127 (A11 = 0 ... b88 = 127).
inline Bytes writeProgram (int channel, int slot)
{
    auto m = header (channel, writeRequest);
    m.push_back (0x00);
    m.push_back ((uint8_t) (slot & 0x7f));
    m.push_back (0xf7);
    return m;
}

inline Bytes dump (int channel, Func f, const uint8_t* data, size_t n)
{
    auto m = header (channel, f);
    const auto p = pack (data, n);
    m.insert (m.end(), p.begin(), p.end());
    m.push_back (0xf7);
    return m;
}

inline Bytes currentProgramDump (int channel, const Program& p) { return dump (channel, currentDump, p.data(), p.size()); }

struct Parsed
{
    int channel = 0;
    uint8_t func = 0;
    Bytes data;   // unpacked payload (empty for status messages)
};

// A microKORG / MS2000 message, or nothing. Status messages (21-26) carry no data.
inline std::optional<Parsed> parse (const uint8_t* m, size_t n)
{
    if (n < 6 || m[0] != 0xf0 || m[1] != korgId || (m[2] & 0xf0) != 0x30 || m[3] != modelId || m[n - 1] != 0xf7)
        return std::nullopt;
    Parsed p;
    p.channel = m[2] & 0x0f;
    p.func = m[4];
    for (size_t i = 5; i + 1 < n; ++i)
        if (m[i] & 0x80)
            return std::nullopt;
    if (p.func >= 0x40)
        p.data = unpack (m + 5, n - 6);
    if (p.func == currentDump && p.data.size() < (size_t) programBytes)
        return std::nullopt;
    if ((p.func == programsDump || p.func == allDump) && p.data.size() < (size_t) (programBytes * numPrograms))
        return std::nullopt;
    if (p.func == globalDump && p.data.size() < (size_t) globalBytes)
        return std::nullopt;
    return p;
}

// Program fields ------------------------------------------------------------------------------

inline std::string getName (const Program& p)
{
    std::string s;
    for (int i = 0; i < 12; ++i)
        s += (p[(size_t) i] >= 32 && p[(size_t) i] < 127) ? (char) p[(size_t) i] : ' ';
    while (! s.empty() && s.back() == ' ')
        s.pop_back();
    return s;
}

inline void setName (Program& p, const std::string& name)
{
    for (size_t i = 0; i < 12; ++i)
    {
        char c = i < name.size() ? name[i] : ' ';
        if (c < 32 || c > 126)
            c = ' ';
        p[i] = (uint8_t) c;
    }
}

// Voice mode in bits 4-5 of byte 16: 0 single, 2 layer, 3 vocoder.
enum class Voice { single, layer, vocoder };
inline Voice voiceMode (const Program& p)
{
    const int v = (p[16] >> 4) & 3;
    return v == 3 ? Voice::vocoder : v == 2 ? Voice::layer : Voice::single;
}

// What identifies a sound apart from its name: bytes 12-253, with bit 7 of byte 15 ignored
// (the unit sets it on some factory programs that the bank files store without it).
inline std::string soundKey (const Program& p)
{
    std::string k (p.begin() + 12, p.end());
    k[3] = (char) (k[3] & 0x7f);
    return k;
}

// The name to show for a program: its own name, or (when the unit sends 12 spaces) a short
// description from the voice mode and the OSC1 wave of timbre 1, in brackets.
inline std::string displayName (const Program& p)
{
    auto n = getName (p);
    if (! n.empty())
        return n;
    static const char* const waves[] = { "Saw", "Pulse", "Tri", "Sine", "Vox", "DWGS", "Noise", "Audio In" };
    const auto mode = voiceMode (p);
    if (mode == Voice::vocoder)
        return "(Vocoder)";
    return std::string ("(") + (mode == Voice::layer ? "Layer " : "") + waves[p[(size_t) timbre1Offset + 7] & 7] + ")";
}

inline std::string slotLabel (int slot)   // 0 -> A.11, 63 -> A.88, 64 -> b.11
{
    slot &= 0x7f;
    const int bank = (slot >> 3) & 7, num = slot & 7;
    return std::string (slot < 64 ? "A." : "b.") + (char) ('1' + bank) + (char) ('1' + num);
}

// A neutral starting sound, used until the first GET.
inline Program initProgram()
{
    Program p {};
    setName (p, "Init Program");
    p[14] = 7;      // trigger length 8
    p[15] = 0xff;   // all 8 steps on
    p[16] = 0x40;   // 01 in bits 6-7, single
    p[18] = 60;
    p[19] = 0x00; p[20] = 40; p[21] = 0; p[22] = 0;
    p[23] = 20; p[24] = 0; p[25] = 0;
    p[26] = 18; p[27] = 64; p[28] = 15; p[29] = 64;
    p[30] = 0; p[31] = 120;
    p[32] = 0x01; p[33] = 0x00; p[34] = 75; p[35] = 1; p[36] = 0; p[37] = 0;
    for (int t = 0; t < 2; ++t)
    {
        uint8_t* d = p.data() + (t == 0 ? timbre1Offset : timbre2Offset);
        d[0] = 0xff;
        d[1] = (uint8_t) (1 << 6);   // poly
        d[2] = 10; d[3] = 64; d[4] = 66; d[5] = 64; d[6] = 64;
        d[7] = 0; d[8] = 0; d[9] = 0; d[10] = 0;
        d[12] = 0; d[13] = 64; d[14] = 64; d[15] = 0;
        d[16] = 127; d[17] = 0; d[18] = 0;
        d[19] = 0; d[20] = 90; d[21] = 10; d[22] = 64; d[23] = 64; d[24] = 64;
        d[25] = 110; d[26] = 64; d[27] = 0; d[28] = 64; d[29] = 64;
        d[30] = 0; d[31] = 64; d[32] = 127; d[33] = 20;
        d[34] = 0; d[35] = 64; d[36] = 127; d[37] = 20;
        d[38] = 0x02; d[39] = 40; d[40] = 0x00;
        d[41] = 0x02; d[42] = 50; d[43] = 0x00;
        // LFO1 > cutoff, LFO2 > pitch, EG1 > OSC1 control 1, mod wheel > LFO2 frequency, all at 0.
        const uint8_t routes[] = { (4 << 4) | 2, (0 << 4) | 3, (2 << 4) | 0, (7 << 4) | 7 };
        for (int j = 0; j < 4; ++j)
        {
            d[44 + j * 2] = routes[j];
            d[45 + j * 2] = 64;
        }
    }
    return p;
}
} // namespace mk
