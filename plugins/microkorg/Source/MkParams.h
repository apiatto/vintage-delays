// The microKORG program parameters the editor shows and automates: where each one lives in the
// 254-byte program and how it travels live (a control change, an NRPN, or only with the whole
// program). Timbre parameters exist twice, for timbre 1 and timbre 2 ("t1_" / "t2_" ids).
#pragma once
#include <cstring>

#include "MkSysex.h"
#include <string>
#include <vector>

namespace mk
{
// How a value goes out live. none = only a full program dump (Current Program Dump, func 40).
enum class Live { none, cc, nrpn };
// How the raw value maps to the 0-127 of the CC / NRPN the microKORG receives.
enum class Map { direct, bands, semitone, onOff, gate, patchSel };
enum class Disp { plain, plus1, center, pan, names, signedByte };

struct ParamDef
{
    const char* id;      // without the t1_/t2_ prefix for timbre parameters
    const char* label;
    bool timbre;         // offset relative to the timbre block
    int offset, shift, bits;   // bits 16 = two bytes, MSB first
    int min, max, def;
    Disp disp;
    const char* const* names;
    Live live;
    int number;          // CC number, or NRPN as (msb << 7) | lsb
    Map map;
    int numBands;        // for Map::bands
    const uint8_t* codes = nullptr;   // raw field values for a list whose codes are not 0..n-1
    bool signedField = false;         // stored as a signed byte
};

static const char* const n_voice[] = { "SINGLE", "LAYER", "VOCODER", nullptr };
static const uint8_t c_voice[] = { 0, 2, 3 };
static const char* const n_offOn[] = { "OFF", "ON", nullptr };
static const char* const n_assign[] = { "MONO", "POLY", "UNISON", nullptr };
static const char* const n_trigger[] = { "SINGLE", "MULTI", nullptr };
static const char* const n_osc1Wave[] = { "SAWTOOTH", "PULSE", "TRIANGLE", "SINE", "VOX WAVE", "DWGS", "NOISE", "AUDIO IN", nullptr };
static const char* const n_osc2Wave[] = { "SAWTOOTH", "SQUARE", "TRIANGLE", nullptr };
static const char* const n_oscMod[] = { "OFF", "RING", "SYNC", "RING SYNC", nullptr };
static const char* const n_filter[] = { "24dB LPF", "12dB LPF", "12dB BPF", "12dB HPF", nullptr };
static const char* const n_lfo1Wave[] = { "SAWTOOTH", "SQUARE", "TRIANGLE", "SAMPLE&HOLD", nullptr };
static const char* const n_lfo2Wave[] = { "SAWTOOTH", "SQUARE+", "SINE", "SAMPLE&HOLD", nullptr };
static const char* const n_keySync[] = { "OFF", "TIMBRE", "VOICE", nullptr };
static const char* const n_lfoNote[] = { "1/1", "3/4", "2/3", "1/2", "3/8", "1/3", "1/4", "3/16", "1/6", "1/8", "3/32", "1/12", "1/16", "1/24", "1/32", nullptr };
static const char* const n_delayNote[] = { "1/32", "1/24", "1/16", "1/12", "3/32", "1/8", "1/6", "3/16", "1/4", "1/3", "3/8", "1/2", "2/3", "3/4", "1/1", nullptr };
static const char* const n_source[] = { "EG 1", "EG 2", "LFO 1", "LFO 2", "VELOCITY", "KBD TRACK", "PITCH BEND", "MOD WHEEL", nullptr };
static const char* const n_dest[] = { "PITCH", "OSC2 PITCH", "OSC1 CTRL1", "NOISE LEVEL", "CUTOFF", "AMP", "PAN", "LFO2 FREQ", nullptr };
static const char* const n_delayType[] = { "STEREO DELAY", "CROSS DELAY", "L/R DELAY", nullptr };
static const char* const n_modType[] = { "CHO/FLG", "ENSEMBLE", "PHASER", nullptr };
static const char* const n_eqHi[] = { "1.00k", "1.25k", "1.50k", "1.75k", "2.00k", "2.25k", "2.50k", "2.75k", "3.00k", "3.25k", "3.50k", "3.75k", "4.00k", "4.25k", "4.50k",
                                      "4.75k", "5.00k", "5.25k", "5.50k", "5.75k", "6.00k", "7.00k", "8.00k", "9.00k", "10.0k", "11.0k", "12.0k", "14.0k", "16.0k", "18.0k", nullptr };
static const char* const n_eqLo[] = { "40", "50", "60", "80", "100", "120", "140", "160", "180", "200", "220", "240", "260", "280", "300",
                                      "320", "340", "360", "380", "400", "420", "440", "460", "480", "500", "600", "700", "800", "900", "1.0k", nullptr };
static const char* const n_arpType[] = { "UP", "DOWN", "ALT 1", "ALT 2", "RANDOM", "TRIGGER", nullptr };
static const char* const n_arpRange[] = { "1 OCTAVE", "2 OCTAVE", "3 OCTAVE", "4 OCTAVE", nullptr };
static const char* const n_arpReso[] = { "1/24", "1/16", "1/12", "1/8", "1/6", "1/4", nullptr };
static const char* const n_arpTarget[] = { "BOTH", "TIMBRE 1", "TIMBRE 2", nullptr };

constexpr int nrpn (int msb, int lsb) { return (msb << 7) | lsb; }

// Program-wide parameters.
static const ParamDef commonDefs[] = {
    { "voice", "Voice Mode", false, 16, 4, 2, 0, 2, 0, Disp::names, n_voice, Live::none, 0, Map::direct, 0, c_voice },
    { "octave", "Octave Shift", false, 37, 0, 8, -3, 3, 0, Disp::plain, nullptr, Live::none, 0, Map::direct, 0, nullptr, true },
    { "arp_on", "Arp On", false, 32, 7, 1, 0, 1, 0, Disp::names, n_offOn, Live::nrpn, nrpn (0, 2), Map::onOff, 0 },
    { "arp_latch", "Arp Latch", false, 32, 6, 1, 0, 1, 0, Disp::names, n_offOn, Live::nrpn, nrpn (0, 4), Map::onOff, 0 },
    { "arp_target", "Arp Target", false, 32, 4, 2, 0, 2, 0, Disp::names, n_arpTarget, Live::none, 0, Map::direct, 0 },
    { "arp_keysync", "Arp Key Sync", false, 32, 0, 1, 0, 1, 1, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "arp_type", "Arp Type", false, 33, 0, 4, 0, 5, 0, Disp::names, n_arpType, Live::nrpn, nrpn (0, 7), Map::bands, 6 },
    { "arp_range", "Arp Range", false, 33, 4, 3, 0, 3, 0, Disp::names, n_arpRange, Live::nrpn, nrpn (0, 3), Map::direct, 0 },
    { "arp_gate", "Arp Gate", false, 34, 0, 8, 0, 100, 75, Disp::plain, nullptr, Live::nrpn, nrpn (0, 10), Map::gate, 0 },
    { "arp_reso", "Arp Resolution", false, 35, 0, 8, 0, 5, 1, Disp::names, n_arpReso, Live::none, 0, Map::direct, 0 },
    { "arp_swing", "Arp Swing", false, 36, 0, 8, -100, 100, 0, Disp::plain, nullptr, Live::none, 0, Map::direct, 0, nullptr, true },
    { "arp_tempo", "Arp Tempo", false, 30, 0, 16, 20, 300, 120, Disp::plain, nullptr, Live::none, 0, Map::direct, 0 },
    { "arp_last", "Arp Last Step", false, 14, 0, 3, 0, 7, 7, Disp::plus1, nullptr, Live::none, 0, Map::direct, 0 },
    { "arp_step1", "Arp Step 1", false, 15, 0, 1, 0, 1, 1, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "arp_step2", "Arp Step 2", false, 15, 1, 1, 0, 1, 1, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "arp_step3", "Arp Step 3", false, 15, 2, 1, 0, 1, 1, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "arp_step4", "Arp Step 4", false, 15, 3, 1, 0, 1, 1, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "arp_step5", "Arp Step 5", false, 15, 4, 1, 0, 1, 1, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "arp_step6", "Arp Step 6", false, 15, 5, 1, 0, 1, 1, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "arp_step7", "Arp Step 7", false, 15, 6, 1, 0, 1, 1, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "arp_step8", "Arp Step 8", false, 15, 7, 1, 0, 1, 1, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "delay_sync", "Delay Tempo Sync", false, 19, 7, 1, 0, 1, 0, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "delay_note", "Delay Sync Note", false, 19, 0, 4, 0, 14, 5, Disp::names, n_delayNote, Live::none, 0, Map::direct, 0 },
    { "delay_time", "Delay Time", false, 20, 0, 8, 0, 127, 40, Disp::plain, nullptr, Live::cc, 13, Map::direct, 0 },
    { "delay_depth", "Delay Depth", false, 21, 0, 8, 0, 127, 0, Disp::plain, nullptr, Live::cc, 94, Map::direct, 0 },
    { "delay_type", "Delay Type", false, 22, 0, 8, 0, 2, 0, Disp::names, n_delayType, Live::none, 0, Map::direct, 0 },
    { "mod_speed", "Mod FX Speed", false, 23, 0, 8, 0, 127, 20, Disp::plain, nullptr, Live::cc, 12, Map::direct, 0 },
    { "mod_depth", "Mod FX Depth", false, 24, 0, 8, 0, 127, 0, Disp::plain, nullptr, Live::cc, 93, Map::direct, 0 },
    { "mod_type", "Mod FX Type", false, 25, 0, 8, 0, 2, 0, Disp::names, n_modType, Live::none, 0, Map::direct, 0 },
    { "eq_hi_freq", "EQ Hi Freq", false, 26, 0, 8, 0, 29, 18, Disp::names, n_eqHi, Live::none, 0, Map::direct, 0 },
    { "eq_hi_gain", "EQ Hi Gain", false, 27, 0, 8, 52, 76, 64, Disp::center, nullptr, Live::none, 0, Map::direct, 0 },
    { "eq_lo_freq", "EQ Lo Freq", false, 28, 0, 8, 0, 29, 15, Disp::names, n_eqLo, Live::none, 0, Map::direct, 0 },
    { "eq_lo_gain", "EQ Lo Gain", false, 29, 0, 8, 52, 76, 64, Disp::center, nullptr, Live::none, 0, Map::direct, 0 },
};

// One timbre (108 bytes from offset 38 or 146).
static const ParamDef timbreDefs[] = {
    { "assign", "Assign", true, 1, 6, 2, 0, 2, 1, Disp::names, n_assign, Live::none, 0, Map::direct, 0 },
    { "eg2_reset", "Amp EG Reset", true, 1, 5, 1, 0, 1, 0, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "eg1_reset", "Filter EG Reset", true, 1, 4, 1, 0, 1, 0, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "trigger", "Trigger", true, 1, 3, 1, 0, 1, 1, Disp::names, n_trigger, Live::none, 0, Map::direct, 0 },
    { "unison_detune", "Unison Detune", true, 2, 0, 8, 0, 99, 10, Disp::plain, nullptr, Live::none, 0, Map::direct, 0 },
    { "tune", "Tune", true, 3, 0, 8, 14, 114, 64, Disp::center, nullptr, Live::none, 0, Map::direct, 0 },
    { "bend", "Bend Range", true, 4, 0, 8, 52, 76, 66, Disp::center, nullptr, Live::none, 0, Map::direct, 0 },
    { "transpose", "Transpose", true, 5, 0, 8, 40, 88, 64, Disp::center, nullptr, Live::none, 0, Map::direct, 0 },
    { "vibrato", "Vibrato Int", true, 6, 0, 8, 1, 127, 64, Disp::center, nullptr, Live::none, 0, Map::direct, 0 },
    { "osc1_wave", "OSC1 Wave", true, 7, 0, 8, 0, 7, 0, Disp::names, n_osc1Wave, Live::cc, 77, Map::bands, 8 },
    { "osc1_ctrl1", "OSC1 Control 1", true, 8, 0, 8, 0, 127, 0, Disp::plain, nullptr, Live::cc, 14, Map::direct, 0 },
    { "osc1_ctrl2", "OSC1 Control 2", true, 9, 0, 8, 0, 127, 0, Disp::plain, nullptr, Live::cc, 15, Map::direct, 0 },
    { "dwgs", "DWGS Wave", true, 10, 0, 8, 0, 63, 0, Disp::plus1, nullptr, Live::none, 0, Map::direct, 0 },
    { "osc_mod", "OSC Mod", true, 12, 4, 2, 0, 3, 0, Disp::names, n_oscMod, Live::cc, 82, Map::bands, 4 },
    { "osc2_wave", "OSC2 Wave", true, 12, 0, 2, 0, 2, 0, Disp::names, n_osc2Wave, Live::cc, 78, Map::bands, 3 },
    { "osc2_semi", "OSC2 Semitone", true, 13, 0, 8, 40, 88, 64, Disp::center, nullptr, Live::cc, 18, Map::semitone, 0 },
    { "osc2_tune", "OSC2 Tune", true, 14, 0, 8, 1, 127, 64, Disp::center, nullptr, Live::cc, 19, Map::direct, 0 },
    { "portamento", "Portamento", true, 15, 0, 7, 0, 127, 0, Disp::plain, nullptr, Live::cc, 5, Map::direct, 0 },
    { "osc1_level", "OSC1 Level", true, 16, 0, 8, 0, 127, 127, Disp::plain, nullptr, Live::cc, 20, Map::direct, 0 },
    { "osc2_level", "OSC2 Level", true, 17, 0, 8, 0, 127, 0, Disp::plain, nullptr, Live::cc, 21, Map::direct, 0 },
    { "noise", "Noise Level", true, 18, 0, 8, 0, 127, 0, Disp::plain, nullptr, Live::cc, 22, Map::direct, 0 },
    { "filter_type", "Filter Type", true, 19, 0, 8, 0, 3, 0, Disp::names, n_filter, Live::cc, 83, Map::bands, 4 },
    { "cutoff", "Cutoff", true, 20, 0, 8, 0, 127, 90, Disp::plain, nullptr, Live::cc, 74, Map::direct, 0 },
    { "resonance", "Resonance", true, 21, 0, 8, 0, 127, 10, Disp::plain, nullptr, Live::cc, 71, Map::direct, 0 },
    { "eg1_int", "Filter EG Int", true, 22, 0, 8, 1, 127, 64, Disp::center, nullptr, Live::cc, 79, Map::direct, 0 },
    { "filter_vel", "Filter Velocity", true, 23, 0, 8, 1, 127, 64, Disp::center, nullptr, Live::none, 0, Map::direct, 0 },
    { "filter_kbd", "Filter Kbd Track", true, 24, 0, 8, 1, 127, 64, Disp::center, nullptr, Live::cc, 85, Map::direct, 0 },
    { "amp_level", "Amp Level", true, 25, 0, 8, 0, 127, 110, Disp::plain, nullptr, Live::cc, 7, Map::direct, 0 },
    { "pan", "Panpot", true, 26, 0, 8, 0, 127, 64, Disp::pan, nullptr, Live::cc, 10, Map::direct, 0 },
    { "distortion", "Distortion", true, 27, 0, 1, 0, 1, 0, Disp::names, n_offOn, Live::cc, 92, Map::onOff, 0 },
    { "amp_vel", "Amp Velocity", true, 28, 0, 8, 1, 127, 64, Disp::center, nullptr, Live::none, 0, Map::direct, 0 },
    { "amp_kbd", "Amp Kbd Track", true, 29, 0, 8, 1, 127, 64, Disp::center, nullptr, Live::none, 0, Map::direct, 0 },
    { "eg1_a", "Filter EG Attack", true, 30, 0, 8, 0, 127, 0, Disp::plain, nullptr, Live::cc, 23, Map::direct, 0 },
    { "eg1_d", "Filter EG Decay", true, 31, 0, 8, 0, 127, 64, Disp::plain, nullptr, Live::cc, 24, Map::direct, 0 },
    { "eg1_s", "Filter EG Sustain", true, 32, 0, 8, 0, 127, 127, Disp::plain, nullptr, Live::cc, 25, Map::direct, 0 },
    { "eg1_r", "Filter EG Release", true, 33, 0, 8, 0, 127, 20, Disp::plain, nullptr, Live::cc, 26, Map::direct, 0 },
    { "eg2_a", "Amp EG Attack", true, 34, 0, 8, 0, 127, 0, Disp::plain, nullptr, Live::cc, 73, Map::direct, 0 },
    { "eg2_d", "Amp EG Decay", true, 35, 0, 8, 0, 127, 64, Disp::plain, nullptr, Live::cc, 75, Map::direct, 0 },
    { "eg2_s", "Amp EG Sustain", true, 36, 0, 8, 0, 127, 127, Disp::plain, nullptr, Live::cc, 70, Map::direct, 0 },
    { "eg2_r", "Amp EG Release", true, 37, 0, 8, 0, 127, 20, Disp::plain, nullptr, Live::cc, 72, Map::direct, 0 },
    { "lfo1_keysync", "LFO1 Key Sync", true, 38, 4, 2, 0, 2, 0, Disp::names, n_keySync, Live::none, 0, Map::direct, 0 },
    { "lfo1_wave", "LFO1 Wave", true, 38, 0, 2, 0, 3, 2, Disp::names, n_lfo1Wave, Live::cc, 87, Map::bands, 4 },
    { "lfo1_freq", "LFO1 Frequency", true, 39, 0, 8, 0, 127, 40, Disp::plain, nullptr, Live::cc, 27, Map::direct, 0 },
    { "lfo1_sync", "LFO1 Tempo Sync", true, 40, 7, 1, 0, 1, 0, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "lfo1_note", "LFO1 Sync Note", true, 40, 0, 4, 0, 14, 9, Disp::names, n_lfoNote, Live::none, 0, Map::direct, 0 },
    { "lfo2_keysync", "LFO2 Key Sync", true, 41, 4, 2, 0, 2, 0, Disp::names, n_keySync, Live::none, 0, Map::direct, 0 },
    { "lfo2_wave", "LFO2 Wave", true, 41, 0, 2, 0, 3, 2, Disp::names, n_lfo2Wave, Live::cc, 88, Map::bands, 4 },
    { "lfo2_freq", "LFO2 Frequency", true, 42, 0, 8, 0, 127, 50, Disp::plain, nullptr, Live::cc, 76, Map::direct, 0 },
    { "lfo2_sync", "LFO2 Tempo Sync", true, 43, 7, 1, 0, 1, 0, Disp::names, n_offOn, Live::none, 0, Map::direct, 0 },
    { "lfo2_note", "LFO2 Sync Note", true, 43, 0, 4, 0, 14, 9, Disp::names, n_lfoNote, Live::none, 0, Map::direct, 0 },
    { "p1_src", "Patch1 Source", true, 44, 0, 3, 0, 7, 2, Disp::names, n_source, Live::nrpn, nrpn (4, 0), Map::patchSel, 0 },
    { "p1_dst", "Patch1 Dest", true, 44, 4, 3, 0, 7, 4, Disp::names, n_dest, Live::nrpn, nrpn (4, 8), Map::patchSel, 0 },
    { "p1_int", "Patch1 Intensity", true, 45, 0, 8, 1, 127, 64, Disp::center, nullptr, Live::cc, 28, Map::direct, 0 },
    { "p2_src", "Patch2 Source", true, 46, 0, 3, 0, 7, 3, Disp::names, n_source, Live::nrpn, nrpn (4, 1), Map::patchSel, 0 },
    { "p2_dst", "Patch2 Dest", true, 46, 4, 3, 0, 7, 0, Disp::names, n_dest, Live::nrpn, nrpn (4, 9), Map::patchSel, 0 },
    { "p2_int", "Patch2 Intensity", true, 47, 0, 8, 1, 127, 64, Disp::center, nullptr, Live::cc, 29, Map::direct, 0 },
    { "p3_src", "Patch3 Source", true, 48, 0, 3, 0, 7, 0, Disp::names, n_source, Live::nrpn, nrpn (4, 2), Map::patchSel, 0 },
    { "p3_dst", "Patch3 Dest", true, 48, 4, 3, 0, 7, 2, Disp::names, n_dest, Live::nrpn, nrpn (4, 10), Map::patchSel, 0 },
    { "p3_int", "Patch3 Intensity", true, 49, 0, 8, 1, 127, 64, Disp::center, nullptr, Live::cc, 30, Map::direct, 0 },
    { "p4_src", "Patch4 Source", true, 50, 0, 3, 0, 7, 7, Disp::names, n_source, Live::nrpn, nrpn (4, 3), Map::patchSel, 0 },
    { "p4_dst", "Patch4 Dest", true, 50, 4, 3, 0, 7, 7, Disp::names, n_dest, Live::nrpn, nrpn (4, 11), Map::patchSel, 0 },
    { "p4_int", "Patch4 Intensity", true, 51, 0, 8, 1, 127, 64, Disp::center, nullptr, Live::cc, 31, Map::direct, 0 },
};

constexpr int numCommon = (int) (sizeof (commonDefs) / sizeof (commonDefs[0]));
constexpr int numTimbre = (int) (sizeof (timbreDefs) / sizeof (timbreDefs[0]));
constexpr int numParams = numCommon + 2 * numTimbre;

// Parameter index -> definition and timbre (-1 = common).
struct Param { const ParamDef* def; int timbre; std::string id, label; };

inline const std::vector<Param>& params()
{
    static const std::vector<Param> list = []
    {
        std::vector<Param> v;
        for (const auto& d : commonDefs)
            v.push_back ({ &d, -1, d.id, d.label });
        for (int t = 0; t < 2; ++t)
            for (const auto& d : timbreDefs)
                v.push_back ({ &d, t, std::string ("t") + (char) ('1' + t) + "_" + d.id, std::string ("T") + (char) ('1' + t) + " " + d.label });
        return v;
    }();
    return list;
}

inline int numNames (const char* const* n) { int k = 0; while (n != nullptr && n[k] != nullptr) ++k; return k; }

inline int byteOffset (const Param& p) { return p.def->offset + (p.timbre < 0 ? 0 : p.timbre == 0 ? timbre1Offset : timbre2Offset); }

// Value of a parameter in a program (in the parameter's own range).
inline int read (const Program& prog, const Param& p)
{
    const auto& d = *p.def;
    const int o = byteOffset (p);
    int raw;
    if (d.bits == 16)
        raw = (prog[(size_t) o] << 8) | prog[(size_t) o + 1];
    else if (d.bits == 8)
        raw = d.signedField ? (int) (int8_t) prog[(size_t) o] : prog[(size_t) o];
    else
        raw = (prog[(size_t) o] >> d.shift) & ((1 << d.bits) - 1);
    if (d.codes != nullptr)
    {
        for (int k = 0; k <= d.max; ++k)
            if (d.codes[k] == raw)
                return k;
        return d.def;
    }
    if (raw < d.min || raw > d.max)
        return raw < d.min ? d.min : d.max;
    return raw;
}

inline void write (Program& prog, const Param& p, int v)
{
    const auto& d = *p.def;
    v = v < d.min ? d.min : v > d.max ? d.max : v;
    const int o = byteOffset (p);
    const int raw = d.codes != nullptr ? d.codes[v] : v;
    if (d.bits == 16)
    {
        prog[(size_t) o] = (uint8_t) ((raw >> 8) & 0xff);
        prog[(size_t) o + 1] = (uint8_t) (raw & 0xff);
    }
    else if (d.bits == 8)
        prog[(size_t) o] = (uint8_t) (raw & 0xff);
    else
    {
        const int mask = ((1 << d.bits) - 1) << d.shift;
        prog[(size_t) o] = (uint8_t) ((prog[(size_t) o] & ~mask) | ((raw << d.shift) & mask));
    }
}

// The 0-127 value the microKORG receives for a parameter value.
inline int liveValue (const ParamDef& d, int v)
{
    switch (d.map)
    {
        case Map::direct:   return v < 0 ? 0 : v > 127 ? 127 : v;
        case Map::bands:    return d.numBands <= 1 ? 0 : (v * 128 + 64) / d.numBands;   // the middle of band v
        case Map::semitone: { const int s = v - 64; return 64 + (s * 63) / 24; }        // -24 -> 1, +24 -> 127
        case Map::onOff:    return v ? 127 : 0;
        case Map::gate:     return (v * 127 + 50) / 100;
        case Map::patchSel: return v * 16 + 8;
    }
    return 0;
}

// The parameter value for a 0-127 the microKORG sends (its knobs, or our own CC echoed back).
inline int fromLive (const ParamDef& d, int cc)
{
    switch (d.map)
    {
        case Map::direct:   return cc < d.min ? d.min : cc > d.max ? d.max : cc;
        case Map::bands:    { const int v = cc * d.numBands / 128; return v > d.max ? d.max : v; }
        case Map::semitone: { const int s = ((cc - 64) * 24 + (cc >= 64 ? 31 : -31)) / 63; return 64 + (s < -24 ? -24 : s > 24 ? 24 : s); }
        case Map::onOff:    return cc >= 64 ? 1 : 0;
        case Map::gate:     return (cc * 100 + 63) / 127;
        case Map::patchSel: return cc / 16;
    }
    return d.def;
}

inline std::string text (const ParamDef& d, int v)
{
    switch (d.disp)
    {
        case Disp::plus1: return std::to_string (v + 1);
        case Disp::center: { const int c = v - 64; return c > 0 ? "+" + std::to_string (c) : std::to_string (c); }
        case Disp::pan: { const int c = v - 64; return c == 0 ? "C" : c < 0 ? "L" + std::to_string (c < -63 ? 63 : -c) : "R" + std::to_string (c); }
        case Disp::names: return (v >= 0 && v < numNames (d.names)) ? d.names[v] : std::to_string (v);
        case Disp::signedByte:
        case Disp::plain: return std::to_string (v);
    }
    return std::to_string (v);
}
} // namespace mk

namespace mk
{
// Index in the Global's knob CC map (bytes 18-59, MIDI implementation table 6 / T-9) of a
// parameter (its id without the t1_/t2_ prefix), or -1.
inline int ccMapSlot (const char* defId)
{
    static const char* const ids[] = { "portamento", "osc1_wave", "osc1_ctrl1", "osc1_ctrl2", "osc2_wave", "osc_mod", "osc2_semi",
        "osc2_tune", "osc1_level", "osc2_level", "noise", "filter_type", "cutoff", "resonance", "eg1_int", "filter_kbd", "amp_level",
        "pan", "eg2_gate_sw", "distortion", "eg1_a", "eg1_d", "eg1_s", "eg1_r", "eg2_a", "eg2_d", "eg2_s", "eg2_r", "lfo1_wave",
        "lfo1_freq", "lfo2_wave", "lfo2_freq", "p1_int", "p2_int", "p3_int", "p4_int", "seq_sw", "mod_speed", "mod_depth",
        "delay_time", "delay_depth" };
    for (int i = 0; i < (int) (sizeof (ids) / sizeof (ids[0])); ++i)
        if (std::strcmp (ids[i], defId) == 0)
            return i;
    return -1;
}
constexpr int ccMapSize = 41;
// Labels of the CC map slots, for the GLOBAL page.
inline const char* ccMapLabel (int i)
{
    static const char* const l[] = { "Portamento", "OSC1 Wave", "OSC1 Control 1", "OSC1 Control 2", "OSC2 Wave", "OSC2 OSC Mod",
        "OSC2 Semitone", "OSC2 Tune", "Mixer OSC1 Level", "Mixer OSC2 Level", "Mixer Noise Level", "Filter Type", "Filter Cutoff",
        "Filter Resonance", "Filter EG Intensity", "Filter Kbd Track", "Amp Level", "Amp Panpot", "Amp EG2/Gate", "Amp Distortion",
        "Filter EG Attack", "Filter EG Decay", "Filter EG Sustain", "Filter EG Release", "Amp EG Attack", "Amp EG Decay",
        "Amp EG Sustain", "Amp EG Release", "LFO1 Wave", "LFO1 Frequency", "LFO2 Wave", "LFO2 Frequency", "Patch1 Intensity",
        "Patch2 Intensity", "Patch3 Intensity", "Patch4 Intensity", "(MS2000 Seq)", "Mod FX Speed", "Mod FX Depth", "Delay Time",
        "Delay Depth" };
    return i >= 0 && i < ccMapSize ? l[i] : "";
}
// Global block (200 bytes) fields, MIDI implementation table 6.
namespace global
{
constexpr int masterTune = 0, transpose = 1, position = 2, velValue = 3, velCurve = 4, localProtect = 5, clock = 8, midiCh = 9,
              syncCc = 10, timbreCc = 11, midi1 = 14, midi2 = 15, sysexFilter = 16, filters = 17, ccMap = 18;
inline int sbyte (uint8_t b) { return (int) (int8_t) b; }
}
} // namespace mk

