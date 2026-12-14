// E-mu Proteus/1 XR system exclusive: message builders, preset layout and the 128 preset parameters.
// Source: Proteus operation manual (E-mu), "MIDI Specifications" pages 118-128 and the 1992 addendum.
// The numeric order of the menu values (sources, destinations, LFO shapes, curves, outputs, tunings)
// is not in the manual: it follows Edisyn (EmuProteus.java) and the ranges seen in Ale's RAM backup
// (13/12/2026, firmware 2.03). See proteus/proteus-midi-spec.md in the project folder.
#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace pr
{
using Bytes = std::vector<uint8_t>;

constexpr uint8_t emuId = 0x18, productId = 0x04;
constexpr int numParams = 128;               // preset parameters 0-127
constexpr int presetMsgBytes = 265;          // F0 18 04 dd 01 ll mm + 256 + cs + F7
constexpr int numPresets = 384, numRam = 256;
using Preset = std::array<int, numParams>;   // signed values, as the unit shows them

enum Cmd : uint8_t
{
    presetRequest = 0x00, presetData = 0x01, paramRequest = 0x02, paramValue = 0x03,
    tuningRequest = 0x04, tuningData = 0x05, mapRequest = 0x06, mapData = 0x07,
    masterRequest = 0x08, versionRequest = 0x0a, versionData = 0x0b
};

// Preset request codes besides 0-383.
constexpr int allUser = -1, allFactory = -2, xrRam = -3, xrRom = -4;

// Global parameters used by the editor.
constexpr int gBasicChannel = 256, gCurrentPreset = 259, gDeviceId = 274;
// Per channel: 257-259 act on the channel chosen with 256 (as on the front panel); 384-431 are
// one parameter per channel.
constexpr int gChanVolume = 257, gChanPan = 258, gChanEnable = 384, gChanProgram = 400, gChanOut = 416;

inline void put14 (Bytes& m, int v)
{
    const int u = v & 0x3fff;   // two's complement, sign extended to bit 13
    m.push_back ((uint8_t) (u & 0x7f));
    m.push_back ((uint8_t) ((u >> 7) & 0x7f));
}

inline int get14 (const uint8_t* p, bool isSigned = true)
{
    int v = (p[0] & 0x7f) | ((p[1] & 0x7f) << 7);
    if (isSigned && v >= 8192)
        v -= 16384;
    return v;
}

inline Bytes header (int dev, uint8_t cmd) { return { 0xf0, emuId, productId, (uint8_t) (dev & 0x7f), cmd }; }

inline Bytes simpleRequest (int dev, Cmd c)
{
    auto m = header (dev, c);
    m.push_back (0xf7);
    return m;
}

inline Bytes requestPreset (int dev, int number)
{
    auto m = header (dev, presetRequest);
    put14 (m, number);
    m.push_back (0xf7);
    return m;
}

inline Bytes requestParam (int dev, int param)
{
    auto m = header (dev, paramRequest);
    put14 (m, param);
    m.push_back (0xf7);
    return m;
}

inline Bytes paramMessage (int dev, int param, int value)
{
    auto m = header (dev, paramValue);
    put14 (m, param);
    put14 (m, value);
    m.push_back (0xf7);
    return m;
}

// Checksum: sum of the 256 data bytes, modulo 128.
inline Bytes presetMessage (int dev, int number, const Preset& p)
{
    auto m = header (dev, presetData);
    put14 (m, number);
    int sum = 0;
    for (int v : p)
    {
        const size_t at = m.size();
        put14 (m, v);
        sum += m[at] + m[at + 1];
    }
    m.push_back ((uint8_t) (sum & 0x7f));
    m.push_back (0xf7);
    return m;
}

struct Parsed
{
    int dev = 0;
    uint8_t cmd = 0;
    int number = 0;       // preset number, or parameter number for 03
    int value = 0;        // parameter value for 03
    Preset preset {};
    bool checksumOk = true;
    std::string version;  // for 0B: "2.03"
    std::vector<std::pair<int, int>> pairs;   // for 03: every (parameter, value), the master dump has many
    bool xr = false;
};

// One complete message F0 ... F7. Only messages for this product.
inline std::optional<Parsed> parse (const uint8_t* d, size_t n)
{
    if (n < 6 || d[0] != 0xf0 || d[1] != emuId || d[2] != productId || d[n - 1] != 0xf7)
        return std::nullopt;
    Parsed p;
    p.dev = d[3];
    p.cmd = d[4];
    if (p.cmd == presetData)
    {
        if (n != (size_t) presetMsgBytes)
            return std::nullopt;
        p.number = get14 (d + 5, false);
        int sum = 0;
        for (int i = 0; i < numParams; ++i)
        {
            const uint8_t* q = d + 7 + i * 2;
            sum += q[0] + q[1];
            p.preset[(size_t) i] = get14 (q);
        }
        p.checksumOk = (sum & 0x7f) == d[7 + numParams * 2];
        return p;
    }
    if (p.cmd == paramValue)
    {
        // One or more (parameter, value) pairs: the answer to a master settings request packs many.
        if (n < 10 || (n - 6) % 4 != 0)
            return std::nullopt;
        for (size_t i = 5; i + 4 < n; i += 4)
            p.pairs.emplace_back (get14 (d + i, false), get14 (d + i + 2));
        p.number = p.pairs.front().first;
        p.value = p.pairs.front().second;
        return p;
    }
    if (p.cmd == versionData)
    {
        if (n < 10)
            return std::nullopt;
        p.xr = d[5] == 1;
        p.version = std::string (1, (char) d[6]) + "." + std::string (1, (char) d[7]) + std::string (1, (char) d[8]);
        return p;
    }
    if (p.cmd == mapData || p.cmd == tuningData)
        return p;
    return std::nullopt;
}

// Splits a file or a stream into complete SysEx messages.
inline std::vector<Bytes> splitSysex (const uint8_t* d, size_t n)
{
    std::vector<Bytes> out;
    Bytes cur;
    bool in = false;
    for (size_t i = 0; i < n; ++i)
    {
        if (d[i] == 0xf0) { cur.assign (1, 0xf0); in = true; }
        else if (in)
        {
            if (d[i] & 0x80 && d[i] != 0xf7) { in = false; continue; }
            cur.push_back (d[i]);
            if (d[i] == 0xf7) { out.push_back (cur); in = false; }
        }
    }
    return out;
}

//==============================================================================
// Names

inline std::string presetName (const Preset& p)
{
    std::string s;
    for (int i = 0; i < 12; ++i)
    {
        const int c = p[(size_t) i];
        s += (c >= 32 && c < 127) ? (char) c : ' ';
    }
    return s;
}

inline std::string trimmed (std::string s)
{
    while (! s.empty() && s.back() == ' ')
        s.pop_back();
    return s;
}

inline void setPresetName (Preset& p, const std::string& s)
{
    for (int i = 0; i < 12; ++i)
    {
        const char c = i < (int) s.size() ? s[(size_t) i] : ' ';
        p[(size_t) i] = (c >= 32 && c < 127) ? c : ' ';
    }
}

inline const char* const* noteNames()
{
    static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return n;
}

inline std::string noteName (int key)
{
    key = key < 0 ? 0 : (key > 127 ? 127 : key);
    return std::string (noteNames()[key % 12]) + std::to_string (key / 12 - 2);
}

inline const std::vector<std::string>& instruments()
{
    static const std::vector<std::string> v {
        "None", "Piano", "Piano Pad", "Loose Piano", "Tight Piano", "Strings", "Long Strings", "Slow Strings", "Dark Strings",
        "Voices", "Slow Voices", "Dark Choir", "Synth Flute", "Soft Flute", "Alto Sax", "Tenor Sax", "Baritone Sax", "Dark Sax",
        "Soft Trumpet", "Dark Soft Trumpet", "Hard Trumpet", "Dark Hard Trumpet", "Horn Falls", "Trombone 1", "Trombone 2",
        "French Horn", "Brass 1", "Brass 2", "Brass 3", "Trombone/Sax", "Guitar Mute", "Electric Guitar", "Acoustic Guitar",
        "Rock Bass", "Stone Bass", "Flint Bass", "Funk Slap", "Funk Pop", "Harmonics", "Rock/Harmonics", "Stone/Harmonics",
        "Nose Bass", "Bass Synth 1", "Bass Synth 2", "Synth Pad", "Medium Env Pad", "Long Env Pad", "Dark Synth",
        "Percussive Organ", "Marimba", "Vibraphone", "All Perc (bal)", "All Perc (unbal)", "Std Perc Setup 1",
        "Std Perc Setup 2", "Std Perc Setup 3", "Kicks", "Snares", "Toms", "Cymbals", "Latin Drums", "Latin Percussion",
        "Agogo Bell", "Woodblock", "Conga", "Timbale", "Ride Cymbal", "Percussion FX1", "Percussion FX2", "Metal",
        "Oct 1 (Sine)", "Oct 2 All", "Oct 3 All", "Oct 4 All", "Oct 5 All", "Oct 6 All", "Oct 7 All", "Oct 2 Odd",
        "Oct 3 Odd", "Oct 4 Odd", "Oct 5 Odd", "Oct 6 Odd", "Oct 7 Odd", "Oct 2 Even", "Oct 3 Even", "Oct 4 Even",
        "Oct 5 Even", "Oct 6 Even", "Oct 7 Even", "Low Odds", "Low Evens", "Four Octaves", "Synth Cycle 1", "Synth Cycle 2",
        "Synth Cycle 3", "Synth Cycle 4", "Fundamental Gone 1", "Fundamental Gone 2", "Bite Cycle", "Buzzy Cycle 1",
        "Metalphone 1", "Metalphone 2", "Metalphone 3", "Metalphone 4", "Duck Cycle 1", "Duck Cycle 2", "Duck Cycle 3",
        "Wind Cycle 1", "Wind Cycle 2", "Wind Cycle 3", "Wind Cycle 4", "Organ Cycle 1", "Organ Cycle 2", "Noise",
        "Stray Voice 1", "Stray Voice 2", "Stray Voice 3", "Stray Voice 4", "Synth String 1", "Synth String 2", "Animals",
        "Reed", "Pluck 1", "Pluck 2", "Mallet 1", "Mallet 2" };
    return v;
}

//==============================================================================
// The preset parameters

enum class Fmt { number, sign, onoff, list, note, instrument, link, bend, pan };

struct ParamDef
{
    int num;              // parameter number 0-127
    const char* id;       // AU parameter id
    const char* label;
    int min, max, def;
    Fmt fmt;
    std::vector<std::string> names;   // Fmt::list
};

inline const std::vector<std::string>& lfoShapes() { static const std::vector<std::string> v { "Random", "Triangle", "Sine", "Sawtooth", "Square" }; return v; }
inline const std::vector<std::string>& velCurves() { static const std::vector<std::string> v { "Off", "Curve 1", "Curve 2", "Curve 3", "Curve 4", "Global" }; return v; }
inline const std::vector<std::string>& tunings() { static const std::vector<std::string> v { "Equal", "Just C", "Vallotti", "19 Tone", "Gamelan", "User" }; return v; }
inline const std::vector<std::string>& channelOutputs() { static const std::vector<std::string> v { "Main", "Sub 1", "Sub 2", "Preset" }; return v; }
inline const std::vector<std::string>& outputs() { static const std::vector<std::string> v { "Main", "Sub 1", "Sub 2" }; return v; }
inline const std::vector<std::string>& xfadeModes() { static const std::vector<std::string> v { "Off", "Crossfade", "Cross-Switch" }; return v; }
inline const std::vector<std::string>& xfadeDirs() { static const std::vector<std::string> v { "Pri > Sec", "Sec > Pri" }; return v; }
inline const std::vector<std::string>& kvSources() { static const std::vector<std::string> v { "Key", "Velocity" }; return v; }
inline const std::vector<std::string>& rtSources()
{
    static const std::vector<std::string> v { "Pitch Wheel", "Ctrl A", "Ctrl B", "Ctrl C", "Ctrl D", "Mono Press", "Poly Press", "LFO 1", "LFO 2", "Aux Env" };
    return v;
}
inline const std::vector<std::string>& destinations()
{
    static const std::vector<std::string> v { "Off", "Pitch", "Pri Pitch", "Sec Pitch", "Volume", "Pri Volume", "Sec Volume",
        "Attack", "Pri Attack", "Sec Attack", "Decay", "Pri Decay", "Sec Decay", "Release", "Pri Release", "Sec Release",
        "Crossfade", "LFO1 Amount", "LFO1 Rate", "LFO2 Amount", "LFO2 Rate", "Aux Amount", "Aux Attack", "Aux Decay",
        "Aux Release", "Sample Start", "Pri Smp Start", "Sec Smp Start", "Pan", "Pri Pan", "Sec Pan", "Tone", "Pri Tone", "Sec Tone" };
    return v;
}
inline std::vector<std::string> rtDestinations() { auto v = destinations(); v.resize (25); return v; }
inline const std::vector<std::string>& fsDestinations()
{
    static const std::vector<std::string> v { "Off", "Sustain", "Pri Sustain", "Sec Sustain", "Alt Env", "Pri Alt Env", "Sec Alt Env",
        "Alt Release", "Pri Alt Rel", "Sec Alt Rel", "Cross-Switch" };
    return v;
}

inline std::vector<ParamDef> buildParams()
{
    std::vector<ParamDef> v;
    auto add = [&v] (int num, std::string id, std::string label, int mn, int mx, int def, Fmt f, std::vector<std::string> names = {})
    {
        // ids and labels are kept alive by a static pool
        static std::vector<std::unique_ptr<std::string>> pool;
        pool.push_back (std::make_unique<std::string> (id));
        const char* i = pool.back()->c_str();
        pool.push_back (std::make_unique<std::string> (label));
        const char* l = pool.back()->c_str();
        v.push_back ({ num, i, l, mn, mx, def, f, std::move (names) });
    };
    for (int i = 0; i < 3; ++i)
        add (12 + i, "link" + std::to_string (i + 1), "Link " + std::to_string (i + 1), -1, 383, -1, Fmt::link);
    add (15, "key_lo", "Key Low", 0, 127, 0, Fmt::note);
    for (int i = 0; i < 3; ++i)
        add (16 + i, "link" + std::to_string (i + 1) + "_lo", "Link " + std::to_string (i + 1) + " Low", 0, 127, 0, Fmt::note);
    add (19, "key_hi", "Key High", 0, 127, 127, Fmt::note);
    for (int i = 0; i < 3; ++i)
        add (20 + i, "link" + std::to_string (i + 1) + "_hi", "Link " + std::to_string (i + 1) + " High", 0, 127, 127, Fmt::note);
    for (int l = 0; l < 2; ++l)
    {
        const int b = l == 0 ? 23 : 41;
        const std::string p = l == 0 ? "pri_" : "sec_", P = l == 0 ? "Pri " : "Sec ";
        add (b + 0, p + "instrument", P + "Instrument", 0, 125, l == 0 ? 1 : 0, Fmt::instrument);
        add (b + 1, p + "start", P + "Sample Start", 0, 127, 0, Fmt::number);
        add (b + 2, p + "coarse", P + "Coarse Tune", -36, 36, 0, Fmt::sign);
        add (b + 3, p + "fine", P + "Fine Tune", -64, 64, 0, Fmt::sign);
        add (b + 4, p + "volume", P + "Volume", 0, 127, 127, Fmt::number);
        add (b + 5, p + "pan", P + "Pan", -7, 7, 0, Fmt::pan);
        add (b + 6, p + "delay", P + "Delay", 0, 127, 0, Fmt::number);
        add (b + 7, p + "key_lo", P + "Key Low", 0, 127, 0, Fmt::note);
        add (b + 8, p + "key_hi", P + "Key High", 0, 127, 127, Fmt::note);
        add (b + 9, p + "attack", P + "Attack", 0, 99, 0, Fmt::number);
        add (b + 10, p + "hold", P + "Hold", 0, 99, 0, Fmt::number);
        add (b + 11, p + "decay", P + "Decay", 0, 99, 0, Fmt::number);
        add (b + 12, p + "sustain", P + "Sustain", 0, 99, 99, Fmt::number);
        add (b + 13, p + "release", P + "Release", 0, 99, 16, Fmt::number);
        add (b + 14, p + "alt_env", P + "Alt Envelope", 0, 1, 0, Fmt::onoff);
        add (b + 15, p + "solo", P + "Solo", 0, 1, 0, Fmt::onoff);
        add (b + 16, p + "chorus", P + "Chorus", 0, 1, 0, Fmt::onoff);
        add (b + 17, p + "reverse", P + "Reverse", 0, 1, 0, Fmt::onoff);
    }
    add (59, "xf_mode", "Crossfade Mode", 0, 2, 0, Fmt::list, xfadeModes());
    add (60, "xf_dir", "Crossfade Direction", 0, 1, 0, Fmt::list, xfadeDirs());
    add (61, "xf_balance", "Crossfade Balance", 0, 127, 64, Fmt::number);
    add (62, "xf_amount", "Crossfade Amount", 0, 255, 128, Fmt::number);
    add (63, "xf_switch", "Switch Point", 0, 127, 60, Fmt::number);
    for (int l = 0; l < 2; ++l)
    {
        const int b = l == 0 ? 64 : 69;
        const std::string p = "lfo" + std::to_string (l + 1) + "_", P = "LFO " + std::to_string (l + 1) + " ";
        add (b + 0, p + "shape", P + "Shape", 0, 4, 1, Fmt::list, lfoShapes());
        add (b + 1, p + "rate", P + "Rate", 0, 127, 64, Fmt::number);
        add (b + 2, p + "delay", P + "Delay", 0, 127, 0, Fmt::number);
        add (b + 3, p + "var", P + "Variation", 0, 127, 0, Fmt::number);
        add (b + 4, p + "amount", P + "Amount", -128, 127, 0, Fmt::sign);
    }
    add (74, "aux_delay", "Aux Delay", 0, 127, 0, Fmt::number);
    add (75, "aux_attack", "Aux Attack", 0, 99, 0, Fmt::number);
    add (76, "aux_hold", "Aux Hold", 0, 99, 0, Fmt::number);
    add (77, "aux_decay", "Aux Decay", 0, 99, 0, Fmt::number);
    add (78, "aux_sustain", "Aux Sustain", 0, 99, 99, Fmt::number);
    add (79, "aux_release", "Aux Release", 0, 99, 20, Fmt::number);
    add (80, "aux_amount", "Aux Amount", -128, 127, 0, Fmt::sign);
    for (int i = 0; i < 6; ++i)
        add (81 + i, "kv" + std::to_string (i + 1) + "_src", "Key/Vel " + std::to_string (i + 1) + " Source", 0, 1, 1, Fmt::list, kvSources());
    for (int i = 0; i < 6; ++i)
        add (87 + i, "kv" + std::to_string (i + 1) + "_dst", "Key/Vel " + std::to_string (i + 1) + " Dest", 0, 33, 0, Fmt::list, destinations());
    for (int i = 0; i < 6; ++i)
        add (93 + i, "kv" + std::to_string (i + 1) + "_amt", "Key/Vel " + std::to_string (i + 1) + " Amount", -128, 127, 0, Fmt::sign);
    for (int i = 0; i < 8; ++i)
        add (99 + i, "rt" + std::to_string (i + 1) + "_src", "Realtime " + std::to_string (i + 1) + " Source", 0, 9, 0, Fmt::list, rtSources());
    for (int i = 0; i < 8; ++i)
        add (107 + i, "rt" + std::to_string (i + 1) + "_dst", "Realtime " + std::to_string (i + 1) + " Dest", 0, 24, 0, Fmt::list, rtDestinations());
    for (int i = 0; i < 3; ++i)
        add (115 + i, "fs" + std::to_string (i + 1) + "_dst", "Footswitch " + std::to_string (i + 1), 0, 10, 0, Fmt::list, fsDestinations());
    const char* ctl[] = { "A", "B", "C", "D" };
    for (int i = 0; i < 4; ++i)
        add (118 + i, std::string ("ctrl_") + (char) ('a' + i) + "_amt", std::string ("Controller ") + ctl[i] + " Amount", -128, 127, 0, Fmt::sign);
    add (122, "pressure_amt", "Pressure Amount", -128, 127, 0, Fmt::sign);
    add (123, "bend", "Pitch Bend Range", 0, 13, 13, Fmt::bend);
    add (124, "vel_curve", "Velocity Curve", 0, 5, 5, Fmt::list, velCurves());
    add (125, "key_center", "Keyboard Center", 0, 127, 60, Fmt::note);
    add (126, "output", "Mix Output", 0, 2, 0, Fmt::list, outputs());
    add (127, "tuning", "Keyboard Tuning", 0, 5, 0, Fmt::list, tunings());
    return v;
}

// All preset parameters except the name (0-11), in parameter number order.
inline const std::vector<ParamDef>& params()
{
    static const std::vector<ParamDef> v = buildParams();
    return v;
}

inline std::string text (const ParamDef& d, int v)
{
    switch (d.fmt)
    {
        case Fmt::sign: return (v > 0 ? "+" : "") + std::to_string (v);
        case Fmt::onoff: return v != 0 ? "On" : "Off";
        case Fmt::list: return v >= 0 && v < (int) d.names.size() ? d.names[(size_t) v] : std::to_string (v);
        case Fmt::note: return noteName (v);
        case Fmt::instrument:
        {
            const int n = v & 0xff;
            if (n == 0) return "None";
            char b[16];
            std::snprintf (b, sizeof b, "I%03d ", n);
            return b + (n < (int) instruments().size() ? instruments()[(size_t) n] : std::string ("?"));
        }
        case Fmt::link:
        {
            if (v < 0) return "Off";
            char b[16];
            std::snprintf (b, sizeof b, "%03d", v);
            return b;
        }
        case Fmt::bend: return v >= 13 ? "Global" : "+/- " + std::to_string (v);
        case Fmt::pan: return v == 0 ? "0" : (v > 0 ? "R" + std::to_string (v) : "L" + std::to_string (-v));
        case Fmt::number:
        default: return std::to_string (v);
    }
}

// A neutral starting preset (what INIT puts in the editor).
inline Preset initPreset()
{
    Preset p {};
    for (const auto& d : params())
        p[(size_t) d.num] = d.def;
    setPresetName (p, "Untitled");
    return p;
}

inline std::string presetLabel (int n)
{
    char b[16];
    std::snprintf (b, sizeof b, "%03d", n);
    return b;
}

} // namespace pr
