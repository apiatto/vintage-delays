#pragma once

// FB-01 system exclusive messages (owner's manual pages 47-57). s = System Channel 0-15, i = instrument 0-7.
//
//   requests      F0 43 75 0s 20 00 0x F7    voice bank x (0-6; 0-1 = RAM banks 1-2)
//                 F0 43 75 0s 20 01 00 F7    current configuration
//                 F0 43 75 0s 20 02 xx F7    configuration memory xx (0-19)
//                 F0 43 75 0s 20 03 00 F7    all configuration memories
//                 F0 43 75 0s 20 04 00 F7    identification number
//                 F0 43 75 0s 28+i 00 00 F7  voice of instrument i
//   dumps         same header with 00 instead of 20 (08+i for an instrument voice), then packets:
//                 count high, count low, data, checksum (two's complement of the sum of the data bytes)
//                 Voice data travels as nibble pairs, low nibble first; configuration data as plain bytes.
//   parameters    F0 43 75 0s 18+i pp dd F7          instrument parameter $00-$17
//                 F0 43 75 0s 18+i 40+off lo hi F7   voice byte at offset `off` (low nibble, high nibble)
//                 F0 43 75 0s 10 pp dd F7            system: $20 system channel, $21 memory protect,
//                                                    $22 configuration number, $24 master level
//   handshake     F0 43 6s 0x F7                     x = 2 ACK, 3 NAK, 4 cancel

#include <cstdint>
#include <vector>
#include "Fb01Map.h"

namespace fb::sysex
{
using Bytes = std::vector<uint8_t>;

inline Bytes request (int sysCh, int type, int number)
{
    return { 0xf0, 0x43, 0x75, (uint8_t) (sysCh & 15), 0x20, (uint8_t) type, (uint8_t) (number & 0x7f), 0xf7 };
}
inline Bytes requestVoiceBank (int sysCh, int bank)       { return request (sysCh, 0, bank); }
inline Bytes requestCurrentConfig (int sysCh)             { return request (sysCh, 1, 0); }
inline Bytes requestConfigMemory (int sysCh, int number)  { return request (sysCh, 2, number); }
inline Bytes requestAllConfigs (int sysCh)                { return request (sysCh, 3, 0); }
inline Bytes requestIdentification (int sysCh)            { return request (sysCh, 4, 0); }
inline Bytes requestInstrumentVoice (int sysCh, int instrument)
{
    return { 0xf0, 0x43, 0x75, (uint8_t) (sysCh & 15), (uint8_t) (0x28 + (instrument & 7)), 0x00, 0x00, 0xf7 };
}

inline Bytes instrumentParameter (int sysCh, int instrument, int parameter, int value)
{
    return { 0xf0, 0x43, 0x75, (uint8_t) (sysCh & 15), (uint8_t) (0x18 + (instrument & 7)),
             (uint8_t) (parameter & 0x7f), (uint8_t) (value & 0x7f), 0xf7 };
}

inline Bytes voiceParameter (int sysCh, int instrument, int offset, int value)
{
    return { 0xf0, 0x43, 0x75, (uint8_t) (sysCh & 15), (uint8_t) (0x18 + (instrument & 7)),
             (uint8_t) (0x40 + (offset & 0x3f)), (uint8_t) (value & 0x0f), (uint8_t) ((value >> 4) & 0x0f), 0xf7 };
}

inline Bytes systemParameter (int sysCh, int parameter, int value)
{
    return { 0xf0, 0x43, 0x75, (uint8_t) (sysCh & 15), 0x10, (uint8_t) (parameter & 0x7f), (uint8_t) (value & 0x7f), 0xf7 };
}
inline constexpr int sysMemoryProtect = 0x21, sysConfigNumber = 0x22, sysMasterLevel = 0x24;

inline uint8_t checksum (const uint8_t* data, size_t n)
{
    unsigned sum = 0;
    for (size_t i = 0; i < n; ++i) sum += data[i];
    return (uint8_t) ((0u - sum) & 0x7f);
}

inline void appendPacket (Bytes& m, const Bytes& data)
{
    m.push_back ((uint8_t) ((data.size() >> 7) & 0x7f));
    m.push_back ((uint8_t) (data.size() & 0x7f));
    m.insert (m.end(), data.begin(), data.end());
    m.push_back (checksum (data.data(), data.size()));
}

inline Bytes nibbles (const uint8_t* bytes, size_t n)
{
    Bytes out;
    out.reserve (n * 2);
    for (size_t i = 0; i < n; ++i)
    {
        out.push_back ((uint8_t) (bytes[i] & 0x0f));
        out.push_back ((uint8_t) (bytes[i] >> 4));
    }
    return out;
}

// Voice dump to instrument i: replaces the voice the instrument plays (its edit buffer), not a memory.
inline Bytes instrumentVoiceDump (int sysCh, int instrument, const Voice& v)
{
    Bytes m { 0xf0, 0x43, 0x75, (uint8_t) (sysCh & 15), (uint8_t) (0x08 + (instrument & 7)), 0x00, 0x00 };
    appendPacket (m, nibbles (v.data(), v.size()));
    m.push_back (0xf7);
    return m;
}

// Current configuration buffer (not a memory).
inline Bytes currentConfigDump (int sysCh, const Config& c)
{
    Bytes m { 0xf0, 0x43, 0x75, (uint8_t) (sysCh & 15), 0x00, 0x01, 0x00 };
    appendPacket (m, Bytes (c.begin(), c.end()));
    m.push_back (0xf7);
    return m;
}

// Voice bank dump to RAM bank 0-1 (panel banks 1-2): the bank header packet as the unit sent it
// (32 bytes in nibbles: name + reserved), then 48 voices. The unit refuses it while memory protect is on.
inline Bytes voiceBankDump (int sysCh, int bank, const Bytes& headerPacket, const std::vector<Voice>& voices)
{
    Bytes m { 0xf0, 0x43, 0x75, (uint8_t) (sysCh & 15), 0x00, 0x00, (uint8_t) (bank & 0x7f) };
    appendPacket (m, headerPacket);
    for (const auto& v : voices)
        appendPacket (m, nibbles (v.data(), v.size()));
    m.push_back (0xf7);
    return m;
}

//==============================================================================
// Reading what the unit sends.

enum class Kind { none, instrumentVoice, voiceBank, currentConfig, configMemory, allConfigs, identification,
                  ack, nak, cancel, other };

struct Parsed
{
    Kind kind = Kind::none;
    int sysCh = 0, instrument = 0, number = 0;
    bool checksumOk = true;
    std::vector<Bytes> packets;     // packet payloads as received (nibbles for voice data)
};

// Splits the packets after a 7-byte header. Returns false when the layout does not add up.
inline bool readPackets (const uint8_t* d, size_t size, size_t start, Parsed& p)
{
    size_t i = start;
    while (i + 1 < size && d[i] != 0xf7)
    {
        const size_t n = ((size_t) d[i] << 7) | d[i + 1];
        if (i + 2 + n + 1 > size)
            return false;
        Bytes data (d + i + 2, d + i + 2 + n);
        if (checksum (data.data(), data.size()) != d[i + 2 + n])
            p.checksumOk = false;
        p.packets.push_back (std::move (data));
        i += 2 + n + 1;
    }
    return i < size && d[i] == 0xf7;
}

inline Parsed parse (const uint8_t* d, size_t size)
{
    Parsed p;
    if (size < 5 || d[0] != 0xf0 || d[1] != 0x43 || d[size - 1] != 0xf7)
        return p;

    if ((d[2] & 0xf0) == 0x60 && size == 5)
    {
        p.sysCh = d[2] & 15;
        p.kind = d[3] == 2 ? Kind::ack : d[3] == 3 ? Kind::nak : d[3] == 4 ? Kind::cancel : Kind::other;
        return p;
    }
    p.kind = Kind::other;
    if (d[2] != 0x75 || size < 8)
        return p;
    p.sysCh = d[3] & 15;

    Kind k = Kind::other;
    if ((d[4] & 0xf8) == 0x08 && d[5] == 0 && d[6] == 0)
    {
        k = Kind::instrumentVoice;
        p.instrument = d[4] & 7;
    }
    else if (d[4] == 0x00)
    {
        p.number = d[6];
        switch (d[5])
        {
            case 0: k = Kind::voiceBank; break;
            case 1: k = Kind::currentConfig; break;
            case 2: k = Kind::configMemory; break;
            case 3: k = Kind::allConfigs; break;
            case 4: k = Kind::identification; break;
            default: break;
        }
    }
    if (k == Kind::other || ! readPackets (d, size, 7, p))
        return p;
    p.kind = k;
    return p;
}

inline bool denibble (const Bytes& packet, uint8_t* out, size_t n)
{
    if (packet.size() < n * 2)
        return false;
    for (size_t i = 0; i < n; ++i)
    {
        if (packet[2 * i] > 15 || packet[2 * i + 1] > 15)
            return false;
        out[i] = (uint8_t) (packet[2 * i] | (packet[2 * i + 1] << 4));
    }
    return true;
}

inline bool voiceFromPacket (const Bytes& packet, Voice& v) { return denibble (packet, v.data(), v.size()); }

inline bool configFromPacket (const Bytes& packet, Config& c)
{
    if (packet.size() < c.size())
        return false;
    std::copy (packet.begin(), packet.begin() + (long) c.size(), c.begin());
    return true;
}

// Voices of a bank dump: the first packet is the bank header (name), then one packet per voice.
// Tolerant of a bank whose voices are all in a single packet, as some librarian files store them.
inline std::vector<Voice> voicesFromBank (const Parsed& p)
{
    std::vector<Voice> voices;
    for (size_t k = 0; k < p.packets.size(); ++k)
    {
        const auto& packet = p.packets[k];
        if (packet.size() == (size_t) voiceBytes * 2)
        {
            Voice v {};
            if (voiceFromPacket (packet, v))
                voices.push_back (v);
        }
        else if (packet.size() >= (size_t) voiceBytes * 2 * 48)
        {
            for (size_t i = 0; i + voiceBytes * 2 <= packet.size(); i += voiceBytes * 2)
            {
                Voice v {};
                if (denibble (Bytes (packet.begin() + (long) i, packet.begin() + (long) (i + voiceBytes * 2)), v.data(), v.size()))
                    voices.push_back (v);
            }
        }
    }
    return voices;
}
} // namespace fb::sysex
