// MIDI behaviour of the BassStation Editor, without hardware: the output port is replaced by a sink.
// Run it in CI or the cloud, not on the studio Mac: the processor opens the saved ports and settings.
#include "../Source/PluginProcessor.h"
#include <cstdio>
#include <cstring>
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

    // A new instance does not know the unit's sound: no dump until it does.
    setParam (proc, "lfoSpeed", 10);
    setParam (proc, "osc2Range", 2);
    for (int i = 0; i < 20; ++i)
        proc.runSenderTick();
    {
        bool dumped = false;
        for (auto& m : sent) dumped = dumped || m.isSysEx();
        check (proc.unitProgramUnknown.load() && ! dumped, "new instance: no dump before the unit's sound is known");
    }
    sent.clear();

    // A parameter without a controller sends the whole program as one dump.
    proc.unitProgramUnknown = false;   // as after the unit's dump
    proc.runSenderTick();
    {
        bs::sysex::Body b;
        const bool ok = sent.size() == 1 && sent[0].isSysEx()
                     && bs::sysex::decodeSingle (sent[0].getRawData(), (size_t) sent[0].getRawDataSize(), b);
        check (ok && b[7] == 20 && ((b[32] >> 5) & 3) == 2 && b[9] == 60,
               "LFO speed + OSC2 range -> one 76-byte dump with speed, range and the filter frequency");
    }
    sent.clear();
    proc.runSenderTick();
    check (sent.empty(), "no second dump without changes");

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
    bool hasDump = false;
    for (const auto& m : sent)
        hasDump = hasDump || m.isSysEx();
    check (programFirst && sentCcs == ccs && hasDump, "SEND TO UNIT: program change, program dump and all 14 controllers");
    sent.clear();

    // Dump format: a captured dump decodes and encodes back to the same bytes.
    {
        juce::MemoryBlock file;
        juce::File (BASSSTATION_TEST_DUMPS).getChildFile ("capture-01.syx").loadFileAsData (file);
        bs::sysex::Body b;
        const bool ok = bs::sysex::decodeSingle ((const uint8_t*) file.getData(), file.getSize(), b);
        const auto again = bs::sysex::encodeSingle (b);
        check (ok && again.size() == file.getSize() && std::memcmp (again.data(), file.getData(), again.size()) == 0,
               "captured dump decodes and re-encodes byte for byte");

        // From the unit: every parameter follows, nothing is echoed.
        sent.clear();
        proc.receiveForTest (juce::MidiMessage (file.getData(), (int) file.getSize()));
        proc.applyIncomingForTest();
        for (int i = 0; i < 50; ++i)
            proc.runSenderTick();
        check (getParam (proc, "lfoSpeed") == 0x9E / 2 && getParam (proc, "filterRes") == 0x50 / 2
                   && getParam (proc, "trigger") == 2 && getParam (proc, "lfoShape") == 1,
               "dump from the unit sets speed, resonance, triggering (multi), LFO shape (tri)");
        check (sent.empty(), "dump from the unit is not echoed");

        // Round trip through the parameters keeps the undecoded bytes.
        const auto out = proc.currentDumpMessage();
        check (out.getSize() == file.getSize() && std::memcmp (out.getData(), file.getData(), out.getSize()) == 0,
               "editor dump after reading = unit dump, byte for byte");
        proc.takeReceivedSysex();
    }

    // capture-67 (29/11): switches and utility values read off the unit's panel.
    {
        juce::MemoryBlock file;
        juce::File (BASSSTATION_TEST_DUMPS).getChildFile ("capture-67.syx").loadFileAsData (file);
        proc.receiveForTest (juce::MidiMessage (file.getData(), (int) file.getSize()));
        proc.applyIncomingForTest();
        for (int i = 0; i < 50; ++i)
            proc.runSenderTick();
        check (getParam (proc, "osc1Wave") == 0 && getParam (proc, "osc2Wave") == 1
                   && getParam (proc, "filterModSrc") == 1 && getParam (proc, "filterSlope") == 0
                   && getParam (proc, "lfoShape") == 0,
               "capture-67: OSC1 saw, OSC2 pulse, filter mod Env 2, 12 dB, LFO random");
        check (getParam (proc, "atFilter") == 6 && getParam (proc, "bthFilter") == 3
                   && getParam (proc, "atEgBias") == 3 && getParam (proc, "bthEgBias") == 3
                   && getParam (proc, "bthPitch") == 0 && getParam (proc, "lfoClock") == 0,
               "capture-67: AF 6, bF 3, AE 3, bE 3, bP 0, LF off");

        // Moving OSC2 RANGE from the plugin sends a dump that differs from the unit's only in that field.
        sent.clear();
        juce::Thread::sleep (150);   // dumps are spaced at least 100 ms
        setParam (proc, "osc2Range", 3);
        for (int i = 0; i < 100; ++i)
            proc.runSenderTick();
        bs::sysex::Body before, after;
        bs::sysex::decodeSingle ((const uint8_t*) file.getData(), file.getSize(), before);
        bool gotDump = false;
        int ccs = 0;
        for (auto& m : sent)
        {
            if (m.isSysEx() && bs::sysex::decodeSingle (m.getRawData(), (size_t) m.getRawDataSize(), after))
                gotDump = true;
            if (m.isController())
                ++ccs;
        }
        int diffs = 0;
        for (size_t i = 0; i < before.size(); ++i)
            diffs += before[i] != after[i] ? 1 : 0;
        check (gotDump && ccs == 0 && diffs == 1 && after[32] == ((before[32] & ~0x60) | 0x60),
               "OSC2 range from the plugin: dump changes only the range bits, no CC");
        setParam (proc, "osc2Range", 1);
        for (int i = 0; i < 100; ++i)
            proc.runSenderTick();

        // After a program change on the unit the plugin does not know the new sound: no dump until the unit sends one.
        proc.receiveForTest (juce::MidiMessage::programChange (proc.getTxChannel(), 12));
        proc.applyIncomingForTest();
        juce::Thread::sleep (450);
        for (int i = 0; i < 20; ++i)
            proc.runSenderTick();
        sent.clear();
        setParam (proc, "osc2Range", 0);
        for (int i = 0; i < 100; ++i)
            proc.runSenderTick();
        bool dumped = false;
        for (auto& m : sent) dumped = dumped || m.isSysEx();
        check (proc.unitProgramUnknown.load() && ! dumped, "after a program change on the unit, dumps wait for the unit's sound");
        proc.receiveForTest (juce::MidiMessage (file.getData(), (int) file.getSize()));
        proc.applyIncomingForTest();
        check (! proc.unitProgramUnknown.load(), "the unit's dump clears the wait");
        for (int i = 0; i < 100; ++i)
            proc.runSenderTick();
        sent.clear();
        proc.takeReceivedSysex();
    }

    // Loading a state: a default one (Logic gives one to a new instance) sends nothing; a real sound is recalled.
    {
        BassstationProcessor fresh;
        fresh.stopSenderThreadForTest();
        std::vector<juce::MidiMessage> out;
        fresh.setMidiOutputForTest ([&out] (const juce::MidiMessage& m) { out.push_back (m); });
        juce::MemoryBlock defaults;
        fresh.getStateInformation (defaults);
        fresh.setStateInformation (defaults.getData(), (int) defaults.getSize());
        for (int i = 0; i < 50; ++i)
            fresh.runSenderTick();
        check (out.empty() && fresh.unitProgramUnknown.load(), "default state on load: nothing sent to the unit");

        juce::MemoryBlock withSound;
        proc.getStateInformation (withSound);   // proc has read the unit's dump
        fresh.setStateInformation (withSound.getData(), (int) withSound.getSize());
        for (int i = 0; i < 200; ++i)
        {
            fresh.runSenderTick();
            juce::Thread::sleep (1);
        }
        bool dumped = false;
        for (auto& m : out) dumped = dumped || m.isSysEx();
        check (dumped && ! fresh.unitProgramUnknown.load(), "saved sound on load: recalled to the unit");
    }

    // MIDI clock from the host transport (LFO sync).
    {
        struct FakePlayHead : juce::AudioPlayHead
        {
            double ppq = 0.0; bool playing = true;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo p;
                p.setBpm (120.0);
                p.setPpqPosition (ppq);
                p.setIsPlaying (playing);
                return p;
            }
        } head;
        proc.setPlayHead (&head);
        proc.setRateAndBufferSizeDetails (48000.0, 480);
        proc.prepareToPlay (48000.0, 480);
        juce::AudioBuffer<float> audio (2, 480);
        juce::MidiBuffer midi;

        proc.apvts.state.setProperty (StateIDs::clockOut, false, nullptr);
        sent.clear();
        proc.processBlock (audio, midi);
        check (sent.empty(), "no clock while MIDI CLOCK OUT is off");

        proc.apvts.state.setProperty (StateIDs::clockOut, true, nullptr);
        sent.clear();
        for (int b = 0; b < 100; ++b)   // one second at 120 bpm = 2 quarters = 48 ticks
        {
            proc.processBlock (audio, midi);
            head.ppq += 480.0 / 48000.0 * 2.0;
        }
        int ticks = 0;
        for (auto& m : sent) ticks += m.isMidiClock() ? 1 : 0;
        check (! sent.empty() && sent.front().isMidiStart() && ticks == 48, "clock: Start, then 24 ticks per quarter");

        head.playing = false;
        sent.clear();
        proc.processBlock (audio, midi);
        check (sent.size() == 1 && sent.front().isMidiStop(), "clock: Stop when the host stops");

        head.playing = true; head.ppq = 8.0;
        sent.clear();
        proc.processBlock (audio, midi);
        check (sent.size() >= 2 && sent[0].isSongPositionPointer() && sent[0].getSongPositionPointerMidiBeat() == 32
                   && sent[1].isMidiContinue(), "clock: playing from bar 3 sends song position and Continue");
        proc.apvts.state.setProperty (StateIDs::clockOut, false, nullptr);
        proc.processBlock (audio, midi);
        proc.setPlayHead (nullptr);
        sent.clear();
    }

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
