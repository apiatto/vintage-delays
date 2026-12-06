#pragma once
// Effect defaults (the library presets on page 1 of every FX module, "Default" = parameter 2) and the short
// names the unit shows on its main screen ("1:Rvb 2:GtRv 3:Dly 4:Cho"), from the owner's manual pg. 37.
// Parameter 2 is the index in the list (0 = first: BrightHall on Dual Reverb, PingPong1 on Dual Dly 700ms,
// both seen on the display 5/12); FF = "Custom" after any edit.
#include <string>
#include <vector>

namespace s400
{
inline std::vector<std::string> defaultsOf (int fxId)
{
    auto list = [] (const char* csv)
    {
        std::vector<std::string> out;
        std::string cur;
        for (const char* p = csv; ; ++p)
        {
            if (*p == ',' || *p == 0) { if (! cur.empty()) out.push_back (cur); cur.clear(); if (*p == 0) break; }
            else if (! (cur.empty() && *p == ' ')) cur += *p;
        }
        return out;
    };
    switch (fxId)
    {
        case 0x1f: return list ("Medium, Shallow, MildNWide, MediumWell, DeepDepth, Deep, MaxDepth, Shimmery, SloVibrato, FstVibrato");
        case 0x20: return list ("Medium, MildNWide, MediumWell, Thick, DeepDepth, Deep, MaxDepth, Shimmery, SloVibrato, FstVibrato");
        case 0x22: return list ("Medium, Shallow, DeepDepth, MaxDepth, Deep, Shimmery, SpcScrmblr");
        case 0x21: return list ("Medium, Shallow, MediumWell, DeepDepth, Deep, MaxDepth, Shimmery, SloVibrato");
        case 0x47: return list ("HiSweep30%, HiSweep70%, LoSweep30%, LoSweep70%, Throaty, Nasally, Gonzo, IntenseL, IntenseR, FlaChorus1, FlaChorus2");
        case 0x48: return list ("HiSweep30%, HiSweep70%, LoSweep30%, LoSweep70%, Throaty, Nasally, Gonzo, FlaChorus1, FlaChorus2");
        case 0x4b: case 0x4c: return list ("ShallowSlo, ShallowFst, Mild Slow, Mild Fast, Medium, Deep, Shimmery, PhaChorus1, PhaChorus2, Psychedelc");
        case 0x30: return list ("SloLeslie, MedLeslie");
        case 0x50: return list ("DeepSlow, DeepMedium, Deep Fast, Mild Slow, MildMedium, Mild Fast");
        case 0x51: return list ("Wide Slow, WideMedium, Wide Fast, NarrowSlow, NarrowMed, NarrowFast");
        case 0x2c: return list ("-5Cents, -12Cents, +/-5Cents, +/-10Cents");
        case 0x2e: case 0x2f: return list ("Shallow, Medium, Wide, Deep");
        case 0x2d: return list ("Medium, Deep, -5Cents, -12Cents");
        case 0x26: return list ("ShftDn-12, ShftDn-5, ShftDn-24, ShftUp+5, ShftUp+7, ShftUp+12");
        case 0x28: case 0x29: return list ("5th/OctUp, 5thUpOctDn, 3rd/5thUp, Min3/5thUp, 4th/OctDn, OctUp/Down, OctDownDtn, 1&2OctsUp");
        case 0x2a: return list ("MajChord, MinChord, Octs/Dtn, 5th/OctDtn, 5Octaves");
        case 0x2b: return list ("Chord/Det1, Chord/Det2, MinChrdDtn, 5thsOcts");
        case 0x27: return list ("5thUp, Min3rdUp, Maj3rdUp, OctaveUp, 4thDown, OctaveDown, 2 OctsDown");
        case 0x25: return list ("Cmaj3rdUp, Cmaj6thUp, Emin3rdUp, Cmaj6thDn, Cmaj3rdDn, Emix3rdUp");
        case 0x19: return list ("1400ms/15%, CombFilter, Doubling, Slapback, 300msEcho, 400ms/30%, 500ms/25%, 800ms/20%, 1SecEcho, MaxRepeats, 1400ms/0%");
        case 0x14: return list ("700ms/15%, CombFilter, Doubling, Slapback, SlapRight, 300msEcho, 400ms/30%, 500ms/20%, 600ms/15%, MaxRepeats");
        case 0x12: return list ("370ms/20%, CombFilter, Doubling1, Doubling2, Slapback, SlapRight, 370ms/50%, MaxRepeats");
        case 0x1a: return list ("PingPong, 1SecTicToc, Doubling, Slapback, DoubleSlap, RoundNRnd, Hard2Tap, Thick Taps");
        case 0x15: return list ("PingPong1, PingPong2, Doubling, Slapback, Hard2Tap, RoundNRnd, SlapEcho, RoomDelay, SoftEcho");
        case 0x13: return list ("PingPong, CombFilter, Doubling1, Slapback, DoubleSlap, RoundNRnd, Hard2Tap, ThickTaps");
        case 0x1b: return list ("RoundNRnd, SynchroTap, RtoLPanTap, TripleSlow, PingPong, 400msThick, HorseTrot, Shav&Hrcut");
        case 0x16: return list ("RoundNRnd, SynchroTap, RtoLPanTap, PingPong, 400msThick, HorseTrot, BoBopBeDoo, Shav&Hrcut");
        case 0x1c: return list ("700ms/20%, CombFilter, Doubling, SlapRight, 400ms/50%, 500ms/30%, 600ms/15%, MaxRepeats");
        case 0x17: return list ("370ms/20%, CombFilter, Doubling, 185ms/0%, SlapBack, SlapRight, LongSlap, 370ms Echo, 370ms/50%, Max Repeats");
        case 0x1d: return list ("Skip, SwingPong, PingPong1, PingPong2, DoubleSlap, RoundNRnd, Hard2Tap, ThickEcho");
        case 0x18: return list ("PingPong, Doubling, DoubleSlap, RoundNRnd, Hard2Tap, ThickTaps, ConcrtSlap, QuickERs");
        case 0x1e: return list ("RoundNRnd, SynchroTap, PingPong, 400msThick, HorseTrot, Shav&Hrcut, Ratatat, Random");
        case 0x36: return list ("1400ms/25%, SoftEcho, Eternity");
        case 0x34: case 0x35: return list ("700ms/25%, SoftEcho, Eternity");
        case 0x32: case 0x33: return list ("350ms/25%, SoftEcho, Eternity");
        case 0x37: return list ("MedChoEcho, LitCloEcho, MedChoSlap, DeepChoDly, ShimryEcho, ModDly300m, DeepModDly, DlyCho300m");
        case 0x38: return list ("FlaLitD300, FlaMedD300, HeavyFlDly, LoSweepDly, ThroatyDly, DoublGonzo, FlangJelly");
        case 0x09: return list ("0ms, 30ms, 60ms, 90ms, 120ms, Warm0ms, Warm60ms, Warm120ms, 0msHPass1, 0msHPass2, 0msHPass3, 0msHPass4, 0msLPass1, 0msLPass2, 0msLPass3, 0msLPass4");
        case 0x0a: case 0x0d: return list ("SmoothHall, Bar'nGrill, OakFloorRm, VocalRevrb, FoilPlate, GoldPlate, SmphnyHall, RichChmbr, Sanctuary, SaltPalace, CmntGarage, PlutoVerb");
        case 0x0c: case 0x0b: return list ("BrightHall, LngDrkHall, ConcrtHall, MiniHall, FlatChambr, WarmChambr, BigCathedrl, SmlCathedrl, GoldPlate, ThinPlate, VocalPlate, PercPlate, StudioAmb, StudioRoom, WoodRoom, FlutterRvb, VeryThin, CementRoom, HugeArena");
        case 0x10: return list ("100msGated, 200msDcyEx, 200msDecay, 200msGated, 300msDcyEx, 300msDecay, 300msGated, Reverse150, Reverse300, 300msPeak");
        case 0x11: return list ("200msDecay, 200msGated, 400msDcyEx, 300msShelf, DrkGate400, 500msDecay, 500msGated, Reverse300, Reverse500, Peaking500");
        case 0x0f: return list ("WideSlap, LiveSlap, Springy, Stage, Voxy");
        case 0x52: return list ("LoThrsh, MedThrsh, HiThrsh, FastSwell, VolumSwell");
        case 0x53: return list ("Light, Medium, Heavy");
        default: break;
    }
    return {};
}

// Name of a Default value: the preset, "Custom" (FF, after an edit) or the number when the list is unknown.
inline std::string defaultName (int fxId, int value)
{
    if (value == 0xff) return "Custom";
    const auto l = defaultsOf (fxId);
    return value >= 0 && value < (int) l.size() ? l[(size_t) value] : "Default " + std::to_string (value);
}

// The unit's short name on the main screen.
inline const char* shortFxName (int fxId)
{
    if (fxId >= 0x1f && fxId <= 0x22) return "Cho";
    if (fxId == 0x47 || fxId == 0x48) return "Fla";
    if (fxId == 0x4b || fxId == 0x4c) return "Pha";
    if (fxId == 0x30) return "Rot";
    if (fxId == 0x50) return "Trm";
    if (fxId == 0x51) return "Pan";
    if (fxId >= 0x2c && fxId <= 0x2f) return "Dtn";
    if (fxId >= 0x25 && fxId <= 0x2b) return "Pch";
    if ((fxId >= 0x12 && fxId <= 0x1e) || (fxId >= 0x32 && fxId <= 0x36)) return "Dly";
    if (fxId == 0x37) return "ChDl";
    if (fxId == 0x38) return "FlDl";
    if (fxId == 0x09) return "PDly";
    if (fxId == 0x10 || fxId == 0x11) return "GtRv";
    if (fxId >= 0x0a && fxId <= 0x0d) return "Rvb";
    if (fxId == 0x0f) return "Echo";
    if (fxId == 0x52) return "Gate";
    if (fxId == 0x53) return "Comp";
    if (fxId >= 0x3f && fxId <= 0x46) return "EQ";
    if (fxId == 0x7d) return "Thru";
    if (fxId == 0x7e) return "Mute";
    return "FX";
}

// Size of an effect module (spec: class 0B = a quarter, 0C = a half, 0D = the whole S-DISC), as the unit labels it.
inline const char* sizeLabel (int classId) { return classId == 0x0d ? "FUL" : classId == 0x0c ? "HLF" : classId == 0x0b ? "4th" : ""; }
} // namespace s400
