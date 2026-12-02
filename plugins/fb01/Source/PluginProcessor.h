#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <deque>
#include "Fb01Sysex.h"

// Editor state saved with the project that is not a host parameter.
namespace StateIDs
{
inline constexpr const char* outPort      = "outPort";
inline constexpr const char* outPortName  = "outPortName";
inline constexpr const char* inPort       = "inPort";
inline constexpr const char* inPortName   = "inPortName";
inline constexpr const char* sysChannel   = "sysChannel";    // 1-16, SYSTEM SET UP > System Channel
inline constexpr const char* instrument   = "instrument";    // 0-7, the instrument whose voice is edited
inline constexpr const char* recallOnLoad = "recallOnLoad";
inline constexpr const char* soundKnown   = "soundKnown";    // the saved voice came from the unit or was sent to it
inline constexpr const char* voiceImage   = "voiceImage";    // 64 bytes as hex: keeps reserved bytes and the name
inline constexpr const char* configImage  = "configImage";   // 160 bytes as hex
inline constexpr const char* configKnown  = "configKnown";
} // namespace StateIDs

// Hardware editor for the Yamaha FB-01, built like the other editors of the repo: an instrument with a
// silent output that opens the MIDI ports itself. Every voice parameter is a host parameter; a change goes
// to the unit as a single-parameter SysEx for the instrument being edited, so it is heard at once and no
// memory is touched. GET reads the instrument's voice and the current configuration; SEND writes the whole
// voice to the instrument. Messages are paced: the FB-01 loses data when SysEx arrives too densely.
class Fb01Processor : public juce::AudioProcessor,
                      private juce::Timer,
                      private juce::HighResolutionTimer,
                      private juce::MidiInputCallback
{
public:
    Fb01Processor();
    ~Fb01Processor() override;

    void prepareToPlay (double, int) override {}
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

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // MIDI ports (message thread). An empty identifier closes the port.
    void setOutputPort (const juce::String& identifier);
    void setInputPort (const juce::String& identifier);
    bool isOutputOpen() const;
    bool isInputOpen() const;

    int getSysChannel() const { return sysChannelCached.load(); }       // 1-16
    void setSysChannel (int);
    int getInstrument() const { return instrumentCached.load(); }       // 0-7
    void setInstrument (int);

    // Voice (message thread).
    fb::Voice currentVoice() const;
    juce::String getVoiceName() const;
    void setVoiceName (const juce::String&);
    void applyVoice (const fb::Voice&, bool sendToUnit);    // sets every parameter from a voice image

    // Configuration (message thread): the copy last read from the unit or edited here.
    fb::Config getConfig() const;
    bool isConfigKnown() const { return configKnown.load(); }
    void setInstrumentParameter (int instrument, int parameter, int value);   // updates the copy and the unit
    void selectVoice (int instrument, int bank, int voice);                  // instrument plays bank/voice, then GET
    void selectConfiguration (int number);                                   // 0-19
    void setMemoryProtect (bool on);

    void requestGet();        // the edited instrument's voice and the current configuration
    void requestSendAll();    // the whole voice to the instrument
    void requestIdentify();
    void requestBackup();     // RAM banks 1-2 and all configurations, written to a dated folder
    juce::File getBackupFolder() const;

    // RAM banks read from the unit (bank 1-2), for the library menu. Until the unit is read in this
    // instance they come from the newest backup on disk; getBankSource says which.
    std::vector<fb::Voice> getBank (int bank) const;
    juce::String getBankSource (int bank) const;

    // STORE: writes the edited voice into slot 0-47 of RAM bank 0-1 on the unit. The bank is read again
    // first (so nothing changed on the unit is lost), saved to Documents/FB-01 Editor/Before store,
    // and sent back with the one slot replaced, between memory protect OFF and ON.
    bool requestStore (int bank, int slot, juce::String& message);
    bool isStoreBusy() const { return store.stage != Store::idle; }

    // Preset library: .syx voices and banks in Documents/FB-01 Editor/Voices, plus the RAM banks.
    struct LibraryGroup { juce::String name; std::vector<fb::Voice> voices; };
    juce::File getLibraryFolder() const;
    std::vector<LibraryGroup> scanLibrary() const;
    void loadPreset (const fb::Voice&);                          // to the panel and, if a port is open, the instrument
    bool saveToLibrary (const juce::String& name, juce::File& written);

    bool importSysex (const juce::MemoryBlock&, juce::String& message, const juce::String& fileName = {});   // a .syx file (voice or bank)
    juce::MemoryBlock exportVoiceSysex() const;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<bool> soundKnown { false };
    std::atomic<bool> midiInActivity { false }, midiOutActivity { false };
    std::atomic<int> voicesReceived { 0 }, acks { 0 }, naks { 0 }, cancels { 0 };
    std::atomic<bool> unitAnswered { false };

    juce::String takeStatus();   // message thread: the latest event worth showing

    // For tests.
    void stopSenderThreadForTest() { juce::HighResolutionTimer::stopTimer(); }
    void runSenderTick (double nowMs) { senderTick (nowMs); }
    void setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink);
    void receiveForTest (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }
    void applyIncomingForTest() { timerCallback(); }
    void setSendGapsForTest (double param, double other) { paramGapMs = param; minGapMs = other; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void hiResTimerCallback() override { senderTick (juce::Time::getMillisecondCounterHiRes()); }
    void senderTick (double nowMs);
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void send (const juce::MidiMessage&);
    void queue (const fb::sysex::Bytes&, bool coalesce = true);
    fb::Voice voiceFromParams() const;
    void storeImages();
    static bool isHostedByValidator();
    void openPortsFromState();
    void rememberPortsAsDefault();
    void writeBackupIfComplete();
    void continueStore (const fb::sysex::Parsed& bank, const juce::MemoryBlock& raw);
    void loadBanksFromLatestBackup();

    std::array<std::atomic<float>*, fb::numParams> values {};
    std::array<juce::RangedAudioParameter*, fb::numParams> params {};

    mutable juce::SpinLock imageLock;
    fb::Voice baseVoice = fb::initVoice();    // reserved bytes, user code, name
    fb::Voice lastSent = fb::initVoice();     // what the unit's instrument holds, as far as the editor knows
    fb::Config config = fb::defaultConfig();
    std::atomic<bool> configKnown { false };

    juce::CriticalSection queueLock;
    std::deque<fb::sysex::Bytes> outQueue;
    double nextSendMs = 0.0;
    double paramGapMs = 12.0, minGapMs = 30.0;

    std::atomic<bool> resyncRequested { false }, sendAllRequested { false };
    std::atomic<int> incomingPending { 0 };   // parsed dumps waiting for the message thread

    juce::CriticalSection inLock;
    std::vector<fb::sysex::Parsed> incoming;
    std::vector<juce::MemoryBlock> incomingRaw;
    std::array<std::vector<fb::Voice>, 2> ramBanks;
    std::array<juce::String, 2> ramBankSource;
    std::vector<fb::Voice> fileBank;
    juce::String fileBankName;

    struct Store
    {
        enum Stage { idle, reading, writing } stage = idle;
        int bank = 0, slot = 0;
        fb::Voice voice {};
        double startedMs = 0.0;
    };
    Store store;

    struct Backup { bool active = false; juce::MemoryBlock bank1, bank2, configs; };
    Backup backup;
    juce::StringArray statusQueue;

    std::atomic<int> sysChannelCached { 1 }, instrumentCached { 0 };

    juce::SpinLock portLock;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::unique_ptr<juce::MidiInput> midiIn;
    std::function<void (const juce::MidiMessage&)> testSink;

    juce::ApplicationProperties appProperties;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Fb01Processor)
};
