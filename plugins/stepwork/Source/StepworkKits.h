// Stepwork: drum-machine kits (rows, note numbers per dynamic level).
// Each row has three levels: 1 = soft, 2 = medium, 3 = loud. A row plays one note per level, so a
// machine that ignores velocity but has separate dynamic buttons (Oberheim DMX: Bass 1/2/3) gets
// its dynamics from the note; on velocity machines the three notes are the same and the level sets
// the velocity. A note of -1 means "not assigned" (the step is silent).

#pragma once

#include <array>

namespace stepwork
{

constexpr int maxRows = 24;
constexpr int numLevels = 3;

struct RowDef
{
    const char* name;
    std::array<int, numLevels> notes; // soft, medium, loud
};

struct KitDef
{
    const char* name;
    bool usesVelocity; // false: the level picks the note (DMX); true: the level sets the velocity
    int numRows;
    std::array<RowDef, maxRows> rows;
};

// Oberheim DMX with the Electrongate MIDI upgrade (Rev. 4), factory note map from Figure 1 of the
// Electrongate addendum ("Default MIDI Note Assignments"). Variant 1 is taken as the loudest
// (Bass 1 = loud, Bass 3 = soft); the plugin can flip this. The figure labels both 37 and 39
// "Claps" and does not show Rimshot or the tambourines: 37 is used for the Rimshot (its usual
// place on other machines) and the tambourine row starts unassigned.
inline constexpr KitDef kitDmx {
    "DMX · Electrongate", false, 16,
    {{
        { "BASS",        { 36, 53, 55 } }, // Bass 3, Bass 2, Bass 1
        { "SNARE",       { 38, 57, 59 } }, // Snare 3, Snare 2, Snare 1
        { "HI-HAT",      { 42, 42, 44 } }, // Closed, Closed, Accent
        { "OPEN HAT",    { 46, 46, 46 } },
        { "TOM HI 1",    { 50, 50, 50 } },
        { "TOM HI 2",    { 48, 48, 48 } },
        { "TOM MID 1",   { 47, 47, 47 } },
        { "TOM MID 2",   { 45, 45, 45 } },
        { "TOM LO 1",    { 43, 43, 43 } },
        { "TOM LO 2",    { 41, 41, 41 } },
        { "RIDE",        { 51, 51, 52 } }, // Ride 2, Ride 2, Ride 1
        { "CRASH",       { 49, 49, 49 } },
        { "TAMB",        { -1, -1, -1 } }, // not in the factory figure: assign from the row menu
        { "RIMSHOT",     { 37, 37, 37 } },
        { "SHAKER",      { 56, 56, 58 } }, // Shaker 2, Shaker 2, Shaker 1
        { "CLAPS",       { 39, 39, 39 } },
    }}
};

// Roland TR-707 factory map (owner's manual p. 55).
inline constexpr KitDef kitTr707 {
    "TR-707 · Factory", true, 15,
    {{
        { "BASS DRUM 1", { 35, 35, 35 } },
        { "BASS DRUM 2", { 36, 36, 36 } },
        { "RIM SHOT",    { 37, 37, 37 } },
        { "SNARE 1",     { 38, 38, 38 } },
        { "HAND CLAP",   { 39, 39, 39 } },
        { "SNARE 2",     { 40, 40, 40 } },
        { "LOW TOM",     { 41, 41, 41 } },
        { "MID TOM",     { 45, 45, 45 } },
        { "HI TOM",      { 48, 48, 48 } },
        { "CLOSED HAT",  { 42, 42, 42 } },
        { "OPEN HAT",    { 46, 46, 46 } },
        { "CRASH",       { 49, 49, 49 } },
        { "RIDE",        { 51, 51, 51 } },
        { "TAMBOURINE",  { 54, 54, 54 } },
        { "COWBELL",     { 56, 56, 56 } },
    }}
};

// Novation DrumStation, MIDI Percussion Map (manual p. 47), "GM set" on 808: the 808 voices sit on
// the GM notes.
inline constexpr KitDef kitDrumstation808 {
    "DrumStation · 808", true, 16,
    {{
        { "BASS DRUM",   { 36, 36, 36 } },
        { "RIM SHOT",    { 37, 37, 37 } },
        { "SNARE",       { 38, 38, 38 } },
        { "HAND CLAP",   { 39, 39, 39 } },
        { "LOW TOM",     { 41, 41, 41 } },
        { "MID TOM",     { 45, 45, 45 } },
        { "HIGH TOM",    { 48, 48, 48 } },
        { "CLOSED HAT",  { 42, 42, 42 } },
        { "OPEN HAT",    { 46, 46, 46 } },
        { "CRASH",       { 49, 49, 49 } },
        { "COWBELL",     { 56, 56, 56 } },
        { "LOW CONGA",   { 64, 64, 64 } },
        { "MID CONGA",   { 63, 63, 63 } },
        { "HIGH CONGA",  { 62, 62, 62 } },
        { "MARACAS",     { 70, 70, 70 } },
        { "CLAVES",      { 75, 75, 75 } },
    }}
};

// Same map, 909 voices: with "GM set" on 808 they sit one octave down (notes 24-34), with the ride
// on 51 as well.
inline constexpr KitDef kitDrumstation909 {
    "DrumStation · 909", true, 11,
    {{
        { "BASS DRUM",   { 24, 24, 24 } },
        { "RIM SHOT",    { 25, 25, 25 } },
        { "SNARE",       { 26, 26, 26 } },
        { "HAND CLAP",   { 27, 27, 27 } },
        { "LOW TOM",     { 28, 28, 28 } },
        { "MID TOM",     { 29, 29, 29 } },
        { "HIGH TOM",    { 31, 31, 31 } },
        { "CLOSED HAT",  { 30, 30, 30 } },
        { "OPEN HAT",    { 34, 34, 34 } },
        { "CRASH",       { 32, 32, 32 } },
        { "RIDE",        { 51, 51, 51 } },
    }}
};

inline constexpr std::array<const KitDef*, 4> kits { &kitDmx, &kitTr707, &kitDrumstation808, &kitDrumstation909 };
constexpr int numKits = (int) kits.size();

} // namespace stepwork
