// MIDI behaviour of the FilterFactory Editor, without hardware: the output port is replaced by a sink.
// Run it in CI or the cloud, not on the studio Mac: the processor opens the saved ports and settings.
#include "../Source/PluginProcessor.h"
#include <cstdio>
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

void setParam (FilterFactoryProcessor& p, const juce::String& id, int value)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 ((float) value));
}

int getParam (FilterFactoryProcessor& p, const juce::String& id)
{
    return juce::roundToInt (p.apvts.getRawParameterValue (id)->load());
}

bool isCc (const juce::MidiMessage& m, int cc, int value, int ch)
{
    return m.isController() && m.getControllerNumber() == cc && m.getControllerValue() == value && m.getChannel() == ch;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::vector<juce::MidiMessage> sent;

    FilterFactoryProcessor proc;
    proc.stopSenderThreadForTest();
    proc.setMidiOutputForTest ([&sent] (const juce::MidiMessage& m) { sent.push_back (m); });
    proc.setChannel (15);
    const int ch = 15;

    std::set<int> ccs;
    for (const auto& p : ff::params)
        ccs.insert (p.cc);
    check (ccs == std::set<int> { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 16, 17 }, "controllers 1-13, 16, 17 mapped (manual 4.2)");

    proc.runSenderTick();
    check (sent.empty(), "no messages at start-up");

    setParam (proc, "frequency", 30);
    proc.runSenderTick();
    check (sent.size() == 1 && isCc (sent[0], 5, 30, ch), "frequency -> CC 5 on channel 15");
    sent.clear();

    setParam (proc, "fourPole", 1);
    setParam (proc, "filterType", 3);
    setParam (proc, "lfoDivision", 6);
    proc.runSenderTick();
    {
        std::set<std::pair<int, int>> got;
        for (auto& m : sent) got.insert ({ m.getControllerNumber(), m.getControllerValue() });
        check (got == std::set<std::pair<int, int>> { { 16, 127 }, { 8, 3 }, { 13, 6 } },
               "4 pole -> CC 16 = 127, notch -> CC 8 = 3, division 1:4 -> CC 13 = 6");
    }
    sent.clear();

    // Controls moved on the unit: the parameter follows, nothing is echoed.
    proc.receiveForTest (juce::MidiMessage::controllerEvent (ch, 7, 99));
    proc.receiveForTest (juce::MidiMessage::controllerEvent (ch, 9, 0));
    proc.receiveForTest (juce::MidiMessage::controllerEvent (ch, 10, 5));
    proc.receiveForTest (juce::MidiMessage::controllerEvent (3, 2, 50));   // another channel: ignored
    proc.runSenderTick();
    proc.applyIncomingForTest();
    proc.runSenderTick();
    check (getParam (proc, "resonance") == 99 && getParam (proc, "filterEngage") == 0 && getParam (proc, "lfoWave") == 5,
           "unit's CC 7, 9, 10 set resonance, engage, waveform");
    check (getParam (proc, "buzz") == 0, "controllers on another channel ignored");
    check (sent.empty(), "values from the unit are not echoed back");
    check (proc.soundKnown.load(), "a controller from the unit makes the setting known");

    // GET, TAP TEMPO.
    proc.requestUnitState();
    proc.tapTempo();
    proc.runSenderTick();
    check (sent.size() == 2 && isCc (sent[0], 18, 127, ch) && isCc (sent[1], 67, 127, ch), "GET -> CC 18, TAP -> CC 67");
    sent.clear();

    // MOMENTARY: opposite of engage while held, back on release; the parameter does not change.
    setParam (proc, "buzzEngage", 0);
    proc.runSenderTick();
    sent.clear();
    proc.setMomentary (false, true);
    proc.runSenderTick();
    check (sent.size() == 1 && isCc (sent[0], 4, 127, ch) && getParam (proc, "buzzEngage") == 0, "buzz momentary pressed -> CC 4 on");
    sent.clear();
    proc.setMomentary (false, false);
    proc.runSenderTick();
    check (sent.size() == 1 && isCc (sent[0], 4, 0, ch), "buzz momentary released -> CC 4 off");
    sent.clear();

    // SEND TO UNIT: every controller.
    proc.requestSendAll();
    for (int i = 0; i < 10; ++i)
        proc.runSenderTick();
    {
        std::set<int> got;
        for (auto& m : sent) if (m.isController()) got.insert (m.getControllerNumber());
        check (got == ccs, "SEND TO UNIT sends all 15 controllers");
    }
    sent.clear();

    // Notes from the host track go to the unit on its channel.
    {
        juce::AudioBuffer<float> audio (2, 64);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        proc.processBlock (audio, midi);
        check (sent.size() == 1 && sent[0].isNoteOn() && sent[0].getChannel() == ch, "host notes forwarded on channel 15");
    }
    sent.clear();

    // Total recall: a known setting is sent on load, a default one is not.
    {
        juce::MemoryBlock state;
        proc.getStateInformation (state);

        FilterFactoryProcessor fresh;
        fresh.stopSenderThreadForTest();
        std::vector<juce::MidiMessage> out;
        fresh.setMidiOutputForTest ([&out] (const juce::MidiMessage& m) { out.push_back (m); });
        juce::MemoryBlock defaults;
        fresh.getStateInformation (defaults);
        fresh.setStateInformation (defaults.getData(), (int) defaults.getSize());
        for (int i = 0; i < 10; ++i) fresh.runSenderTick();
        check (out.empty(), "a default state (new instance) sends nothing");

        fresh.setStateInformation (state.getData(), (int) state.getSize());
        for (int i = 0; i < 10; ++i) fresh.runSenderTick();
        bool res = false;
        for (auto& m : out) res = res || isCc (m, 7, 99, ch);
        check (out.size() == 15 && res, "a saved setting from the unit is recalled on load");
    }

    // Artist presets: the host sees them as programs, choosing one sends the whole setting.
    {
        check (proc.getNumPrograms() == 3 && proc.getProgramName (1) == "Phase Shifter", "3 artist presets as programs");
        sent.clear();
        proc.applyPreset (1);
        for (int i = 0; i < 10; ++i) proc.runSenderTick();
        bool notch = false, tri = false;
        for (auto& m : sent) { notch = notch || isCc (m, 8, 3, ch); tri = tri || isCc (m, 10, 2, ch); }
        check (sent.size() == 15 && notch && tri && getParam (proc, "lfoDepth") == 127,
               "Phase Shifter preset: notch, triangle, depth 10, all 15 controllers sent");
    }

    std::printf ("%s\n", failures == 0 ? "all passed" : "FAILURES");
    return failures == 0 ? 0 : 1;
}
