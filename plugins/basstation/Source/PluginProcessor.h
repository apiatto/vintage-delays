#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include "BassstationMap.h"
#include "BassstationSysex.h"

namespace ParamIDs
{
inline constexpr const char* program = "program";
} // namespace ParamIDs

// Editor state saved with the project that is not a host parameter.
namespace StateIDs
{
inline constexpr const char* outPort      = "outPort";
inline constexpr const char* outPortName  = "outPortName";
inline constexpr const char* inPort       = "inPort";
inline constexpr const char* inPortName   = "inPortName";
inline constexpr const char* rxChannel    = "rxChannel";    // channel the BassStation receives on (we send on it)
inline constexpr const char* txChannel    = "txChannel";    // channel the BassStation transmits on (we listen on it)
inline constexpr const char* recallOnLoad = "recallOnLoad";
inline constexpr const char* envSelect    = "envSelect";    // ENVELOPE switch: 0 = 1, 1 = 2, 2 = 1&2
inline constexpr const char* oscSelect    = "oscSelect";    // OSCILLATOR switch of the mod/sync section: 0 = 1, 1 = 2
inline constexpr const char* dumpBody     = "dumpBody";
inline constexpr const char* soundKnown   = "soundKnown";   // the saved sound came from the unit or was sent to it
inline constexpr const char* clockOut     = "clockOut";     // send MIDI clock from the host tempo (LFO sync)     // last program dump (hex): keeps the bytes not decoded yet
} // namespace StateIDs

// Hardware editor for the Novation BassStation Rack, built like the Drumstation Editor: an instrument
// with a silent output that opens the MIDI ports itself. Every panel control is a host parameter, so the
// project remembers the whole sound. Filter and envelope knobs go to the unit as controllers (CC 105-118)
// and the unit's own knobs move them back without echo. The other parameters (oscillators, LFO, mixer,
// portamento, keypad functions) have no controller: they will be sent as a single-program SysEx dump into
// the unit's edit buffer: when one changes, the whole program goes out as a single-program SysEx dump
// (with WRITE on PROTECT the unit only loads it into its edit buffer). A dump sent from the unit's panel
// (MODE > SAVE, Sr, +) sets every parameter.
// Notes played on the host track go to the BassStation on its receive channel.
class BassstationProcessor : public juce::AudioProcessor,
                             private juce::Timer,
                             private juce::HighResolutionTimer,
                             private juce::MidiInputCallback
{
public:
    BassstationProcessor();
    ~BassstationProcessor() override;

    void prepareToPlay (double, int) override { clockWasPlaying = false; clockBlock.ensureSize (256); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // The unit's 100 programs, also offered to the host as presets.
    int getNumPrograms() override { return bs::numPrograms; }
    int getCurrentProgram() override;
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override;   // user programs 40-99 only

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // MIDI ports (message thread). An empty identifier closes the port.
    void setOutputPort (const juce::String& identifier);
    void setInputPort (const juce::String& identifier);
    bool isOutputOpen() const;
    bool isInputOpen() const;

    int getRxChannel() const { return rxChannelCached.load(); }
    int getTxChannel() const { return txChannelCached.load(); }
    void setRxChannel (int);
    void setTxChannel (int);

    void requestSendAll();                 // program change, then volume and every controller
    void requestAudition();                // a short C2 on the receive channel

    // Applies the first single-program dump found in a .syx file and sends it to the unit.
    bool loadDumpFile (const juce::MemoryBlock&);
    // The editor's sound as a single-program dump message (F0 ... F7).
    juce::MemoryBlock currentDumpMessage();
    std::atomic<int> dumpsApplied { 0 }, dumpsSent { 0 };

    // SysEx received from the BassStation since the last save, for SAVE DUMP .SYX.
    std::atomic<int> sysexReceived { 0 };
    juce::MemoryBlock takeReceivedSysex();

    juce::AudioProcessorValueTreeState apvts;
    // Envelope (1 or 2) whose knob the unit last sent, so the panel can follow the unit's ENVELOPE switch; 0 = none.
    // After a program change the unit plays its stored program, which the plugin does not know until the unit
    // sends a dump: until then a dump from the plugin would overwrite that program's oscillator, LFO and filter
    // settings with stale values, so dumps are held back. A new instance starts the same way: its default
    // values are not the unit's sound.
    std::atomic<bool> unitProgramUnknown { true };
    // The plugin's sound is a real one (read from the unit or sent to it), so a project may recall it on load.
    std::atomic<bool> soundKnown { false };
    std::atomic<int> lastIncomingEnvelope { 0 };
    std::atomic<bool> midiInActivity { false }, midiOutActivity { false };

    // For tests.
    void stopSenderThreadForTest() { juce::HighResolutionTimer::stopTimer(); }
    void runSenderTick() { hiResTimerCallback(); }
    void setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink);
    void receiveForTest (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }
    void applyIncomingForTest() { timerCallback(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void hiResTimerCallback() override;
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    // MIDI clock from the host transport: 24 ticks per quarter note, Start/Continue/Stop.
    void sendClock (const juce::AudioPlayHead::PositionInfo&, int numSamples);
    bool clockWasPlaying = false;
    double nextTickPpq = 0.0, anchorPpq = 0.0, anchorMs = 0.0, anchorBpm = 120.0;
    juce::MidiBuffer clockBlock;
    void send (const juce::MidiMessage&);
    void markAllSent();
    static bool isHostedByValidator();
    void openPortsFromState();
    void rememberPortsAsDefault();
    void applyDump (const bs::sysex::Body&);       // any thread
    bs::sysex::Body currentBody();
    void storeBodyInState();

    struct Slot
    {
        std::atomic<float>* value = nullptr;
        juce::RangedAudioParameter* param = nullptr;
    };

    std::array<Slot, 128> byController {};
    std::array<std::atomic<int>, 128> lastSent, pendingIncoming;
    std::atomic<int> lastProgramSent { -1 }, pendingIncomingProgram { -1 };

    // Parameters stored in the program dump, by location; the ones without a controller trigger a dump.
    std::array<Slot, bs::sysex::numLocations> located {};
    std::array<int, bs::sysex::numLocations> locatedCc {};
    std::array<std::atomic<int>, bs::sysex::numLocations> lastDumped, pendingIncomingLocated;
    std::atomic<bool> dumpRequested { false }, bodyChanged { false };
    bool resendControllers = false;   // SEND TO UNIT: controllers follow the dump (sender thread only)
    double nextDumpAtMs = 0.0;
    juce::SpinLock bodyLock;
    bs::sysex::Body body = bs::sysex::defaultBody();

    std::atomic<bool> sendAllRequested { false }, resyncRequested { false }, auditionRequested { false };
    int auditionNoteOn = -1;
    double auditionOffAtMs = 0.0, holdOffUntilMs = 0.0;

    std::atomic<int> rxChannelCached { bs::defaultChannel }, txChannelCached { bs::defaultTxChannel };

    juce::CriticalSection sysexLock;
    juce::MemoryBlock sysexLog;

    juce::SpinLock portLock;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::unique_ptr<juce::MidiInput> midiIn;
    std::function<void (const juce::MidiMessage&)> testSink;

    juce::ApplicationProperties appProperties;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassstationProcessor)
};
