#pragma once
// How the Studio 400 stores effect parameter values, as verified on Ale's unit on 5/12/2026
// (24h replies compared with the front-panel display, see studio400/captures/2026-12-05):
//   percentages          raw 0-100
//   signed values        raw - 99 (Balance, Pan, Feedback: -99..+99)
//   numbered scales      raw + 1 (Dispersion 7 = 06h)
//   On/Off               00 / 01
//   Delay Time           16 bit big endian, two bytes in the 24h block (02 BC = 700 ms)
// Anything else (lists such as X-Over Type or Frequency) is shown as its raw index.

#include "S400FxTable.h"
#include "S400Defaults.h"
#include <string>
#include <vector>

namespace s400
{
enum class ValueKind { raw, percent, signed99, plusOne, onOff, ms16, defaultType, modifier, inMode, outMode, wave, lfoSelect, xoverType, freq, lpfType, gateType, reverbType, lowPass, gateTime,
                       // From the manual's ranges, same pattern as the verified signed values (raw - max); NOT yet seen on the display:
                       dB12, signed50, semitones, msRaw, phase };

// Crossover / filter frequencies, 25 Hz to 20 kHz in third octaves (manual pg. 17, 28): index 1Dh = 20 kHz (seen 5/12).
inline const char* const freqNames[] = { "25Hz", "31.5Hz", "40Hz", "50Hz", "63Hz", "80Hz", "100Hz", "125Hz", "160Hz", "200Hz", "250Hz", "315Hz",
    "400Hz", "500Hz", "630Hz", "800Hz", "1kHz", "1.25kHz", "1.6kHz", "2kHz", "2.5kHz", "3.15kHz", "4kHz", "5kHz", "6.3kHz", "8kHz",
    "10kHz", "12.5kHz", "16kHz", "20kHz" };
constexpr int numFreqs = 30;

inline bool nameHas (const char* name, const char* part) { return std::string (name).find (part) != std::string::npos; }

inline ValueKind kindOf (const char* name)
{
    const std::string n (name);
    if (n == "X-Over Type") return ValueKind::xoverType;                  // 00 = LP (seen 5/12), 01 = HP
    if (n == "X-Over" || n == "Frequency" || n == "Freq") return ValueKind::freq;   // "X-Over" alone: Rotary Speaker split
    if (n == "LPF Type") return ValueKind::lpfType;
    // Gated reverbs (manual pg. 17): Type = one of 12 gate shapes, Time 25-300/500 ms, LowPass from 100 Hz.
    // Time 11 = 300 ms and Default "300msDecay" agree (seen 5/12); the shape order follows the manual's list.
    if (n == "Type") return ValueKind::gateType;
    if (n == "Time") return ValueKind::gateTime;
    if (n == "LowPass" || n == "Low Pass") return ValueKind::lowPass;
    if (n == "Reverb Type") return ValueKind::reverbType;                       // Pre / Post delay
    if (n == "On/Off" || nameHas (name, "X-Over")) return ValueKind::onOff; // Primary / Secondary X-Over
    if (n == "Delay Time") return ValueKind::ms16;
    if (nameHas (name, "Pan") || n == "Balance" || nameHas (name, "FeedBack") || nameHas (name, "Feedback"))
        return ValueKind::signed99;
    if (nameHas (name, "Level") || nameHas (name, "Lvl") || n == "Density" || n == "Diffusion"
        || (n.rfind ("Out", 0) == 0 && n != "Output") || nameHas (name, " Out") || (n.rfind ("Dly", 0) == 0 && n.size() == 4))
        return ValueKind::percent;
    if (n == "Dispersion") return ValueKind::plusOne;
    // Not yet verified on the unit (manual ranges, offset = maximum like Balance):
    auto isBandName = [&n]   // graphic EQ bands are named by their frequency ("80Hz", "1.25kHz")
    {
        return n.size() > 2 && n.compare (n.size() - 2, 2, "Hz") == 0 && n.find (' ') == std::string::npos && (n[0] >= '0' && n[0] <= '9');
    };
    if (isBandName() || n == "Gain" || (nameHas (name, "Gain") && ! nameHas (name, "Level"))) return ValueKind::dB12;   // -12..+12
    if (n.rfind ("Dtn", 0) == 0 || n.rfind ("Detn", 0) == 0) return ValueKind::signed50;                                // -50..+50 %
    if (n.rfind ("Shft", 0) == 0) return ValueKind::semitones;                                                         // -24..+24
    if (n == "Delay A" || n == "Delay B" || n == "Delay C" || n == "Delay D" || n == "Chorus Delay" || n == "Flange Delay" || n == "Delay")
        return ValueKind::msRaw;
    if (n.rfind ("Phase", 0) == 0) return ValueKind::phase;
    if (n.rfind ("Bal ", 0) == 0) return ValueKind::signed99;
    if (n == "FX level" || n == "Smear") return ValueKind::percent;
    if (n.rfind ("Default", 0) == 0) return ValueKind::defaultType;
    return ValueKind::raw;
}

struct ValueRange { int lo, hi; };

// The longest delay of a type, from its name ("Dual Dly(700ms)" = 700); 0 when the name has none.
inline int maxDelayMs (const FxType* fx)
{
    if (fx == nullptr) return 0;
    const std::string n (fx->name);
    const auto end = n.find ("ms");
    if (end == std::string::npos) return 0;
    auto start = end;
    while (start > 0 && n[start - 1] >= '0' && n[start - 1] <= '9') --start;
    return start < end ? std::stoi (n.substr (start, end - start)) : 0;
}
inline ValueRange rangeOf (ValueKind k)
{
    switch (k)
    {
        case ValueKind::percent:  return { 0, 100 };
        case ValueKind::signed99: return { 0, 198 };
        case ValueKind::onOff:    return { 0, 1 };
        case ValueKind::ms16:     return { 0, 2000 };
        case ValueKind::xoverType:
        case ValueKind::lpfType:  return { 0, 1 };
        case ValueKind::freq:     return { 0, numFreqs - 1 };
        case ValueKind::inMode:   return { 0, 8 };
        case ValueKind::gateType:   return { 0, 11 };
        case ValueKind::reverbType: return { 0, 9 };
        case ValueKind::lowPass:    return { 0, numFreqs - 7 };
        case ValueKind::gateTime:   return { 0, 19 };
        case ValueKind::dB12:       return { 0, 24 };
        case ValueKind::signed50:   return { 0, 100 };
        case ValueKind::semitones:  return { 0, 48 };
        case ValueKind::msRaw:      return { 0, 255 };
        case ValueKind::phase:      return { 0, 1 };
        case ValueKind::outMode:    return { 0, 8 };
        case ValueKind::plusOne:
        case ValueKind::defaultType:
        case ValueKind::modifier:
        case ValueKind::wave:
        case ValueKind::lfoSelect:
        case ValueKind::raw:      break;
    }
    return { 0, 255 };
}

inline std::string formatValue (ValueKind k, int raw)
{
    switch (k)
    {
        case ValueKind::percent:  return std::to_string (raw) + "%";
        case ValueKind::signed99: { const int v = raw - 99; return v > 0 ? "+" + std::to_string (v) : std::to_string (v); }
        case ValueKind::plusOne:  return std::to_string (raw + 1);
        case ValueKind::onOff:    return raw ? "On" : "Off";
        case ValueKind::ms16:     return std::to_string (raw) + " ms";
        case ValueKind::inMode:
        {
            // Read on the unit's display 5/12 (display number = raw + 1).
            static const char* m[] = { "Mono", "Dual Mono1", "Dual Mono2", "Stereo", "Mono/Stereo", "Stereo/Mono", "Quad Mono",
                                       "Stereo/2Mono", "Dual Stereo2" };
            return raw >= 0 && raw < 9 ? std::to_string (raw + 1) + " " + m[raw] : std::to_string (raw + 1);
        }
        case ValueKind::outMode:
        {
            // Read on the unit's display 5/12 (display number = raw + 1); no "Stereo/Mono" here.
            static const char* m[] = { "Mono", "Dual Mono1", "Dual Mono2", "Stereo", "Mono/Stereo", "Quad Mono",
                                       "Stereo/2Mono", "Dual Stereo1", "Dual Stereo2" };
            return raw >= 0 && raw < 9 ? std::to_string (raw + 1) + " " + m[raw] : std::to_string (raw + 1);
        }
        case ValueKind::xoverType: return raw == 0 ? "LP" : raw == 1 ? "HP" : std::to_string (raw);
        case ValueKind::lpfType:   return raw == 0 ? "Pre" : raw == 1 ? "Post" : std::to_string (raw);   // order not verified yet
        case ValueKind::freq:      return raw >= 0 && raw < numFreqs ? freqNames[raw] : std::to_string (raw);
        case ValueKind::gateType:
        {
            static const char* t[] = { "Flat", "Shelf", "Decay Lin", "Decay Log", "Decay Exp", "Decay Sine", "Reverse Lin",
                                       "Reverse Log", "Reverse Exp", "Reverse Sine", "Peak Lin", "Peak Exp" };
            return raw >= 0 && raw < 12 ? t[raw] : std::to_string (raw);
        }
        case ValueKind::reverbType:
        {
            static const char* t[] = { "Studio Room", "Wood Room", "Vocal Plate", "Concert Hall", "Plate", "Chamber", "Cathedral",
                                       "Arena", "Cement Shelter", "Inf. Spring" };
            return raw >= 0 && raw < 10 ? t[raw] : std::to_string (raw);
        }
        case ValueKind::lowPass:   return raw >= 0 && raw + 6 < numFreqs ? freqNames[raw + 6] : std::to_string (raw);   // 0 = 100 Hz
        case ValueKind::gateTime:  return std::to_string ((raw + 1) * 25) + " ms";
        case ValueKind::dB12:      { const int v = raw - 12; return (v > 0 ? "+" : "") + std::to_string (v) + " dB"; }
        case ValueKind::signed50:  { const int v = raw - 50; return (v > 0 ? "+" : "") + std::to_string (v) + "%"; }
        case ValueKind::semitones: { const int v = raw - 24; return (v > 0 ? "+" : "") + std::to_string (v) + " st"; }
        case ValueKind::msRaw:     return std::to_string (raw) + " ms";
        case ValueKind::phase:     return raw == 0 ? "Normal" : raw == 1 ? "Invert" : std::to_string (raw);
        case ValueKind::wave:      { static const char* w[] = { "Sin", "Tri", "SP1", "SP2", "SP3" }; return raw < 5 ? w[raw] : std::to_string (raw); }
        case ValueKind::lfoSelect: return raw == 0 ? "L-1" : raw == 1 ? "L-2" : std::to_string (raw);
        case ValueKind::modifier: return raw == 0xff ? "--" : std::to_string (raw);   // FF = not assigned
        case ValueKind::defaultType: return raw == 0xff ? "Custom" : std::to_string (raw);   // FF after any edit (seen 5/12)
        case ValueKind::raw:      break;
    }
    return std::to_string (raw);
}

// Names of the In Mode and Out Mode parameters (verified on the display 5/12: In Mode 06 = "7 Quad Mono",
// Out Mode 03 = "4 Stereo", 32h = Lvl 50%). Empty when unknown.
// Modifiers block (64 bytes), from the display on 5/12: 8 links of 7 bytes (FF = not assigned; the
// meaning of each byte is not known yet), then LFO page (selected LFO, wave and speed of L-1 and L-2)
// and Dynamic page (LoThrs 0% = 00, HiThrs 100% = 64h, In-Src 1 = 00).
inline std::string modifierParamName (int byteIndex)
{
    static const char* tail[] = { "LFO Select", "L-1 Wave", "L-1 Speed", "L-2 Wave", "L-2 Speed", "Dyn LoThrs", "Dyn HiThrs", "Dyn In-Src" };
    if (byteIndex >= 56 && byteIndex < 64) return tail[byteIndex - 56];
    if (byteIndex >= 0 && byteIndex < 56) return "Link " + std::to_string (byteIndex / 7 + 1) + "." + std::to_string (byteIndex % 7 + 1);
    return "";
}

inline ValueKind modifierKind (int byteIndex)
{
    switch (byteIndex)
    {
        case 56: return ValueKind::lfoSelect;
        case 57: case 59: return ValueKind::wave;
        case 61: case 62: return ValueKind::percent;
        case 63: return ValueKind::plusOne;
        default: return byteIndex < 56 ? ValueKind::modifier : ValueKind::raw;
    }
}

inline const char* ioParamName (int classId, int byteIndex)
{
    if (classId >= 0x07 && classId <= 0x0a) return byteIndex == 0 ? "Input Mode" : "";
    if (classId >= 0x02 && classId <= 0x05) return byteIndex == 0 ? "Out Mode" : byteIndex == 1 ? "Out Level" : "";
    return "";
}

// Where each parameter sits in a module's 24h value block. When the block is longer than the
// parameter list, the Delay Time parameters take two bytes each; otherwise every parameter is one byte.
struct Slot { int offset = -1, width = 1; };
inline std::vector<Slot> layoutOf (const FxType* fx, size_t blockSize)
{
    std::vector<Slot> slots;
    if (fx == nullptr)
    {
        for (size_t i = 0; i < blockSize; ++i) slots.push_back ({ (int) i, 1 });
        return slots;
    }
    int wide = 0;
    for (int i = 0; i < fx->numParams; ++i)
        if (kindOf (fx->params[i].name) == ValueKind::ms16) ++wide;
    const bool useWide = wide > 0 && blockSize == (size_t) (fx->numParams + wide);
    int at = 0;
    for (int i = 0; i < fx->numParams; ++i)
    {
        const int number = fx->params[i].number;
        if ((int) slots.size() <= number) slots.resize ((size_t) number + 1);
        const int w = useWide && kindOf (fx->params[i].name) == ValueKind::ms16 ? 2 : 1;
        slots[(size_t) number] = { at, w };
        at += w;
    }
    return slots;
}

inline ValueKind kindIn (const FxType* fx, int number, size_t blockSize)
{
    if (fx == nullptr) return ValueKind::raw;
    for (int i = 0; i < fx->numParams; ++i)
        if (fx->params[i].number == number)
        {
            auto k = kindOf (fx->params[i].name);
            if (k == ValueKind::gateType && fx->id == 0x0a) k = ValueKind::reverbType;   // "Type" of the plain Reverb
            // A Delay Time that is not two bytes wide in this block is shown raw.
            if (k == ValueKind::ms16 && layoutOf (fx, blockSize)[(size_t) number].width != 2) return ValueKind::raw;
            return k;
        }
    return ValueKind::raw;
}

// Bytes of the block the parameter table accounts for; anything past it is addressed by byte position.
inline int bytesUsed (const FxType* fx, size_t blockSize)
{
    int used = 0;
    for (const auto& s : layoutOf (fx, blockSize)) if (s.offset >= 0) used = s.offset + s.width > used ? s.offset + s.width : used;
    return used;
}

inline int readParam (const FxType* fx, const std::vector<int>& block, int number)
{
    const auto slots = layoutOf (fx, block.size());
    if (number >= (int) slots.size()) return number < (int) block.size() ? block[(size_t) number] : 0;
    if (number < 0 || slots[(size_t) number].offset < 0) return 0;
    const auto s = slots[(size_t) number];
    if (s.offset + s.width > (int) block.size()) return 0;
    return s.width == 2 ? (block[(size_t) s.offset] << 8) | block[(size_t) s.offset + 1] : block[(size_t) s.offset];
}

// Returns false when the parameter has no place in the block.
inline bool writeParam (const FxType* fx, std::vector<int>& block, int number, int value)
{
    const auto slots = layoutOf (fx, block.size());
    if (number >= (int) slots.size() && number < (int) block.size()) { block[(size_t) number] = value & 0xff; return true; }
    if (number < 0 || number >= (int) slots.size() || slots[(size_t) number].offset < 0) return false;
    const auto s = slots[(size_t) number];
    if (s.offset + s.width > (int) block.size()) return false;
    if (s.width == 2) { block[(size_t) s.offset] = (value >> 8) & 0xff; block[(size_t) s.offset + 1] = value & 0xff; }
    else block[(size_t) s.offset] = value & 0xff;
    return true;
}
// Editor grouping: parameters are shown by function instead of by display page.
enum class Group { hidden, mix, delay, reverb, primary, secondary, modulation, tone, dynamics, levels, lfo, modDynamics, input, output, other };

inline const char* groupTitle (Group g)
{
    switch (g)
    {
        case Group::mix:         return "MIX";
        case Group::delay:       return "DELAY";
        case Group::reverb:      return "REVERB";
        case Group::primary:     return "PRIMARY";
        case Group::secondary:   return "SECONDARY";
        case Group::modulation:  return "MODULATION";
        case Group::tone:        return "TONE / FILTER";
        case Group::dynamics:    return "DYNAMICS";
        case Group::levels:      return "LEVELS & PAN";
        case Group::lfo:         return "LFO";
        case Group::modDynamics: return "DYNAMIC SOURCE";
        case Group::input:       return "INPUT";
        case Group::output:      return "OUTPUT";
        case Group::other:       return "OTHER";
        case Group::hidden:      break;
    }
    return "";
}

inline Group groupOf (const char* name)
{
    const std::string n (name);
    auto starts = [&n] (const char* s) { return n.rfind (s, 0) == 0; };
    auto ends = [&n] (const std::string& s) { return n.size() >= s.size() && n.compare (n.size() - s.size(), s.size(), s) == 0; };
    if (n == "On/Off" || n == "FX Type" || n == "FX type" || n == "FXType" || starts ("Default") || nameHas (name, "(ignore)")
        || starts ("Link "))
        return Group::hidden;
    if (n == "Input Mode") return Group::input;
    if (n == "Out Mode" || n == "Out Level") return Group::output;
    if (starts ("LFO") || starts ("L-1") || starts ("L-2")) return Group::lfo;
    if (starts ("Dyn ")) return Group::modDynamics;
    if (starts ("Primary")) return Group::primary;
    if (starts ("Second")) return Group::secondary;
    if (n == "FX Level" || n == "FX level" || n == "Dry Level" || n == "Balance" || starts ("Bal ") || n == "Level") return Group::mix;
    if (starts ("Out") || nameHas (name, " Out") || starts ("Pan") || ends ("Pan") || ends ("Level") || ends ("Lvl") || nameHas (name, "Blend"))
        return Group::levels;
    if (nameHas (name, "Thrsh") || n == "Attack" || n == "Release" || n == "Ratio" || n == "Attn" || n == "Hold") return Group::dynamics;
    if (n == "Density" || n == "Diffusion" || n == "Dispersion" || nameHas (name, "Decay") || nameHas (name, "Size")
        || nameHas (name, "Reflection") || nameHas (name, "Damp") || n == "Reverb Type" || n == "Type" || n == "Room Echo")
        return Group::reverb;
    if (nameHas (name, "Delay") || starts ("Dly") || nameHas (name, "eedBack") || nameHas (name, "eedback") || n == "Time")
        return Group::delay;
    if (nameHas (name, "Speed") || nameHas (name, "Depth") || n == "Waveform" || n == "WvFrm" || n == "Shape Type"
        || nameHas (name, "Acceleration") || nameHas (name, "Doppler") || n == "Spread" || starts ("Width") || starts ("Dtn")
        || starts ("Detn") || starts ("Shft") || n == "Interval" || n == "Key" || n == "Scale" || n == "Mode" || n == "Smooth Pitch")
        return Group::modulation;
    if (starts ("X-Over") || starts ("Freq") || nameHas (name, "LPF") || nameHas (name, "Filter") || nameHas (name, "Low")
        || n == "Gain" || n == "Smear" || nameHas (name, "Shlv") || nameHas (name, "Hz") || starts ("Phase"))
        return Group::tone;
    return Group::other;
}
} // namespace s400
