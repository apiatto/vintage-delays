// Unit tests for S550Sysex.h (no JUCE, no hardware): addresses, nibbles, checksum, messages, tables.
#include "../Source/S550Sysex.h"
#include <cstdio>
#include <set>

static int failures = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static void testAddresses()
{
    using namespace s5;
    CHECK (patchAddr (1) == addr (0, 0, 4, 0));
    CHECK (patchAddr (31) == addr (0, 0, 0x7c, 0));
    CHECK (toneAddr (0) == addr (0, 3, 0, 0));
    CHECK (toneAddr (1) == addr (0, 3, 2, 0));
    CHECK (segmentAddr (0, 1) == addr (1, 0, 0x01 * 0 + 0, 0) + addr (0, 1, 0x40, 0));
    CHECK (segmentAddr (3, 0) == addr (1, 0x60, 0, 0));
    // 18 segments fit inside one bank span.
    CHECK (segmentAddr (0, 17) + segmentSpan <= segmentAddr (1, 0));
    Bytes m;
    putAddr (m, addr (1, 0x20, 0x33, 0x7e));
    CHECK (getAddr (m.data()) == addr (1, 0x20, 0x33, 0x7e));

    auto l = locate (toneAddr (5) + 2 * 0x26);
    CHECK (l.area == Area::tone && l.index == 5 && l.byteOffset == 0x26);
    l = locate (patchAddr (17) + 2 * 0x11);
    CHECK (l.area == Area::patch && l.index == 17 && l.byteOffset == 0x11);
    l = locate (midiBase + 2 * miDeviceId);
    CHECK (l.area == Area::midi && l.byteOffset == 0x62);
    // Manual offsets (7-bit pairs) / 2 = byte offsets.
    CHECK (locate (functionBase + addr (0, 0, 1, 0x66)).byteOffset == fnExtCtrl);
    CHECK (locate (functionBase + addr (0, 0, 4, 0x66)).byteOffset == fnLabel2);
    CHECK (locate (midiBase + addr (0, 0, 1, 0x44)).byteOffset == miDeviceId);

    CHECK (patchName (0) == "I-11" && patchName (15) == "I-28" && patchName (16) == "II-11");
    CHECK (toneName (31) == "I-48" && toneName (32) == "II-11" && toneName (63) == "II-48");
}

static void testMessages()
{
    using namespace s5;
    // RQ1 of tone I-11: F0 41 00 1E 11 00 03 00 00 00 00 02 00 sum F7
    auto m = rq1 (0, toneAddr (0), toneSpan);
    const Bytes want { 0xf0, 0x41, 0x00, 0x1e, 0x11, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x7b, 0xf7 };
    CHECK (m == want);
    // Patch RQ1: size 00 00 04 00.
    m = rq1 (0, patchAddr (0), patchSpan);
    CHECK (m[9] == 0 && m[10] == 0 && m[11] == 4 && m[12] == 0);
    CHECK ((m[5] + m[6] + m[7] + m[8] + m[9] + m[10] + m[11] + m[12] + m[13]) % 128 == 0);

    // One parameter: TVF cutoff 0x5a of tone I-12 -> address 00 03 02 4C, nibbles 05 0A.
    m = dt1Byte (0, toneAddr (1), 0x26, 0x5a);
    CHECK (m.size() == 13 && m[4] == DT1);
    CHECK (m[5] == 0 && m[6] == 3 && m[7] == 2 && m[8] == 0x4c && m[9] == 5 && m[10] == 0x0a);
    int s = 0;
    for (size_t i = 5; i < m.size() - 1; ++i) s += m[i];
    CHECK (s % 128 == 0);

    auto p = parse (m.data(), m.size());
    CHECK (p && p->cmd == DT1 && p->checksumOk && p->address == toneAddr (1) + 0x4c && p->nibbles.size() == 2);
    m[10] ^= 1;
    p = parse (m.data(), m.size());
    CHECK (p && ! p->checksumOk);

    auto r = parse (want.data(), want.size());
    CHECK (r && r->cmd == RQ1 && r->address == toneAddr (0) && r->size == toneSpan && r->checksumOk);

    const Bytes ack { 0xf0, 0x41, 0x00, 0x1e, 0x43, 0xf7 };
    r = parse (ack.data(), ack.size());
    CHECK (r && r->cmd == ACK);
    const Bytes other { 0xf0, 0x41, 0x10, 0x16, 0x12, 0x00, 0x00, 0x00, 0x00, 0xf7 };
    CHECK (! parse (other.data(), other.size()));

    // Whole tone in DT1 blocks of 256 nibbles: one message, 128 bytes back.
    std::array<uint8_t, toneBytes> tone {};
    for (int i = 0; i < toneBytes; ++i) tone[(size_t) i] = (uint8_t) (i * 7);
    auto msgs = dt1Block (0, toneAddr (2), tone.data(), tone.size());
    CHECK (msgs.size() == 1 && msgs[0].size() == 9 + 256 + 2);
    auto q = parse (msgs[0].data(), msgs[0].size());
    CHECK (q && q->checksumOk);
    auto back = fromNibbles (q->nibbles.data(), q->nibbles.size());
    CHECK (back.size() == toneBytes && std::equal (back.begin(), back.end(), tone.begin()));
    // Patch: 512 nibbles -> two messages, second at +256 addresses.
    std::array<uint8_t, patchBytes> patch {};
    msgs = dt1Block (0, patchAddr (3), patch.data(), patch.size());
    CHECK (msgs.size() == 2);
    CHECK (getAddr (msgs[1].data() + 5) == patchAddr (3) + 256);
}

static void testSamples()
{
    using namespace s5;
    for (int v : { -2048, -1, 0, 1, 1000, 2047 })
    {
        uint8_t b[2];
        putSample (b, v);
        CHECK (b[0] < 0x80 && b[1] < 0x80 && (b[1] & 3) == 0);
        CHECK (getSample (b) == v);
    }
}

static void testTables()
{
    using namespace s5;
    auto check = [] (const std::vector<Param>& ps, int blockBytes)
    {
        std::set<int> used;
        std::set<std::string> ids;
        for (auto& p : ps)
        {
            CHECK (p.offset >= 0 && p.offset + p.size <= blockBytes);
            CHECK (ids.insert (p.id).second);
            for (int i = 0; i < p.size; ++i)
                CHECK (used.insert (p.offset + i).second);   // no overlap
            if (p.kind == Kind::list) CHECK (p.items != nullptr);
        }
    };
    check (toneParams(), toneBytes);
    check (patchParams(), patchBytes);
    // Spot checks against the manual (offset/2).
    auto find = [] (const std::vector<Param>& ps, const char* id) { for (auto& p : ps) if (std::string (p.id) == id) return p; return ps[0]; };
    CHECK (find (toneParams(), "tvaR8").offset == 0x44);        // 01 08H
    CHECK (find (toneParams(), "loopLength").offset == 0x66);   // 01 4CH
    CHECK (find (toneParams(), "atSwitch").offset == 0x7d);     // 01 7AH
    CHECK (find (patchParams(), "outAssign").offset == 0xf3);   // 03 66H
    CHECK (patchKey1 + numKeys == patchKey2 && patchKey2 + numKeys == 0xeb);

    std::array<uint8_t, toneBytes> t {};
    auto ft = find (toneParams(), "fineTune");
    writeParam (t.data(), ft, -5);
    CHECK (readParam (t.data(), ft) == -5);
    auto sp = find (toneParams(), "endPoint");
    writeParam (t.data(), sp, 221184);
    CHECK (readParam (t.data(), sp) == 221184);
}

int main()
{
    testAddresses();
    testMessages();
    testSamples();
    testTables();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
