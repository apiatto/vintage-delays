// MIDI behaviour of the Drumstation Editor, without hardware: the output port is replaced by a sink.
#include "../Source/PluginProcessor.h"
#include <cstdio>
#include <cstring>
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

void setParam (DrumstationProcessor& p, const juce::String& id, int value)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 ((float) value));
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::vector<juce::MidiMessage> sent;

    DrumstationProcessor proc;
    proc.stopSenderThreadForTest();
    proc.setMidiOutputForTest ([&sent] (const juce::MidiMessage& m) { sent.push_back (m); });
    proc.setRxChannel (10);
    proc.setTxChannel (10);

    // Every controller of the manual's map (20-119) belongs to exactly one parameter.
    int mapped = 0;
    for (int v = 0; v < ds::numVoices; ++v)
        for (int c = 0; c < ds::numControls; ++c)
            if (ds::controllerFor (ds::voices[v], (ds::Control) c) >= 0)
                ++mapped;
    check (mapped == 100, "100 controllers mapped (CC 20-119)");

    // Nothing is sent on creation.
    proc.runSenderTick();
    check (sent.empty(), "no messages at start-up");

    // A knob change sends its controller on the receive channel.
    const int bd909 = ds::findVoice (ds::kit909, ds::secBass, 0);
    setParam (proc, DrumstationProcessor::paramId (bd909, ds::ctlB1), 100);   // 909 BD attack = CC 77
    proc.runSenderTick();
    check (sent.size() == 1 && sent[0].isController() && sent[0].getControllerNumber() == 77
               && sent[0].getControllerValue() == 100 && sent[0].getChannel() == 10,
           "909 bass drum attack -> CC 77 = 100 on channel 10");
    sent.clear();

    // A controller from the unit's own knob moves the parameter and is not echoed back.
    proc.receiveForTest (juce::MidiMessage::controllerEvent (10, 29, 20));    // 808 SD tune
    proc.runSenderTick();
    proc.applyIncomingForTest();
    proc.runSenderTick();
    const int sd808 = ds::findVoice (ds::kit808, ds::secSnare, 0);
    const int sdTune = juce::roundToInt (proc.apvts.getRawParameterValue (DrumstationProcessor::paramId (sd808, ds::ctlTune))->load());
    check (sdTune == 20, "incoming CC 29 sets 808 snare tune");
    check (sent.empty(), "incoming controller not echoed");

    // Controllers on another channel are ignored.
    proc.receiveForTest (juce::MidiMessage::controllerEvent (3, 29, 90));
    proc.applyIncomingForTest();
    const int sdTune2 = juce::roundToInt (proc.apvts.getRawParameterValue (DrumstationProcessor::paramId (sd808, ds::ctlTune))->load());
    check (sdTune2 == 20, "controller on another channel ignored");

    // Send all: program change first, then volume and all 100 sound controllers, spread over ticks.
    proc.requestSendAll();
    for (int i = 0; i < 200; ++i)
    {
        proc.runSenderTick();
        juce::Thread::sleep (2);
    }
    int controllers = 0, dumps = 0;
    for (const auto& m : sent)
    {
        if (m.isController())
            ++controllers;
        if (m.isSysEx() && m.getRawDataSize() == ds::sysex::singleMessageSize)
            ++dumps;
    }
    check (! sent.empty() && sent[0].isProgramChange(), "send all starts with a program change");
    check (sent.size() > 1 && sent[1].isSysEx(), "send all: the program dump follows the program change");
    check (dumps == 1, "send all sends one program dump (levels included)");
    check (controllers == 101, "send all sends volume + 100 sound controllers");
    sent.clear();

    // Program change alone does not resend the controllers.
    setParam (proc, ParamIDs::program, 25);
    for (int i = 0; i < 100; ++i)
    {
        proc.runSenderTick();
        juce::Thread::sleep (2);
    }
    check (sent.size() == 1 && sent[0].isProgramChange() && sent[0].getProgramChangeNumber() == 25,
           "program 25 -> program change 25 only");
    sent.clear();

    // Audition: note on, then note off.
    proc.requestAudition (bd909);
    proc.runSenderTick();
    juce::Thread::sleep (250);
    proc.runSenderTick();
    check (sent.size() == 2 && sent[0].isNoteOn() && sent[0].getNoteNumber() == 24 && sent[1].isNoteOff(),
           "audition 909 bass drum: note 24 on/off (GM set 808)");

    // SysEx from the unit is kept for saving.
    const juce::uint8 dump[] = { 0xf0, 0x00, 0x20, 0x29, 0x01, 0x02, 0xf7 };
    proc.receiveForTest (juce::MidiMessage::createSysExMessage (dump + 1, 5));
    check (proc.sysexReceived.load() == 1 && proc.takeReceivedSysex().getSize() == sizeof (dump), "sysex kept with F0/F7");

    // Universal SysEx from the host (e.g. Logic's tuning messages) is ignored.
    const juce::uint8 tuning[] = { 0x7f, 0x00, 0x04, 0x03, 0x00, 0x40 };
    proc.receiveForTest (juce::MidiMessage::createSysExMessage (tuning, sizeof (tuning)));
    check (proc.sysexReceived.load() == 0, "universal sysex (host tuning) ignored");

    // A program dump from the unit (probe 2: every controller n set to 127 - n) sets the parameters.
    sent.clear();
    juce::MemoryBlock rev;
    juce::File (DRUMSTATION_TEST_DUMPS).getChildFile ("probe-2-rev.syx").loadFileAsData (rev);
    proc.receiveForTest (juce::MidiMessage (rev.getData(), (int) rev.getSize()));
    proc.applyIncomingForTest();
    auto value = [&proc] (int voice, ds::Control c)
    {
        return juce::roundToInt (proc.apvts.getRawParameterValue (DrumstationProcessor::paramId (voice, c))->load());
    };
    check (proc.dumpsApplied.load() == 1, "single-program dump decoded");
    check (value (sd808, ds::ctlTune) == 127 - 29, "dump: 808 snare tune (CC 29) = 98");
    check (value (bd909, ds::ctlFrontCut) == 127 - 105, "dump: 909 bass drum front cut (CC 105) = 22");
    check (value (bd909, ds::ctlLevel) == 0x74, "dump: 909 bass drum level = 116");
    check (value (bd909, ds::ctlPan) == 16, "dump: 909 bass drum pan (CC 106 = 21) reads back as 16");
    const int hc808 = ds::findVoice (ds::kit808, ds::secCongas, 2);
    check (value (hc808, ds::ctlTune) == 127 - 71, "dump: 808 high conga tune (CC 71) = 56");
    for (int i = 0; i < 50; ++i)
        proc.runSenderTick();
    check (sent.empty(), "dump from the unit not echoed");

    // A level change sends the whole sound as a dump, with the new level and the other values kept.
    setParam (proc, DrumstationProcessor::paramId (bd909, ds::ctlLevel), 50);
    juce::Thread::sleep (130);
    proc.runSenderTick();
    ds::sysex::Body out {};
    const bool decoded = sent.size() == 1 && sent[0].isSysEx()
                      && ds::sysex::decodeSingle (sent[0].getRawData(), (size_t) sent[0].getRawDataSize(), out);
    check (decoded, "level change -> one single-program dump");
    check (decoded && ds::sysex::getValue (out, bd909, ds::ctlLevel) == 50, "dump carries 909 bass drum level 50");
    check (decoded && ds::sysex::getValue (out, sd808, ds::ctlTune) == 98, "dump keeps 808 snare tune");

    // The dump re-encodes byte for byte (flags and utility bytes kept).
    ds::sysex::Body original {};
    ds::sysex::decodeSingle (static_cast<const uint8_t*> (rev.getData()), rev.getSize(), original);
    const auto again = ds::sysex::encodeSingle (original);
    check (again.size() == rev.getSize() && std::memcmp (again.data(), rev.getData(), again.size()) == 0,
           "dump re-encodes identically");

    // Program library: the dump above came while program 25 was selected, so choosing program 3
    // (unknown) and then 25 again brings its sound back without sending anything but the program change.
    sent.clear();
    setParam (proc, ParamIDs::program, 3);
    for (int i = 0; i < 5; ++i)
        proc.runSenderTick();
    check (proc.lastProgramMissing.load() == 3, "unknown program reported");
    setParam (proc, DrumstationProcessor::paramId (sd808, ds::ctlTune), 10);
    juce::Thread::sleep (160);
    for (int i = 0; i < 50; ++i)
        proc.runSenderTick();
    sent.clear();
    setParam (proc, ParamIDs::program, 25);
    proc.runSenderTick();
    proc.applyIncomingForTest();
    juce::Thread::sleep (160);
    for (int i = 0; i < 50; ++i)
        proc.runSenderTick();
    check (proc.lastProgramMissing.load() < 0 && value (sd808, ds::ctlTune) == 98,
           "program 25 from the library: 808 snare tune back to 98");
    check (sent.size() == 1 && sent[0].isProgramChange(), "library recall sends only the program change");

    // All-programs dump: user programs 25-39 go into the library.
    juce::MemoryBlock all;
    juce::File (DRUMSTATION_TEST_DUMPS).getChildFile ("all-programs.syx").loadFileAsData (all);
    proc.receiveForTest (juce::MidiMessage (all.getData(), (int) all.getSize()));
    bool userKnown = true;
    for (int p = 25; p < 40; ++p)
        userKnown = userKnown && proc.hasProgramInLibrary (p);
    check (userKnown, "all-programs dump fills programs 25-39");

    // A new instance handed a default state (as Logic does) recalls nothing and holds level dumps
    // until the unit's sound is known; a saved state with a known sound is recalled.
    {
        std::vector<juce::MidiMessage> sent2;
        DrumstationProcessor fresh;
        fresh.stopSenderThreadForTest();
        fresh.setMidiOutputForTest ([&sent2] (const juce::MidiMessage& m) { sent2.push_back (m); });
        DrumstationProcessor defaults;
        juce::MemoryBlock defaultState;
        defaults.getStateInformation (defaultState);
        fresh.setStateInformation (defaultState.getData(), (int) defaultState.getSize());
        setParam (fresh, DrumstationProcessor::paramId (bd909, ds::ctlLevel), 40);
        juce::Thread::sleep (160);
        for (int i = 0; i < 100; ++i)
            fresh.runSenderTick();
        bool anyDump = false;
        for (const auto& m : sent2)
            anyDump = anyDump || m.isSysEx() || m.isProgramChange();
        check (! anyDump, "default state: no recall, level held (no dump, no program change)");

        juce::MemoryBlock knownState;
        proc.getStateInformation (knownState);   // proc has read a dump from the unit
        sent2.clear();
        fresh.setStateInformation (knownState.getData(), (int) knownState.getSize());
        for (int i = 0; i < 150; ++i)
        {
            fresh.runSenderTick();
            juce::Thread::sleep (2);
        }
        bool recalled = false;
        for (const auto& m : sent2)
            recalled = recalled || (m.isSysEx() && m.getRawDataSize() == ds::sysex::singleMessageSize);
        check (recalled, "saved state with the unit's sound is recalled (dump sent)");
    }

    std::printf ("%s\n", failures == 0 ? "all passed" : "FAILED");
    return failures == 0 ? 0 : 1;
}
