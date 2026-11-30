// Stepwork engine test (no GUI): note per level on the DMX kit, swing, flam, A/B/fill cycles,
// block-size independence, slot text round trip and the exported MIDI file.

#include <juce_audio_basics/juce_audio_basics.h>
#include <cstdio>
#include <vector>
#include "StepworkEngine.h"

using namespace stepwork;

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static std::vector<StepEvent> collect (const PatternStore& store, const Settings& st, double a, double b, int slot = 0)
{
    std::vector<StepEvent> v;
    collectEvents (store, slot, st, a, b, [&] (const StepEvent& e) { v.push_back (e); });
    std::sort (v.begin(), v.end(), [] (auto& x, auto& y) { return x.ppq < y.ppq || (x.ppq == y.ppq && x.note < y.note); });
    return v;
}

static bool near (double a, double b) { return std::abs (a - b) < 1.0e-9; }

int main()
{
    PatternStore store;
    Settings st; // DMX kit, 1/16, 16 steps, straight

    // DMX: the level picks Bass 1/2/3 (loud = Bass 1 = note 55 by default).
    store.setCell (0, varA, 0, 0, 3);
    store.setCell (0, varA, 0, 4, 2);
    store.setCell (0, varA, 0, 8, 1);
    auto ev = collect (store, st, 0.0, 4.0);
    CHECK (ev.size() == 3);
    if (ev.size() == 3)
    {
        CHECK (ev[0].note == 55 && near (ev[0].ppq, 0.0));
        CHECK (ev[1].note == 53 && near (ev[1].ppq, 1.0));
        CHECK (ev[2].note == 36 && near (ev[2].ppq, 2.0));
    }
    st.loudIsOne = false;
    ev = collect (store, st, 0.0, 4.0);
    CHECK (ev.size() == 3 && ev[0].note == 36 && ev[2].note == 55);
    st.loudIsOne = true;

    // Hi-hat: soft/medium = closed (42), loud = accent (44).
    store.clearAll();
    store.setCell (0, varA, 2, 0, 1);
    store.setCell (0, varA, 2, 1, 3);
    ev = collect (store, st, 0.0, 1.0);
    CHECK (ev.size() == 2 && ev[0].note == 42 && ev[1].note == 44);

    // Swing 66%: the off-beat 16th moves from 0.25 to 0.33.
    st.swing = 0.66;
    ev = collect (store, st, 0.0, 1.0);
    CHECK (ev.size() == 2 && near (ev[1].ppq, 0.25 + 0.16 * 2 * 0.25));
    st.swing = 0.5;

    // Unassigned row (DMX tambourine) is silent.
    store.clearAll();
    store.setCell (0, varA, 12, 0, 3);
    CHECK (collect (store, st, 0.0, 4.0).empty());

    // Flam: grace note one level softer, 20 ms before the main hit at 120 BPM (= 0.04 quarters).
    store.clearAll();
    store.setCell (0, varA, 1, 4, 3 | flamBit);
    ev = collect (store, st, 0.0, 4.0);
    CHECK (ev.size() == 2);
    if (ev.size() == 2)
    {
        CHECK (near (ev[0].ppq, 1.0 - 0.04) && ev[0].note == 57);  // Snare 2
        CHECK (near (ev[1].ppq, 1.0) && ev[1].note == 59);         // Snare 1
    }

    // A/B alternation with a fill every 4 cycles.
    store.clearAll();
    store.setCell (0, varA, 0, 0, 3);
    store.setCell (0, varB, 1, 0, 3);
    store.setCell (0, varFill, 13, 0, 3);
    st.playMode = playAB;
    st.fillEvery = 4;
    ev = collect (store, st, 0.0, 16.0);
    CHECK (ev.size() == 4);
    if (ev.size() == 4)
        CHECK (ev[0].note == 55 && ev[1].note == 59 && ev[2].note == 55 && ev[3].note == 37);
    // Empty fill falls back to the A/B alternation.
    store.clearVariation (0, varFill);
    ev = collect (store, st, 12.0, 16.0);
    CHECK (ev.size() == 1 && ev[0].note == 59);
    st.playMode = playA;
    st.fillEvery = 0;

    // Block size independence: many small blocks give the same events as one big one.
    store.clearAll();
    for (int s = 0; s < 16; ++s)
        store.setCell (0, varA, 2, s, (uint8_t) (1 + s % 3) | (s == 6 ? flamBit : 0));
    st.swing = 0.6;
    const auto whole = collect (store, st, 0.0, 8.0);
    std::vector<StepEvent> pieces;
    for (double t = 0.0; t < 8.0; t += 0.0123)
        collectEvents (store, 0, st, t, juce::jmin (8.0, t + 0.0123), [&] (const StepEvent& e) { pieces.push_back (e); });
    CHECK (whole.size() == pieces.size());

    // Shorter loop: 12 steps of 1/16 = 3 quarters per cycle.
    st.steps = 12;
    st.swing = 0.5;
    ev = collect (store, st, 0.0, 6.0);
    CHECK (ev.size() == 24 + 2); // 12 steps x 2 cycles + 2 flam grace notes
    st.steps = 16;

    // Slot text round trip.
    const auto text = store.slotToString (0);
    PatternStore other;
    other.slotFromString (5, text);
    CHECK (other.slotToString (5) == text);
    CHECK (other.getCell (5, varA, 2, 6) == (uint8_t) (1 | flamBit));

    // MIDI file: 4 bars of a 16-step loop on channel 10 = 4 x (16 + 1 grace) notes.
    auto file = renderMidiFile (store, 0, st, 4, "test");
    CHECK (file.getNumTracks() == 1);
    int ons = 0, offs = 0;
    double lastTick = 0;
    if (auto* t = file.getTrack (0))
        for (auto* m : *t)
        {
            if (m->message.isNoteOn()) { ++ons; CHECK (m->message.getChannel() == 10); }
            if (m->message.isNoteOff()) ++offs;
            lastTick = juce::jmax (lastTick, m->message.getTimeStamp());
        }
    CHECK (ons == 4 * 17 && offs == ons);
    CHECK (near (lastTick, 4 * 4 * 960.0));

    juce::MemoryOutputStream out;
    CHECK (file.writeTo (out, 1));
    CHECK (out.getDataSize() > 100);

    std::printf (failures == 0 ? "stepwork engine: all checks passed\n" : "stepwork engine: %d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
