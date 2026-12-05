// Generated from the DigiTech "Studio Quad & 400 SysEx" PDF (1996), pages 12-19.
// Effect IDs as reported by procedure 26h; parameter numbers as used by 17h/18h.
// Known PDF typos: St. Quad Delay lists 11h twice (the second is OutRB = 12h, fixed here);
// Flange/Dly lists 09h twice (Flange Feedback and WvFrm): kept as printed, to be checked on the unit.
#pragma once
#include <cstdint>

namespace s400
{
struct FxParam { uint8_t number; uint8_t page; const char* name; };
struct FxType { uint8_t id; const char* name; const FxParam* params; int numParams; };

inline constexpr FxParam fxp0[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default Type" }, { 0x03, 2, "Level" }, { 0x04, 2, "Phase" }, { 0x05, 3, "80Hz" }, { 0x06, 3, "160Hz" }, { 0x07, 3, "315Hz" }, { 0x08, 3, "630Hz" }, { 0x09, 4, "1.25kHz" }, { 0x0a, 4, "2.5kHz" }, { 0x0b, 4, "5.0kHz" }, { 0x0c, 4, "10.0kHz" } };
inline constexpr FxParam fxp1[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default Type" }, { 0x03, 2, "Level" }, { 0x04, 2, "Phase" }, { 0x05, 3, "25Hz" }, { 0x06, 3, "40Hz" }, { 0x07, 3, "63Hz" }, { 0x08, 3, "100Hz" }, { 0x09, 4, "160Hz" }, { 0x0a, 4, "250Hz" }, { 0x0b, 4, "400Hz" }, { 0x0c, 4, "630Hz" }, { 0x0d, 5, "1kHz" }, { 0x0e, 5, "1.6kHz" }, { 0x0f, 5, "2.5kHz" }, { 0x10, 5, "4.0kHz" }, { 0x11, 6, "6.3kHz" }, { 0x12, 6, "10.0kHz" }, { 0x13, 6, "16.0kHz" } };
inline constexpr FxParam fxp2[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default Type" }, { 0x03, 2, "Level" }, { 0x04, 2, "Phase" }, { 0x05, 3, "20Hz" }, { 0x06, 3, "25Hz" }, { 0x07, 3, "31.5Hz" }, { 0x08, 3, "40Hz" }, { 0x09, 4, "50Hz" }, { 0x0a, 4, "63Hz" }, { 0x0b, 4, "80Hz" }, { 0x0c, 4, "100Hz" }, { 0x0d, 5, "125Hz" }, { 0x0e, 5, "160Hz" }, { 0x0f, 5, "200Hz" }, { 0x10, 5, "250Hz" }, { 0x11, 6, "315Hz" }, { 0x12, 6, "400Hz" }, { 0x13, 6, "500Hz" }, { 0x14, 6, "630Hz" }, { 0x15, 7, "800Hz" }, { 0x16, 7, "1.0kHz" }, { 0x17, 7, "1.25kHz" }, { 0x18, 7, "1.6kHz" }, { 0x19, 8, "2.0kHz" }, { 0x1a, 8, "2.5kHz" }, { 0x1b, 8, "3.15kHz" }, { 0x1c, 8, "4.0kHz" }, { 0x1d, 9, "5.0kHz" }, { 0x1e, 9, "6.3kHz" }, { 0x1f, 9, "8.0kHz" }, { 0x20, 9, "10.0kHz" }, { 0x21, 9, "12.5kHz" }, { 0x22, 9, "16.0kHz" }, { 0x23, 9, "18.0kHz" } };
inline constexpr FxParam fxp3[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "Level" }, { 0x04, 2, "Phase L" }, { 0x05, 2, "Phase R" }, { 0x06, 3, "80Hz" }, { 0x07, 3, "160Hz" }, { 0x08, 3, "315Hz" }, { 0x09, 3, "630Hz" }, { 0x0a, 4, "1.25kHz" }, { 0x0b, 4, "2.5kHz" }, { 0x0c, 4, "5.0kHz" }, { 0x0d, 4, "10.0kHz" } };
inline constexpr FxParam fxp4[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default Type" }, { 0x03, 2, "Level" }, { 0x04, 2, "PhaseL" }, { 0x05, 2, "PhaseR" }, { 0x06, 3, "25Hz" }, { 0x07, 3, "40Hz" }, { 0x08, 3, "63Hz" }, { 0x09, 3, "100Hz" }, { 0x0a, 4, "160Hz" }, { 0x0b, 4, "250Hz" }, { 0x0c, 4, "400Hz" }, { 0x0d, 4, "630Hz" }, { 0x0e, 5, "1kHz" }, { 0x0f, 5, "1.6kHz" }, { 0x10, 5, "2.5kHz" }, { 0x11, 5, "4.0kHz" }, { 0x12, 6, "6.3kHz" }, { 0x13, 6, "10.0kHz" }, { 0x14, 6, "16.0kHz" } };
inline constexpr FxParam fxp5[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "Level" }, { 0x04, 2, "PhaseL" }, { 0x05, 2, "PhaseR" }, { 0x06, 3, "Band1 Freq" }, { 0x07, 3, "Width Level" }, { 0x08, 4, "Band2 Level" }, { 0x09, 4, "Width Level" }, { 0x0a, 5, "Band3 Freq" }, { 0x0b, 5, "Width Level" } };
inline constexpr FxParam fxp6[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "Level" }, { 0x04, 2, "Phase Inv" }, { 0x05, 3, "LoShlv Freq" }, { 0x06, 3, "Level" }, { 0x07, 4, "Band1 Freq" }, { 0x08, 4, "Width Level" }, { 0x09, 5, "Band2 Freq" }, { 0x0a, 5, "Width Level" }, { 0x0b, 6, "Band3 Freq" }, { 0x0c, 6, "Width Level" }, { 0x0d, 7, "Band4Freq" }, { 0x0e, 7, "Width Level" }, { 0x0f, 8, "HiShlv Freq" }, { 0x10, 8, "Level" } };
inline constexpr FxParam fxp7[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "Level" }, { 0x04, 2, "Phase L" }, { 0x05, 2, "Phase R" }, { 0x06, 3, "Loshlv Freq" }, { 0x07, 3, "Level" }, { 0x08, 4, "Band1 Freq" }, { 0x09, 4, "Width" }, { 0x0a, 4, "Level" }, { 0x0b, 5, "Band 2 Freq" }, { 0x0c, 5, "Width" }, { 0x0d, 5, "Level" }, { 0x0e, 6, "Band3 Freq" }, { 0x0f, 6, "Width" }, { 0x10, 6, "Level" }, { 0x11, 7, "Band4 Freq" }, { 0x12, 7, "Width" }, { 0x13, 7, "Level" }, { 0x14, 8, "HiShlv Freq" }, { 0x15, 8, "Level" } };
inline constexpr FxParam fxp8[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Speed" }, { 0x07, 3, "Depth" }, { 0x08, 3, "Waveform" }, { 0x09, 4, "DlyA" }, { 0x0a, 4, "DlyB" }, { 0x0b, 5, "OutA" }, { 0x0c, 5, "PanA" }, { 0x0d, 5, "OutB" }, { 0x0e, 5, "PanB" } };
inline constexpr FxParam fxp9[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Speed" }, { 0x07, 3, "Depth" }, { 0x08, 3, "Waveform" }, { 0x09, 4, "DlyA" }, { 0x0a, 4, "DlyB" }, { 0x0b, 4, "DlyC" }, { 0x0c, 4, "DlyD" }, { 0x0d, 5, "OutA" }, { 0x0e, 5, "PanA" }, { 0x0f, 5, "OutB" }, { 0x10, 5, "PanB" }, { 0x11, 6, "OutC" }, { 0x12, 6, "PanC" }, { 0x13, 6, "OutD" }, { 0x14, 6, "PanD" } };
inline constexpr FxParam fxp10[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Speed" }, { 0x07, 3, "Depth1" }, { 0x08, 3, "Depth2" }, { 0x09, 4, "Speed" }, { 0x0a, 4, "Depth" }, { 0x0b, 5, "DlyA" }, { 0x0c, 5, "DlyB" }, { 0x0d, 5, "DlyC" }, { 0x0e, 5, "DlyD" }, { 0x0f, 6, "DlyE" }, { 0x10, 6, "DlyF" }, { 0x11, 6, "DlyG" }, { 0x12, 6, "DlyH" }, { 0x13, 7, "Spread" } };
inline constexpr FxParam fxp11[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Speed" }, { 0x07, 3, "Depth" }, { 0x08, 3, "Waveform" }, { 0x09, 4, "DlyA" }, { 0x0a, 4, "DlyB" }, { 0x0b, 5, "OutL" }, { 0x0c, 5, "OutR" } };
inline constexpr FxParam fxp12[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Speed" }, { 0x07, 3, "Depth" }, { 0x08, 3, "Feedback" }, { 0x09, 3, "Waveform" }, { 0x0a, 4, "DlyA" }, { 0x0b, 4, "DlyB" }, { 0x0c, 5, "OutA" }, { 0x0d, 5, "PanA" }, { 0x0e, 5, "OutB" }, { 0x0f, 5, "PanB" } };
inline constexpr FxParam fxp13[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Speed" }, { 0x07, 3, "Depth" }, { 0x08, 3, "Feedback" }, { 0x09, 3, "Waveform" }, { 0x0a, 4, "Delay" }, { 0x0b, 5, "OutL" }, { 0x0c, 5, "OutR" } };
inline constexpr FxParam fxp14[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Speed" }, { 0x07, 3, "Depth" }, { 0x08, 3, "Feedback" }, { 0x09, 3, "Waveform" }, { 0x0a, 4, "OutA" }, { 0x0b, 4, "PanA" }, { 0x0c, 4, "OutB" }, { 0x0d, 4, "PanB" } };
inline constexpr FxParam fxp15[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Speed" }, { 0x07, 3, "Depth" }, { 0x08, 3, "Feedback" }, { 0x09, 3, "Waveform" }, { 0x0a, 4, "OutL" }, { 0x0b, 4, "OutR" } };
inline constexpr FxParam fxp16[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Mode" }, { 0x07, 3, "Spread" }, { 0x08, 3, "Horn Lvl" }, { 0x09, 3, "Rotor Lvl" }, { 0x0a, 4, "Dummy (ignore)" }, { 0x0b, 4, "Horn Slow Speed" }, { 0x0c, 4, "Horn Slow Depth" }, { 0x0d, 4, "Horn Slow Doppler" }, { 0x0e, 5, "Dummy (ignore)" }, { 0x0f, 5, "Horn Fast Speed" }, { 0x10, 5, "Horn Fast Depth" }, { 0x11, 5, "Horn Fast Doppler" }, { 0x12, 6, "Dummy (ignore)" }, { 0x13, 6, "Rotor Slow Speed" }, { 0x14, 6, "Roto Slow Depth" }, { 0x15, 7, "Dummy (ignore)" }, { 0x16, 7, "Rotor Fast Speed" }, { 0x17, 7, "Roto Fast Depth" }, { 0x18, 8, "X-Over" }, { 0x19, 8, "Horn Acceleration" }, { 0x1a, 8, "Rotor Acceleration" } };
inline constexpr FxParam fxp17[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "Level" }, { 0x04, 2, "Speed" }, { 0x05, 2, "Depth" }, { 0x06, 2, "Waveform" } };
inline constexpr FxParam fxp18[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FXType" }, { 0x02, 1, "Default" }, { 0x03, 2, "Level" }, { 0x04, 2, "Speed" }, { 0x05, 2, "Depth" }, { 0x06, 2, "Waveform" } };
inline constexpr FxParam fxp19[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "DtnA" }, { 0x07, 3, "DtnB" }, { 0x08, 3, "DlyA" }, { 0x09, 3, "DlyB" }, { 0x0a, 4, "OutA" }, { 0x0b, 4, "PanA" }, { 0x0c, 4, "OutB" }, { 0x0d, 4, "PanB" } };
inline constexpr FxParam fxp20[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "DetnA" }, { 0x07, 3, "DetnB" }, { 0x08, 3, "DetnC" }, { 0x09, 3, "DetnD" }, { 0x0a, 4, "DlyA" }, { 0x0b, 4, "DlyB" }, { 0x0c, 4, "DlyC" }, { 0x0d, 4, "DlyD" }, { 0x0e, 5, "OutA" }, { 0x0f, 5, "PanA" }, { 0x10, 5, "OutB" }, { 0x11, 5, "PanB" }, { 0x12, 6, "OutC" }, { 0x13, 6, "PanC" }, { 0x14, 6, "OutD" }, { 0x15, 6, "PanD" } };
inline constexpr FxParam fxp21[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "DetnA" }, { 0x07, 3, "DetnB" }, { 0x08, 3, "DetnC" }, { 0x09, 3, "DetnD" }, { 0x0a, 4, "DetnE" }, { 0x0b, 4, "DetnF" }, { 0x0c, 4, "DetnG" }, { 0x0d, 4, "DetnH" }, { 0x0e, 5, "DlyA" }, { 0x0f, 5, "DlyB" }, { 0x10, 5, "DlyC" }, { 0x11, 5, "DlyD" }, { 0x12, 6, "DlyE" }, { 0x13, 6, "DlyF" }, { 0x14, 6, "DlyG" }, { 0x15, 6, "DlyH" }, { 0x16, 7, "Spread" } };
inline constexpr FxParam fxp22[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX type" }, { 0x02, 1, "Default" }, { 0x03, 3, "FX Level" }, { 0x04, 3, "Dry Level" }, { 0x05, 3, "Balance" }, { 0x06, 4, "DetnA" }, { 0x07, 4, "DetnB" }, { 0x08, 4, "DlyA" }, { 0x09, 4, "DlyB" }, { 0x0a, 5, "OutLA" }, { 0x0b, 5, "OutLB" }, { 0x0c, 5, "OutRA" }, { 0x0d, 5, "OutRB" } };
inline constexpr FxParam fxp23[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Shft" }, { 0x07, 3, "Dtn" }, { 0x08, 3, "OutB" }, { 0x09, 3, "PanB" } };
inline constexpr FxParam fxp24[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "ShftA" }, { 0x07, 3, "DtnA" }, { 0x08, 3, "ShftB" }, { 0x09, 3, "DtnB" }, { 0x0a, 4, "OutA" }, { 0x0b, 4, "PanA" }, { 0x0c, 4, "OutB" }, { 0x0d, 4, "PanB" } };
inline constexpr FxParam fxp25[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "ShftA" }, { 0x07, 3, "DtnA" }, { 0x08, 3, "ShftB" }, { 0x09, 3, "DtnB" }, { 0x0a, 4, "ShftC" }, { 0x0b, 4, "DtnC" }, { 0x0c, 4, "ShftD" }, { 0x0d, 4, "DtnD" }, { 0x0e, 5, "Out A" }, { 0x0f, 5, "PanA" }, { 0x10, 5, "OutB" }, { 0x11, 5, "PanB" }, { 0x12, 6, "OutC" }, { 0x13, 6, "PanC" }, { 0x14, 6, "OutD" }, { 0x15, 6, "PanD" } };
inline constexpr FxParam fxp26[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "ShftA" }, { 0x07, 3, "DetnA" }, { 0x08, 3, "ShftB" }, { 0x09, 3, "DtnB" }, { 0x0a, 4, "ShftC" }, { 0x0b, 4, "DetnC" }, { 0x0c, 4, "ShftD" }, { 0x0d, 4, "DetnD" }, { 0x0e, 5, "ShftE" }, { 0x0f, 5, "DetnE" }, { 0x10, 5, "ShftF" }, { 0x11, 5, "DetnF" }, { 0x12, 6, "ShftG" }, { 0x13, 6, "DetnG" }, { 0x14, 6, "ShftH" }, { 0x15, 6, "DetnH" }, { 0x16, 7, "OutA" }, { 0x17, 7, "OutB" }, { 0x18, 7, "OutC" }, { 0x19, 7, "OutD" }, { 0x1a, 8, "OutE" }, { 0x1b, 8, "OutF" }, { 0x1c, 8, "OutG" }, { 0x1d, 8, "OutH" }, { 0x1e, 9, "Spread" } };
inline constexpr FxParam fxp27[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Shft" }, { 0x07, 3, "Dtn" }, { 0x08, 3, "OutL" }, { 0x09, 3, "OutR" } };
inline constexpr FxParam fxp28[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "ShftA" }, { 0x07, 3, "DtnA" }, { 0x08, 3, "ShftB" }, { 0x09, 3, "DtnB" }, { 0x0a, 4, "OutLA" }, { 0x0b, 4, "OutLB" }, { 0x0c, 4, "OutRA" }, { 0x0d, 4, "OutRB" } };
inline constexpr FxParam fxp29[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Key" }, { 0x07, 3, "Scale" }, { 0x08, 4, "Interval" }, { 0x09, 5, "Level" }, { 0x0a, 5, "Pan" } };
inline constexpr FxParam fxp30[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Delay Time" }, { 0x07, 3, "FeedBack" }, { 0x08, 3, "Tapit (ignore)" }, { 0x09, 4, "Out" }, { 0x0a, 4, "Pan" } };
inline constexpr FxParam fxp31[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Delay Time" }, { 0x07, 3, "FeedBack" }, { 0x08, 3, "Tapit (ignore)" }, { 0x09, 4, "DlyA" }, { 0x0a, 4, "DlyB" }, { 0x0b, 5, "OutA" }, { 0x0c, 5, "PanA" }, { 0x0d, 5, "OutB" }, { 0x0e, 5, "PanB" } };
inline constexpr FxParam fxp32[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Delay Time" }, { 0x07, 3, "FeedBack" }, { 0x08, 3, "Tapit (ignore)" }, { 0x09, 4, "DlyA" }, { 0x0a, 4, "DlyB" }, { 0x0b, 4, "DlyC" }, { 0x0c, 4, "DlyD" }, { 0x0d, 5, "OutA" }, { 0x0e, 5, "PanA" }, { 0x0f, 5, "OutB" }, { 0x10, 5, "PanB" }, { 0x11, 6, "OutC" }, { 0x12, 6, "PanC" }, { 0x13, 6, "OutD" }, { 0x14, 6, "PanD" } };
inline constexpr FxParam fxp33[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Delay Time" }, { 0x07, 3, "FeedBack" }, { 0x08, 3, "Tapit (ignore)" }, { 0x09, 4, "OutL" }, { 0x0a, 4, "OutR" } };
inline constexpr FxParam fxp34[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Delay Time" }, { 0x07, 3, "FeedBack" }, { 0x08, 3, "Tapit (ignore)" }, { 0x09, 4, "DlyA" }, { 0x0a, 4, "DlyB" }, { 0x0b, 5, "OutLA" }, { 0x0c, 5, "OutLB" }, { 0x0d, 5, "OutRA" }, { 0x0e, 5, "OutRB" } };
inline constexpr FxParam fxp35[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Delay Time" }, { 0x07, 3, "FeedBack" }, { 0x08, 3, "Tapit (ignore)" }, { 0x09, 4, "DlyA" }, { 0x0a, 4, "DlyB" }, { 0x0b, 4, "DlyC" }, { 0x0c, 4, "DlyD" }, { 0x0d, 5, "OutLA" }, { 0x0e, 5, "OutLB" }, { 0x0f, 5, "OutLC" }, { 0x10, 5, "OutLD" }, { 0x11, 6, "OutRA" }, { 0x12, 6, "OutRB" }, { 0x13, 6, "OutRC" }, { 0x14, 6, "OutRD" } };
inline constexpr FxParam fxp36[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Delay Time" }, { 0x07, 3, "FeedBack" }, { 0x08, 3, "TapIt (ignore)" }, { 0x09, 4, "Smear" }, { 0x0a, 4, "LPF Type" }, { 0x0b, 4, "Freq" }, { 0x0c, 4, "Gain" }, { 0x0d, 5, "Out" }, { 0x0e, 5, "Pan" } };
inline constexpr FxParam fxp37[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Delay Time" }, { 0x07, 3, "FeedBack" }, { 0x08, 3, "TapIt (ignore)" }, { 0x09, 4, "Smear" }, { 0x0a, 4, "LPF Type" }, { 0x0b, 4, "Freq" }, { 0x0c, 4, "Gain" }, { 0x0d, 5, "OutL" }, { 0x0e, 5, "OutR" } };
inline constexpr FxParam fxp38[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Route" }, { 0x07, 4, "Speed" }, { 0x08, 4, "Depth" }, { 0x09, 5, "WvFrm" }, { 0x0a, 5, "Chorus Delay" }, { 0x0b, 6, "Delay Time" }, { 0x0c, 6, "Delay Feedback" }, { 0x0d, 6, "Tapit (ignore)" }, { 0x0e, 7, "Chorus Level" }, { 0x0f, 7, "Chorus Pan" }, { 0x10, 7, "Delay Level" }, { 0x11, 7, "Delay Pan" } };
inline constexpr FxParam fxp39[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Route" }, { 0x07, 4, "Speed" }, { 0x08, 4, "Depth" }, { 0x09, 4, "Flange Feedback" }, { 0x09, 5, "WvFrm" }, { 0x0a, 5, "Flange Delay" }, { 0x0b, 6, "Delay Time" }, { 0x0c, 6, "Delay Feedback" }, { 0x0d, 6, "Tapit (ignore)" }, { 0x0e, 7, "Flange Level" }, { 0x0f, 7, "Flange Pan" }, { 0x10, 7, "Delay Level" }, { 0x11, 7, "Delay Pan" }, { 0x12, 7, "Balance" } };
inline constexpr FxParam fxp40[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Delay" }, { 0x07, 3, "Filter Type" }, { 0x08, 3, "Frequency" }, { 0x09, 4, "OutL" }, { 0x0a, 4, "OutR" } };
inline constexpr FxParam fxp41[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Type" }, { 0x07, 3, "Decay" }, { 0x08, 4, "Density" }, { 0x09, 4, "Diffusion" }, { 0x0a, 5, "OutL" }, { 0x0b, 5, "OutR" } };
inline constexpr FxParam fxp42[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Density" }, { 0x07, 3, "Diffusion" }, { 0x08, 3, "Dispersion" }, { 0x09, 4, "X-Over Type" }, { 0x0a, 4, "Frequency" }, { 0x0b, 5, "Primary X-Over" }, { 0x0c, 5, "Secondary X-Over" }, { 0x0d, 6, "Primary Damp" }, { 0x0e, 6, "Secondary Damp" }, { 0x0f, 7, "Primary Decay" }, { 0x10, 7, "Primary Size" }, { 0x11, 7, "Primary Reflection" }, { 0x12, 8, "Secondary Decay" }, { 0x13, 8, "Secondary Size" }, { 0x14, 8, "Second Reflection" }, { 0x15, 9, "Primary OutL" }, { 0x16, 9, "Primary OutR" }, { 0x17, 10, "Secondary OutL" }, { 0x18, 10, "Secondary OutR" } };
inline constexpr FxParam fxp43[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Reverb Type" }, { 0x07, 3, "Decay" }, { 0x08, 4, "Density" }, { 0x09, 4, "Diffusion" }, { 0x0a, 5, "Blend" }, { 0x0b, 5, "OutL" }, { 0x0c, 5, "OutR" } };
inline constexpr FxParam fxp44[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Density" }, { 0x07, 3, "Diffusion" }, { 0x08, 3, "Dispersion" }, { 0x09, 4, "X-Over Type" }, { 0x0a, 4, "Frequency" }, { 0x0b, 5, "Primary X-Over" }, { 0x0c, 5, "Secondary X-Over" }, { 0x0d, 6, "Primary Damp" }, { 0x0e, 6, "Secondary Damp" }, { 0x0f, 7, "Primary Decay" }, { 0x10, 7, "Primary Size" }, { 0x11, 7, "Primary Reflection" }, { 0x12, 8, "Secondary Decay" }, { 0x13, 8, "Secondary Size" }, { 0x14, 8, "Secondary Reflection" }, { 0x15, 9, "Primary Blend" }, { 0x16, 9, "Primary OutL" }, { 0x17, 9, "Primary OutR" }, { 0x18, 10, "Secondary Blend" }, { 0x19, 10, "Secondary OutL" }, { 0x1a, 10, "Secondary OutR" } };
inline constexpr FxParam fxp45[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Type" }, { 0x07, 3, "Time" }, { 0x08, 4, "Density" }, { 0x09, 4, "LowPass" }, { 0x0a, 5, "OutL" }, { 0x0b, 5, "OutR" } };
inline constexpr FxParam fxp46[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Type" }, { 0x07, 3, "Time" }, { 0x08, 4, "Density" }, { 0x09, 4, "Dispersion" }, { 0x0a, 4, "Low Pass" }, { 0x0b, 5, "Blend" }, { 0x0c, 5, "OutL" }, { 0x0d, 5, "OutR" } };
inline constexpr FxParam fxp47[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x03, 2, "FX Level" }, { 0x04, 2, "Dry Level" }, { 0x05, 2, "Balance" }, { 0x06, 3, "Delay A" }, { 0x07, 3, "Delay B" }, { 0x08, 3, "Delay C" }, { 0x09, 3, "Delay D" }, { 0x0a, 4, "Out A" }, { 0x0b, 4, "Bal A" }, { 0x0c, 4, "Out B" }, { 0x0d, 4, "Bal B" }, { 0x0e, 5, "Out C" }, { 0x0f, 5, "Bal C" }, { 0x10, 5, "Out D" }, { 0x11, 5, "Bal D" }, { 0x12, 6, "Shape Type" }, { 0x13, 6, "Spread" }, { 0x14, 7, "Diffusion" }, { 0x15, 7, "Feedback Delay" }, { 0x16, 7, "Feedback Amount" }, { 0x17, 8, "OutL" }, { 0x18, 8, "OutR" } };
inline constexpr FxParam fxp48[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x04, 2, "Level" }, { 0x05, 2, "Thrsh Open" }, { 0x06, 2, "Thrsh Closed" }, { 0x07, 2, "Attn" }, { 0x08, 3, "Delay" }, { 0x09, 3, "Attack" }, { 0x0a, 3, "Hold" }, { 0x0b, 3, "Release" } };
inline constexpr FxParam fxp49[] = { { 0x00, 1, "On/Off" }, { 0x01, 1, "FX Type" }, { 0x02, 1, "Default" }, { 0x04, 2, "Level" }, { 0x05, 2, "Thrshold" }, { 0x06, 2, "Ratio" }, { 0x07, 2, "Gain" }, { 0x08, 3, "Attack" }, { 0x09, 3, "Release" }, { 0x0a, 3, "Delay" } };
inline constexpr FxParam fxp50[] = { { 0x00, 1, "FX Type" } };
inline constexpr FxParam fxp51[] = { { 0x00, 1, "FX Type" } };

inline constexpr FxType fxTypes[] = {
    { 0x3f, "GEQ 8", fxp0, 13 },
    { 0x40, "GEQ 15", fxp1, 20 },
    { 0x43, "GEQ 31", fxp2, 36 },
    { 0x41, "St GEQ 8", fxp3, 14 },
    { 0x42, "St GEQ 15", fxp4, 21 },
    { 0x44, "St PEQ3", fxp5, 12 },
    { 0x45, "PEQ 6", fxp6, 17 },
    { 0x46, "St PEQ 6", fxp7, 22 },
    { 0x1f, "Dual Cho", fxp8, 15 },
    { 0x20, "Quad Cho", fxp9, 21 },
    { 0x22, "Octal Cho", fxp10, 20 },
    { 0x21, "StDual Cho", fxp11, 13 },
    { 0x47, "Dual Flange", fxp12, 16 },
    { 0x48, "Stereo Flange", fxp13, 13 },
    { 0x4b, "Dual Phaser", fxp14, 14 },
    { 0x4c, "Stereo Phaser", fxp15, 12 },
    { 0x30, "Rotary Speaker", fxp16, 27 },
    { 0x50, "St. Tremolo", fxp17, 7 },
    { 0x51, "AutoPanner", fxp18, 7 },
    { 0x2c, "Dual Detune", fxp19, 14 },
    { 0x2e, "Quad Detune", fxp20, 22 },
    { 0x2f, "Octal Detune", fxp21, 23 },
    { 0x2d, "StDual Dtn", fxp22, 14 },
    { 0x26, "Smooth Pitch", fxp23, 10 },
    { 0x28, "Dual Pitch", fxp24, 14 },
    { 0x2a, "Quad Pitch", fxp25, 22 },
    { 0x2b, "Octal Pitch", fxp26, 31 },
    { 0x27, "Stereo Pitch", fxp27, 10 },
    { 0x29, "St Dual Pitch", fxp28, 14 },
    { 0x25, "Harmony", fxp29, 11 },
    { 0x12, "Delay(370ms)", fxp30, 11 },
    { 0x14, "Delay(700ms)", fxp30, 11 },
    { 0x19, "Delay(1400ms)", fxp30, 11 },
    { 0x13, "Dual Dly(370ms)", fxp31, 15 },
    { 0x15, "Dual Dly(700ms)", fxp31, 15 },
    { 0x1a, "Dual Dly(1400ms)", fxp31, 15 },
    { 0x16, "Quad Dly(700ms)", fxp32, 21 },
    { 0x1b, "Quad Dly(1400ms)", fxp32, 21 },
    { 0x17, "S Delay(370ms)", fxp33, 11 },
    { 0x1c, "S Delay(700ms)", fxp33, 11 },
    { 0x18, "St. Dl Dly(370ms)", fxp34, 15 },
    { 0x1d, "St. Dl Dly(700ms)", fxp34, 15 },
    { 0x1e, "St. Quad Delay", fxp35, 21 },
    { 0x32, "Alog Dly(370ms)", fxp36, 15 },
    { 0x34, "Alog Dly(700ms)", fxp36, 15 },
    { 0x36, "Alog Dly(1400ms)", fxp36, 15 },
    { 0x33, "St A.Dly(370ms)", fxp37, 15 },
    { 0x35, "St.A.Dly(700ms)", fxp37, 15 },
    { 0x37, "Chorus/Dly", fxp38, 18 },
    { 0x38, "Flange/Dly", fxp39, 20 },
    { 0x09, "PreDelay", fxp40, 11 },
    { 0x0a, "Reverb", fxp41, 12 },
    { 0x0c, "Dual Reverb", fxp42, 25 },
    { 0x0d, "Stereo Reverb", fxp43, 13 },
    { 0x0b, "StDual Reverb", fxp44, 27 },
    { 0x10, "Gated Reverb", fxp45, 12 },
    { 0x11, "St Gated Reverb", fxp46, 14 },
    { 0x0f, "Room Echo", fxp47, 25 },
    { 0x52, "Noise Gate", fxp48, 11 },
    { 0x83, "Compressor", fxp49, 10 },
    { 0x7d, "Thru", fxp50, 1 },
    { 0x7e, "Mute", fxp51, 1 },
};
inline constexpr int numFxTypes = (int) (sizeof (fxTypes) / sizeof (fxTypes[0]));

inline const FxType* findFx (int id)
{
    for (const auto& t : fxTypes)
        if (t.id == id)
            return &t;
    return nullptr;
}
} // namespace s400
