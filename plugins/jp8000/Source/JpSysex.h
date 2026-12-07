#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include <string>
#include <optional>
#include <cstdio>

// Roland JP-8000 / JP-8080 SysEx: addresses, RQ1 / DT1 messages and the memory images they carry.
// Owner's manual JP-8000 p.121-125, JP-8080 p.193-206 (model ID 00 06 on both).
namespace jp
{
using Bytes = std::vector<uint8_t>;

constexpr int patchBytes8000 = 239;   // 00 00 - 01 6E
constexpr int patchBytes8080 = 248;   // 00 00 - 01 77
constexpr int patchBytes = patchBytes8080;   // images keep room for both models
constexpr int commonBytes8000 = 0x24, commonBytes8080 = 0x25;
constexpr int commonBytes = 0x25;
constexpr int partBytes8000 = 7, partBytes8080 = 8;
constexpr int partBytes = 8;
constexpr int systemBytes8000 = 0x17, systemBytes8080 = 0x19;
constexpr int systemBytes = 0x19;
constexpr int nameLength = 16;
constexpr int userPatches = 128, userPerformances = 64;

enum class Model { jp8000 = 0, jp8080 = 1 };
inline int patchSize (Model m)  { return m == Model::jp8000 ? patchBytes8000 : patchBytes8080; }
inline int commonSize (Model m) { return m == Model::jp8000 ? commonBytes8000 : commonBytes8080; }
inline int partSize (Model m)   { return m == Model::jp8000 ? partBytes8000 : partBytes8080; }
inline int systemSize (Model m) { return m == Model::jp8000 ? systemBytes8000 : systemBytes8080; }

using Patch = std::array<uint8_t, patchBytes>;
struct Performance
{
    std::array<uint8_t, commonBytes> common {};
    std::array<std::array<uint8_t, partBytes>, 2> part {};   // 0 = Upper, 1 = Lower
    std::array<Patch, 2> patch {};
};
using System = std::array<uint8_t, systemBytes>;

// A 4-byte address held as a 28-bit number (7 bits per byte).
using Address = uint32_t;
constexpr Address addr (int a, int b, int c, int d) { return (Address) ((a << 21) | (b << 14) | (c << 7) | d); }
inline Address addOffset (Address base, int offset) { return base + (Address) offset; }   // 7-bit carry comes for free
inline std::array<uint8_t, 4> split (Address a)
{
    return { (uint8_t) ((a >> 21) & 0x7f), (uint8_t) ((a >> 14) & 0x7f), (uint8_t) ((a >> 7) & 0x7f), (uint8_t) (a & 0x7f) };
}

constexpr Address systemAddr = addr (0x00, 0x00, 0x00, 0x00);
constexpr Address tempPerf = addr (0x01, 0x00, 0x00, 0x00);
inline Address commonAddr (Address perfBase)              { return perfBase; }
inline Address partAddr (Address perfBase, int part)      { return perfBase + addr (0, 0, 0x10 + part, 0); }
inline Address patchInPerfAddr (Address perfBase, int part) { return perfBase + addr (0, 0, 0x40 + 2 * part, 0); }
inline Address userPatchAddr (int n)                       { return addr (0x02, 0, 0, 0) + (Address) (n * 0x100); }   // 02 00 00 00 + n * 02 00
inline Address userPerfAddr (int n)                        { return addr (0x03, n, 0, 0); }

inline uint8_t checksum (const uint8_t* p, size_t n)
{
    int sum = 0;
    for (size_t i = 0; i < n; ++i) sum += p[i];
    return (uint8_t) ((128 - (sum & 0x7f)) & 0x7f);
}

// Whole messages including F0 ... F7.
inline Bytes rq1 (int device, Address a, int size)
{
    Bytes m { 0xF0, 0x41, (uint8_t) device, 0x00, 0x06, 0x11 };
    auto ab = split (a);
    auto sb = split ((Address) size);
    Bytes body (ab.begin(), ab.end());
    body.insert (body.end(), sb.begin(), sb.end());
    m.insert (m.end(), body.begin(), body.end());
    m.push_back (checksum (body.data(), body.size()));
    m.push_back (0xF7);
    return m;
}

inline Bytes dt1 (int device, Address a, const uint8_t* data, size_t n)
{
    Bytes m { 0xF0, 0x41, (uint8_t) device, 0x00, 0x06, 0x12 };
    auto ab = split (a);
    Bytes body (ab.begin(), ab.end());
    body.insert (body.end(), data, data + n);
    m.insert (m.end(), body.begin(), body.end());
    m.push_back (checksum (body.data(), body.size()));
    m.push_back (0xF7);
    return m;
}

struct Parsed
{
    int device = 0;
    int command = 0;   // 0x11 RQ1, 0x12 DT1
    Address address = 0;
    Bytes data;        // DT1: the data; RQ1: the 4 size bytes
};

// Roland DT1/RQ1 for model 00 06 with a correct checksum; anything else is not ours.
inline std::optional<Parsed> parse (const uint8_t* p, size_t n)
{
    if (n > 0 && p[0] == 0xF0) { ++p; --n; }
    if (n > 0 && p[n - 1] == 0xF7) --n;
    if (n < 10 || p[0] != 0x41 || p[2] != 0x00 || p[3] != 0x06) return std::nullopt;
    if (p[4] != 0x11 && p[4] != 0x12) return std::nullopt;
    const uint8_t* body = p + 5;
    size_t bodyLen = n - 6;   // address + data, without checksum
    if (checksum (body, bodyLen) != p[n - 1]) return std::nullopt;
    Parsed r;
    r.device = p[1];
    r.command = p[4];
    r.address = addr (body[0], body[1], body[2], body[3]);
    r.data.assign (body + 4, body + bodyLen);
    return r;
}

// Where a byte at an absolute address lands.
struct Location
{
    enum Kind { none, system, perfCommon, perfPart, perfPatch, userPatch } kind = none;
    int perf = -1;     // -1 = temporary performance, 0-63 = user performance
    int index = 0;     // part (0/1) or user patch number
    int offset = 0;    // byte inside the block
};

inline Location locate (Address a)
{
    Location l;
    int b0 = (int) ((a >> 21) & 0x7f), b1 = (int) ((a >> 14) & 0x7f), b2 = (int) ((a >> 7) & 0x7f), b3 = (int) (a & 0x7f);
    auto inPerf = [&] (int perf) -> Location
    {
        Location r; r.perf = perf;
        if (b2 == 0x00 && b3 < commonBytes) { r.kind = Location::perfCommon; r.offset = b3; }
        else if ((b2 == 0x10 || b2 == 0x11) && b3 < partBytes) { r.kind = Location::perfPart; r.index = b2 - 0x10; r.offset = b3; }
        else if (b2 >= 0x40 && b2 <= 0x43)
        {
            int part = (b2 - 0x40) / 2, off = ((b2 - 0x40) % 2) * 128 + b3;
            if (off < patchBytes) { r.kind = Location::perfPatch; r.index = part; r.offset = off; }
        }
        return r;
    };
    if (b0 == 0x00 && b1 == 0x00 && b2 == 0x00 && b3 < systemBytes) { l.kind = Location::system; l.offset = b3; return l; }
    if (b0 == 0x01 && b1 == 0x00) return inPerf (-1);
    if (b0 == 0x02)
    {
        int lin = b1 * 128 * 128 + b2 * 128 + b3;   // 7-bit linear offset inside the user patch area
        int n = lin / 0x100, off = lin % 0x100;
        if (n < userPatches && off < patchBytes) { l.kind = Location::userPatch; l.index = n; l.offset = off; }
        return l;
    }
    if (b0 == 0x03 && b1 < userPerformances) return inPerf (b1);
    return l;
}

// Two-byte values (marked # in the manual): bit 7 in the first byte, 7 bits in the second.
inline int get2 (const uint8_t* p) { return ((p[0] & 1) << 7) | (p[1] & 0x7f); }
inline void set2 (uint8_t* p, int v) { p[0] = (uint8_t) ((v >> 7) & 1); p[1] = (uint8_t) (v & 0x7f); }

inline std::string nameOf (const uint8_t* p)
{
    std::string s;
    for (int i = 0; i < nameLength; ++i) s += (p[i] >= 0x20 && p[i] <= 0x7d) ? (char) p[i] : ' ';
    while (! s.empty() && s.back() == ' ') s.pop_back();
    return s;
}
inline void setName (uint8_t* p, const std::string& s)
{
    for (int i = 0; i < nameLength; ++i)
    {
        char c = i < (int) s.size() ? s[(size_t) i] : ' ';
        p[i] = (uint8_t) ((c >= 0x20 && c <= 0x7d) ? c : ' ');
    }
}

// A set of patches and performances collected from DT1 messages (a dump, a bank file, a backup).
struct Library
{
    std::array<Patch, userPatches> patches {};
    std::array<std::vector<bool>, userPatches> patchHave {};
    std::array<Performance, userPerformances> perfs {};
    std::array<std::vector<bool>, userPerformances> perfHave {};   // common + parts + patches, by byte
    Performance temp {};
    std::vector<bool> tempHave;
    int dt1Count = 0;

    Library()
    {
        for (auto& h : patchHave) h.assign (patchBytes, false);
        for (auto& h : perfHave) h.assign (perfImageBytes, false);
        tempHave.assign (perfImageBytes, false);
    }
    static constexpr int perfImageBytes = commonBytes + 2 * partBytes + 2 * patchBytes;

    static uint8_t* perfByte (Performance& p, const Location& l, int& flat)
    {
        switch (l.kind)
        {
            case Location::perfCommon: flat = l.offset; return &p.common[(size_t) l.offset];
            case Location::perfPart:   flat = commonBytes + l.index * partBytes + l.offset; return &p.part[(size_t) l.index][(size_t) l.offset];
            case Location::perfPatch:  flat = commonBytes + 2 * partBytes + l.index * patchBytes + l.offset; return &p.patch[(size_t) l.index][(size_t) l.offset];
            case Location::none: case Location::system: case Location::userPatch: break;
        }
        return nullptr;
    }

    void add (const Parsed& m)
    {
        if (m.command != 0x12) return;
        ++dt1Count;
        for (size_t i = 0; i < m.data.size(); ++i)
        {
            auto l = locate (addOffset (m.address, (int) i));
            int flat = 0;
            if (l.kind == Location::userPatch) { patches[(size_t) l.index][(size_t) l.offset] = m.data[i]; patchHave[(size_t) l.index][(size_t) l.offset] = true; }
            else if (l.perf >= 0) { if (auto* b = perfByte (perfs[(size_t) l.perf], l, flat)) { *b = m.data[i]; perfHave[(size_t) l.perf][(size_t) flat] = true; } }
            else if (l.kind != Location::none && l.kind != Location::system)
            { if (auto* b = perfByte (temp, l, flat)) { *b = m.data[i]; tempHave[(size_t) flat] = true; } }
        }
    }

    // A patch counts once its JP-8000 part (239 bytes) is there; JP-8080 extras are optional.
    bool hasPatch (int n) const
    {
        for (int i = 0; i < patchBytes8000; ++i) if (! patchHave[(size_t) n][(size_t) i]) return false;
        return true;
    }
    bool hasPerf (int n) const
    {
        const auto& h = perfHave[(size_t) n];
        for (int i = 0; i < commonBytes8000; ++i) if (! h[(size_t) i]) return false;
        return true;
    }
    bool perfHasPatch (int n, int part) const
    {
        const auto& h = perfHave[(size_t) n];
        for (int i = 0; i < patchBytes8000; ++i) if (! h[(size_t) (commonBytes + 2 * partBytes + part * patchBytes + i)]) return false;
        return true;
    }
    bool tempHasPatch (int part) const
    {
        for (int i = 0; i < patchBytes8000; ++i) if (! tempHave[(size_t) (commonBytes + 2 * partBytes + part * patchBytes + i)]) return false;
        return true;
    }
    int countPatches() const { int c = 0; for (int i = 0; i < userPatches; ++i) c += hasPatch (i) ? 1 : 0; return c; }
    int countPerfs() const { int c = 0; for (int i = 0; i < userPerformances; ++i) c += hasPerf (i) ? 1 : 0; return c; }
};

// Splits a stream of bytes (a .syx file) into F0 ... F7 messages.
inline std::vector<Bytes> splitSysex (const uint8_t* p, size_t n)
{
    std::vector<Bytes> out;
    Bytes cur;
    bool in = false;
    for (size_t i = 0; i < n; ++i)
    {
        if (p[i] == 0xF0) { cur.assign (1, 0xF0); in = true; }
        else if (in) { cur.push_back (p[i]); if (p[i] == 0xF7) { out.push_back (cur); in = false; } }
    }
    return out;
}

inline std::string patchLabel (int n) { char b[16]; std::snprintf (b, sizeof b, "%c%d%d", n < 64 ? 'A' : 'B', (n % 64) / 8 + 1, n % 8 + 1); return b; }
inline std::string perfLabel (int n)  { char b[16]; std::snprintf (b, sizeof b, "%d%d", n / 8 + 1, n % 8 + 1); return b; }
}
