// Stepwork: pattern store and step scheduler. Depends only on juce_audio_basics (MidiFile,
// MidiMessageSequence), so the offline test can use it without the GUI modules.
//
// Timing model: the pattern loop is aligned to the start of the song (PPQ 0). One cycle is
// `steps` steps of `stepLength` quarter notes; cycle n plays variation A, B or Fill depending on the
// play mode. Every step event (note on) is computed from the PPQ position, so the same code drives
// live playback in the host and the MIDI file that is dragged into Logic.

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <cmath>
#include <functional>

#include "StepworkKits.h"

namespace stepwork
{

constexpr int numSteps = 16;
constexpr int numSlots = 16;
constexpr int numVariations = 3;

enum Variation { varA = 0, varB = 1, varFill = 2 };
enum PlayMode { playA = 0, playB = 1, playAB = 2 };

// Cell byte: bits 0-1 level (0 = off, 1 soft, 2 medium, 3 loud), bit 4 flam.
constexpr uint8_t levelMask = 0x03;
constexpr uint8_t flamBit = 0x10;

// Step length in quarter notes for the Scale choice (1/8, 1/16, 1/16T, 1/32).
inline double stepLengthForScale (int scaleIndex)
{
    switch (scaleIndex)
    {
        case 0:  return 0.5;
        case 2:  return 1.0 / 6.0;
        case 3:  return 0.125;
        default: return 0.25;
    }
}

struct Settings
{
    int kit = 0;
    int channel = 10;        // 1-16
    int scale = 1;           // index for stepLengthForScale
    int steps = 16;          // 1-16
    double swing = 0.5;      // 0.5 (straight) .. 0.75
    double flamMs = 20.0;
    double accent = 0.6;     // 0..1: spread between the three velocities
    int playMode = playA;
    int fillEvery = 0;       // 0 = off, otherwise the last of every N cycles plays the fill
    bool loudIsOne = true;   // note kits: variant 1 (e.g. Bass 1) is the loud one
    double bpm = 120.0;
};

class PatternStore
{
public:
    PatternStore() { resetNotes(); clearAll(); }

    uint8_t getCell (int slot, int var, int row, int step) const noexcept { return cells[index (slot, var, row, step)].load (std::memory_order_relaxed); }
    void setCell (int slot, int var, int row, int step, uint8_t v) noexcept { cells[index (slot, var, row, step)].store (v, std::memory_order_relaxed); }

    int getLevel (int slot, int var, int row, int step) const noexcept { return getCell (slot, var, row, step) & levelMask; }

    bool isEmpty (int slot, int var) const noexcept
    {
        for (int r = 0; r < maxRows; ++r)
            for (int s = 0; s < numSteps; ++s)
                if ((getCell (slot, var, r, s) & levelMask) != 0)
                    return false;
        return true;
    }

    bool slotHasData (int slot) const noexcept
    {
        for (int v = 0; v < numVariations; ++v)
            if (! isEmpty (slot, v))
                return true;
        return false;
    }

    void clearVariation (int slot, int var) noexcept
    {
        for (int r = 0; r < maxRows; ++r)
            for (int s = 0; s < numSteps; ++s)
                setCell (slot, var, r, s, 0);
    }

    void clearSlot (int slot) noexcept { for (int v = 0; v < numVariations; ++v) clearVariation (slot, v); }
    void clearAll() noexcept { for (int sl = 0; sl < numSlots; ++sl) clearSlot (sl); }

    void copySlot (int from, int to) noexcept
    {
        for (int v = 0; v < numVariations; ++v)
            for (int r = 0; r < maxRows; ++r)
                for (int s = 0; s < numSteps; ++s)
                    setCell (to, v, r, s, getCell (from, v, r, s));
    }

    // Notes per kit/row/level (user overrides of the kit tables).
    int getNote (int kit, int row, int level) const noexcept { return notes[(size_t) ((kit * maxRows + row) * numLevels + (level - 1))].load (std::memory_order_relaxed); }
    void setNote (int kit, int row, int level, int note) noexcept { notes[(size_t) ((kit * maxRows + row) * numLevels + (level - 1))].store (note, std::memory_order_relaxed); }

    void resetNotes (int kitOnly = -1) noexcept
    {
        for (int k = 0; k < numKits; ++k)
        {
            if (kitOnly >= 0 && k != kitOnly)
                continue;
            for (int r = 0; r < maxRows; ++r)
                for (int l = 1; l <= numLevels; ++l)
                    setNote (k, r, l, r < kits[(size_t) k]->numRows ? kits[(size_t) k]->rows[(size_t) r].notes[(size_t) (l - 1)] : -1);
        }
    }

    bool isMuted (int row) const noexcept { return mutes[(size_t) row].load (std::memory_order_relaxed); }
    void setMuted (int row, bool m) noexcept { mutes[(size_t) row].store (m, std::memory_order_relaxed); }

    // Serialisation of one slot as text: three variations, rows separated by '/', one char per step
    // ('.' off, '1'-'3' level, 'a'-'c' level with flam).
    juce::String slotToString (int slot) const
    {
        juce::String out;
        for (int v = 0; v < numVariations; ++v)
        {
            if (v > 0) out << '|';
            for (int r = 0; r < maxRows; ++r)
            {
                if (r > 0) out << '/';
                for (int s = 0; s < numSteps; ++s)
                {
                    const auto c = getCell (slot, v, r, s);
                    const int lvl = c & levelMask;
                    out << (lvl == 0 ? '.' : (char) (((c & flamBit) != 0 ? 'a' : '1') + lvl - 1));
                }
            }
        }
        return out;
    }

    void slotFromString (int slot, const juce::String& text)
    {
        clearSlot (slot);
        auto vars = juce::StringArray::fromTokens (text, "|", {});
        for (int v = 0; v < juce::jmin (numVariations, vars.size()); ++v)
        {
            auto rows = juce::StringArray::fromTokens (vars[v], "/", {});
            for (int r = 0; r < juce::jmin (maxRows, rows.size()); ++r)
                for (int s = 0; s < juce::jmin (numSteps, rows[r].length()); ++s)
                {
                    const auto ch = rows[r][s];
                    uint8_t c = 0;
                    if (ch >= '1' && ch <= '3') c = (uint8_t) (ch - '0');
                    else if (ch >= 'a' && ch <= 'c') c = (uint8_t) ((ch - 'a' + 1) | flamBit);
                    setCell (slot, v, r, s, c);
                }
        }
    }

private:
    static size_t index (int slot, int var, int row, int step) noexcept
    {
        return (size_t) (((slot * numVariations + var) * maxRows + row) * numSteps + step);
    }

    std::array<std::atomic<uint8_t>, (size_t) numSlots * numVariations * maxRows * numSteps> cells;
    std::array<std::atomic<int>, (size_t) numKits * maxRows * numLevels> notes;
    std::array<std::atomic<bool>, (size_t) maxRows> mutes {};
};

struct StepEvent
{
    double ppq;       // note-on position
    double length;    // in quarter notes
    int note;
    int velocity;
    int row;
};

// Which variation cycle n plays. Falls back to A/B when the fill is empty.
inline int variationForCycle (const PatternStore& store, int slot, const Settings& st, long long cycle)
{
    if (st.fillEvery > 0 && (cycle % st.fillEvery) == st.fillEvery - 1 && ! store.isEmpty (slot, varFill))
        return varFill;
    if (st.playMode == playB) return varB;
    if (st.playMode == playAB) return (cycle % 2) == 0 ? varA : varB;
    return varA;
}

inline int velocityForLevel (int level, double accent)
{
    const double v = level == 3 ? 100.0 + 27.0 * accent
                   : level == 2 ? 100.0 - 25.0 * accent
                                : 100.0 - 55.0 * accent;
    return juce::jlimit (1, 127, (int) std::lround (v));
}

// The note a row plays at a level, honouring the "variant 1 is loud" choice for note kits.
inline int noteFor (const PatternStore& store, const Settings& st, int row, int level)
{
    const auto* kit = kits[(size_t) juce::jlimit (0, numKits - 1, st.kit)];
    int l = level;
    if (! kit->usesVelocity && ! st.loudIsOne)
        l = numLevels + 1 - level;
    return store.getNote (st.kit, row, l);
}

inline double cycleLength (const Settings& st) { return stepLengthForScale (st.scale) * juce::jlimit (1, numSteps, st.steps); }

// Position (in quarter notes) of step s inside its cycle, swing applied to the off-beat steps.
inline double stepOffset (const Settings& st, int step)
{
    const double len = stepLengthForScale (st.scale);
    double t = step * len;
    if ((step & 1) != 0)
        t += (juce::jlimit (0.5, 0.75, st.swing) - 0.5) * 2.0 * len;
    return t;
}

// Calls `out` for every note-on in [ppqStart, ppqEnd), flam grace notes included.
inline void collectEvents (const PatternStore& store, int slot, const Settings& st, double ppqStart, double ppqEnd,
                           const std::function<void (const StepEvent&)>& out)
{
    if (ppqEnd <= ppqStart)
        return;

    const auto* kit = kits[(size_t) juce::jlimit (0, numKits - 1, st.kit)];
    const double stepLen = stepLengthForScale (st.scale);
    const double cycLen = cycleLength (st);
    const int steps = juce::jlimit (1, numSteps, st.steps);
    const double flamPpq = st.flamMs * 0.001 * st.bpm / 60.0;
    const double noteLen = stepLen * 0.5;

    const auto first = (long long) std::floor ((ppqStart - stepLen) / cycLen);
    const auto last = (long long) std::floor (ppqEnd / cycLen);

    for (long long c = juce::jmax (0LL, first); c <= last; ++c)
    {
        const int var = variationForCycle (store, slot, st, c);
        const double cycStart = (double) c * cycLen;

        for (int s = 0; s < steps; ++s)
        {
            const double t = cycStart + stepOffset (st, s);
            for (int r = 0; r < kit->numRows; ++r)
            {
                if (store.isMuted (r))
                    continue;
                const auto cell = store.getCell (slot, var, r, s);
                const int level = cell & levelMask;
                if (level == 0)
                    continue;

                const int note = noteFor (store, st, r, level);
                if (note < 0 || note > 127)
                    continue;

                if ((cell & flamBit) != 0)
                {
                    // Grace hit just before the main one, one level softer (the soft variant on a
                    // note kit, a lower velocity on a velocity kit).
                    const int graceLevel = juce::jmax (1, level - 1);
                    const int graceNote = noteFor (store, st, r, graceLevel);
                    const double g = t - flamPpq;
                    if (graceNote >= 0 && g >= ppqStart && g < ppqEnd && g >= 0.0)
                        out ({ g, juce::jmin (noteLen, flamPpq * 0.8), graceNote,
                               juce::jmax (1, velocityForLevel (graceLevel, st.accent) * 7 / 10), r });
                }

                if (t >= ppqStart && t < ppqEnd)
                    out ({ t, noteLen, note, velocityForLevel (level, st.accent), r });
            }
        }
    }
}

// The pattern as a one-track MIDI file of `bars` 4/4 bars (960 ticks per quarter note).
inline juce::MidiFile renderMidiFile (const PatternStore& store, int slot, const Settings& st, int bars, const juce::String& trackName)
{
    constexpr int tpq = 960;
    const double total = 4.0 * bars;
    const int ch = juce::jlimit (1, 16, st.channel);

    juce::MidiMessageSequence seq;
    auto name = juce::MidiMessage::textMetaEvent (3, trackName);
    name.setTimeStamp (0);
    seq.addEvent (name);

    collectEvents (store, slot, st, 0.0, total, [&] (const StepEvent& e)
    {
        const double off = juce::jmin (total, e.ppq + e.length);
        seq.addEvent (juce::MidiMessage::noteOn (ch, e.note, (juce::uint8) e.velocity), std::round (e.ppq * tpq));
        seq.addEvent (juce::MidiMessage::noteOff (ch, e.note), std::round (off * tpq) - 1);
    });

    seq.sort();
    seq.updateMatchedPairs();
    auto eot = juce::MidiMessage::endOfTrack();
    eot.setTimeStamp (total * tpq);
    seq.addEvent (eot);

    juce::MidiFile file;
    file.setTicksPerQuarterNote (tpq);
    file.addTrack (seq);
    return file;
}

} // namespace stepwork
