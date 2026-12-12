// MIDI behaviour of the Volca Bass / Keys Editor, without hardware: the output port is replaced by a sink.
// Run it in CI or the cloud, not on the studio Mac: the processor opens the saved port and settings.
#include "../Source/PluginProcessor.h"
#include <cstdio>
#include <map>
#include <set>
#include <vector>

namespace
{
int failures = 0;

void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (! ok)
        ++failures;
}

void setParam (VolcaProcessor& p, const juce::String& id, int value)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 ((float) value));
}

void drain (VolcaProcessor& p)
{
    for (int i = 0; i < 40; ++i)
        p.runSenderTick();
}

std::map<int, int> controllers (const std::vector<juce::MidiMessage>& sent, int ch)
{
    std::map<int, int> got;
    for (const auto& m : sent)
        if (m.isController() && m.getChannel() == ch)
            got[m.getControllerNumber()] = m.getControllerValue();
    return got;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::vector<juce::MidiMessage> sent;

    VolcaProcessor proc;
    proc.stopSenderThreadForTest();
    proc.setMidiOutputForTest ([&sent] (const juce::MidiMessage& m) { sent.push_back (m); });
    check (proc.getChannel() == volca::defaultChannel || proc.getChannel() >= 1, "channel set");
    proc.setChannel (volca::defaultChannel);
    const int ch = volca::defaultChannel;

    // The controller map is the Korg chart.
    std::set<int> ccs;
    int panelOnly = 0;
    for (const auto& p : volca::params)
    {
        if (p.cc >= 0) ccs.insert (p.cc);
        else ++panelOnly;
    }
   #if VOLCA_KEYS
    check (ch == 4, "keys: default channel 4 (DrumStation THRU)");
    check (ccs == std::set<int> { 5, 11, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53 }, "keys: CC 5, 11, 40-53 (chart ver. 1.02)");
    check (panelOnly == 4, "keys: peak, LFO wave, trigger sync, tempo delay are panel only");
   #else
    check (ch == 15, "bass: default channel 15 (Nova THRU)");
    check (ccs == std::set<int> { 5, 11, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49 }, "bass: CC 5, 11, 40-49 (chart ver. 1.01)");
    check (panelOnly == 11, "bass: cutoff, peak, waves, LFO wave/targets, sustain, amp EG are panel only");
   #endif
    for (const auto& pr : volca::presets)
        for (int i = 0; i < volca::numParams; ++i)
            if (pr.values[i] < 0 || pr.values[i] >= volca::params[i].numValues)
                check (false, (juce::String ("preset value in range: ") + pr.name + " / " + volca::params[i].id).toRawUTF8());

    drain (proc);
    check (sent.empty(), "a new instance sends nothing");

    // A knob goes out as its controller.
   #if VOLCA_KEYS
    setParam (proc, "cutoff", 33);
    drain (proc);
    check (sent.size() == 1 && sent[0].isController() && sent[0].getControllerNumber() == 44 && sent[0].getControllerValue() == 33
           && sent[0].getChannel() == ch, "cutoff -> CC 44");
    sent.clear();
    setParam (proc, "voice", 3);
    setParam (proc, "octave", 5);
    drain (proc);
    {
        const auto got = controllers (sent, ch);
        check (got.count (40) && got.at (40) == 75 && got.count (41) && got.at (41) == 118, "FIFTH -> CC 40 = 75 (zone 63-87), 1' -> CC 41 = 118");
    }
    sent.clear();
    setParam (proc, "peak", 100);
    setParam (proc, "lfoWave", 2);
   #else
    setParam (proc, "pitch2", 70);
    drain (proc);
    check (sent.size() == 1 && sent[0].isController() && sent[0].getControllerNumber() == 44 && sent[0].getControllerValue() == 70
           && sent[0].getChannel() == ch, "VCO2 pitch -> CC 44");
    sent.clear();
    setParam (proc, "octave", 0);
    drain (proc);
    check (controllers (sent, ch).count (40) && controllers (sent, ch).at (40) == 10, "octave 1 -> CC 40 = 10");
    sent.clear();
    setParam (proc, "cutoff", 100);
    setParam (proc, "wave1", 1);
    setParam (proc, "sustainOn", 1);
   #endif
    drain (proc);
    check (sent.empty(), "panel-only controls are never sent");
    check (proc.panelReminder().contains ("PEAK") || proc.panelReminder().contains ("CUTOFF ore"), "panel reminder lists the hand-set controls");

    // SEND TO VOLCA: every controller once, nothing for the panel-only ones.
    proc.requestSendAll();
    drain (proc);
    check (controllers (sent, ch).size() == ccs.size() && sent.size() == ccs.size(), "SEND TO VOLCA sends each controller once");
    sent.clear();

    // A preset sends the whole sound.
    proc.applyPreset (1);
    drain (proc);
    check (controllers (sent, ch).size() == ccs.size(), "a preset sends every controller");
    check (proc.getPresetName() == volca::presets[1].name, "preset name stored");
    sent.clear();

    // Saved state: a sound that was sent is recalled on load; a default state is not.
    juce::MemoryBlock saved;
    proc.getStateInformation (saved);
    {
        std::vector<juce::MidiMessage> sent2;
        VolcaProcessor other;
        other.stopSenderThreadForTest();
        other.setMidiOutputForTest ([&sent2] (const juce::MidiMessage& m) { sent2.push_back (m); });
        other.setStateInformation (saved.getData(), (int) saved.getSize());
        drain (other);
        check (controllers (sent2, ch).size() == ccs.size(), "project reopened: the stored sound is recalled");
        for (int i = 0; i < volca::numParams; ++i)
            if (other.paramValue (i) != proc.paramValue (i))
                check (false, "recalled values match");
    }
    {
        std::vector<juce::MidiMessage> sent3;
        VolcaProcessor fresh, other;
        juce::MemoryBlock defaults;
        fresh.getStateInformation (defaults);
        other.stopSenderThreadForTest();
        other.setMidiOutputForTest ([&sent3] (const juce::MidiMessage& m) { sent3.push_back (m); });
        other.setStateInformation (defaults.getData(), (int) defaults.getSize());
        drain (other);
        check (sent3.empty(), "a default state (new instance in Logic) sends nothing");
    }

    // The track's notes go out on the volca's channel.
    {
        juce::AudioBuffer<float> audio (2, 256);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 10);
        midi.addEvent (juce::MidiMessage::noteOff (1, 48), 200);
        midi.addEvent (juce::MidiMessage::pitchWheel (1, 9000), 20);
        proc.prepareToPlay (48000.0, 256);
        proc.processBlock (audio, midi);
        int notes = 0, bends = 0;
        for (const auto& m : sent)
        {
            if ((m.isNoteOn() || m.isNoteOff()) && m.getChannel() == ch && m.getNoteNumber() == 48) ++notes;
            if (m.isPitchWheel() && m.getChannel() == ch) ++bends;
        }
        check (notes == 2 && bends == 1, "notes and pitch bend forwarded on the volca's channel");
        sent.clear();
        proc.apvts.state.setProperty (StateIDs::notesThru, false, nullptr);
        midi.addEvent (juce::MidiMessage::noteOn (1, 50, (juce::uint8) 100), 0);
        proc.processBlock (audio, midi);
        check (sent.empty(), "notes not forwarded when switched off");
    }

    std::printf (failures == 0 ? "\nall passed\n" : "\n%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
