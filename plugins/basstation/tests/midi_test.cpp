// MIDI behaviour of the BassStation Editor, without hardware: the output port is replaced by a sink.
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

void setParam (BassstationProcessor& p, const juce::String& id, int value)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 ((float) value));
}

int getParam (BassstationProcessor& p, const juce::String& id)
{
    return juce::roundToInt (p.apvts.getRawParameterValue (id)->load());
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::vector<juce::MidiMessage> sent;

    BassstationProcessor proc;
    proc.stopSenderThreadForTest();
    proc.setMidiOutputForTest ([&sent] (const juce::MidiMessage& m) { sent.push_back (m); });
    const int ch = proc.getRxChannel();
    const int tx = proc.getTxChannel();

    // The manual's controller map: 105-112 and 114-118, plus volume.
    std::set<int> ccs;
    for (const auto& p : bs::params)
        if (p.cc >= 0)
            ccs.insert (p.cc);
    check (ccs == std::set<int> { 7, 105, 106, 107, 108, 109, 110, 111, 112, 114, 115, 116, 117, 118 },
           "controllers 7, 105-112, 114-118 mapped");
    check (bs::numFactoryPrograms == 40 && juce::String (bs::factoryProgramNames[0]) == "Moogbass"
               && juce::String (bs::factoryProgramNames[39]) == "Resonant Lead",
           "40 factory program names");
    check (proc.getNumPrograms() == 100, "100 programs");

    proc.runSenderTick();
    check (sent.empty(), "no messages at start-up");

    setParam (proc, "filterFreq", 30);
    proc.runSenderTick();
    check (sent.size() == 1 && sent[0].isController() && sent[0].getControllerNumber() == 105
               && sent[0].getControllerValue() == 30 && sent[0].getChannel() == ch,
           "filter frequency -> CC 105 on the receive channel");
    sent.clear();

    // A parameter without a controller sends nothing (until the dump format is decoded).
    setParam (proc, "lfoSpeed", 10);
    setParam (proc, "osc2Range", 2);
    proc.runSenderTick();
    check (sent.empty(), "SysEx-only parameters send nothing yet");

    // The unit's own knob moves the parameter without echo.
    proc.receiveForTest (juce::MidiMessage::controllerEvent (tx, 116, 20));
    proc.runSenderTick();
    proc.applyIncomingForTest();
    proc.runSenderTick();
    check (getParam (proc, "env2Sustain") == 20, "CC 116 from the unit moves Env 2 Sustain");
    check (sent.empty(), "incoming controller is not echoed");

    // Other channels are ignored.
    proc.receiveForTest (juce::MidiMessage::controllerEvent (tx == 16 ? 1 : tx + 1, 116, 90));
    proc.applyIncomingForTest();
    check (getParam (proc, "env2Sustain") == 20, "controllers on other channels are ignored");

    // Program change goes out alone; controllers wait for the unit to load it.
    setParam (proc, ParamIDs::program, 45);
    setParam (proc, "filterRes", 99);
    proc.runSenderTick();
    check (sent.size() == 1 && sent[0].isProgramChange() && sent[0].getProgramChangeNumber() == 45,
           "program 45 -> program change 45, controllers held back");
    sent.clear();

    // Send to unit: program change first, then every controller.
    proc.requestSendAll();
    for (int i = 0; i < 200; ++i)
    {
        proc.runSenderTick();
        juce::Thread::sleep (1);
    }
    bool programFirst = ! sent.empty() && sent[0].isProgramChange();
    std::set<int> sentCcs;
    for (const auto& m : sent)
        if (m.isController())
            sentCcs.insert (m.getControllerNumber());
    check (programFirst && sentCcs == ccs, "SEND TO UNIT: program change, then all 14 controllers");
    sent.clear();

    // SysEx from the unit is kept for SAVE DUMP; universal SysEx is not.
    const juce::uint8 dump[] = { 0xf0, 0x00, 0x20, 0x29, 0x01, 0x03, 0x22, 0x00, 0x03, 0xf7 };
    const juce::uint8 universal[] = { 0xf0, 0x7e, 0x7f, 0x06, 0x01, 0xf7 };
    proc.receiveForTest (juce::MidiMessage (universal, (int) sizeof (universal)));
    proc.receiveForTest (juce::MidiMessage (dump, (int) sizeof (dump)));
    const auto kept = proc.takeReceivedSysex();
    check (kept.getSize() == sizeof (dump), "unit dump kept, universal SysEx ignored");

    // Notes from the track go to the unit's channel.
    juce::AudioBuffer<float> audio (2, 64);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0);
    proc.processBlock (audio, midi);
    check (sent.size() == 1 && sent[0].isNoteOn() && sent[0].getChannel() == ch, "track notes forwarded on the receive channel");

    // Program names.
    check (proc.getProgramName (0) == "Moogbass" && proc.getProgramName (40).startsWith ("User"), "program names");

    std::printf ("%s\n", failures == 0 ? "All tests passed" : "Some tests FAILED");
    return failures == 0 ? 0 : 1;
}
