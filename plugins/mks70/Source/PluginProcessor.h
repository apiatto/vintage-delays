#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <deque>
#include "Mks70Map.h"

// Editor state saved with the project that is not a host parameter.
namespace StateIDs
{
inline constexpr const char* outPort      = "outPort";
inline constexpr const char* outPortName  = "outPortName";
inline constexpr const char* inPort       = "inPort";
inline constexpr const char* inPortName   = "inPortName";
inline constexpr const char* channelA     = "channelA";      // 1-16, MIDI menu 13 (upper / tone A)
inline constexpr const char* channelB     = "channelB";      // 1-16, MIDI menu 14 (lower / tone B)
inline constexpr const char* controlCh    = "controlCh";     // 1-16, MIDI menu 15: the SysEx channel
inline constexpr const char* patchNumber  = "patchNumber";   // 0-63 internal A1-H8, 64-127 cartridge
inline constexpr const char* target       = "target";        // 0 = tone A, 1 = tone B, 2 = both
inline constexpr const char* recallOnLoad = "recallOnLoad";
inline constexpr const char* soundKnown   = "soundKnown";
inline constexpr const char* toneAImage   = "toneAImage";    // 59 bytes as hex (keeps the name)
inline constexpr const char* toneBImage   = "toneBImage";
inline constexpr const char* patchImage   = "patchImage";    // 53 bytes as hex
} // namespace StateIDs

// Hardware editor for the Roland MKS-70 with the Vecoven 3.x firmware, built like the other editors of
// the repo: an instrument with a silent output that opens the MIDI ports itself. Every tone parameter
// (for tone A and tone B) and every patch parameter is a host parameter; a change goes to the unit as an
// IPR message, so it is heard at once and no memory is touched. The unit has no dump request: the editor
// follows what the MKS-70 sends (APR when a patch is selected, IPR when its panel is used, the bulk dump
// started from its WRITE menu). Selecting a patch from the editor sends a Program Change on the control
// channel and reads back the APR messages.
class Mks70Processor : public juce::AudioProcessor,
                       private juce::Timer,
                       private juce::HighResolutionTimer,
                       private juce::MidiInputCallback
{
public:
    Mks70Processor();
    ~Mks70Processor() override;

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

    int getChannel (int which) const;            // 0 = A, 1 = B, 2 = control; 1-16
    void setChannel (int which, int channel);
    int getPatchNumber() const { return patchNumberCached.load(); }
    int getTarget() const { return targetCached.load(); }
    void setTarget (int t);

    static juce::String toneParamId (int tone, int field);   // "a_cutoff", "b_cutoff"
    static juce::String patchParamId (int field);            // "p_keyMode"

    // Images (message thread).
    mks::Tone getTone (int tone) const;
    mks::Patch getPatch() const;
    juce::String getToneName (int tone) const;
    juce::String getPatchName() const;
    void setToneName (int tone, const juce::String&);
    void setPatchName (const juce::String&);
    void applyTone (int tone, const mks::Tone&, bool sendToUnit);
    void applyPatch (const mks::Patch&, bool sendToUnit);

    void selectPatch (int number);   // Program Change on the control channel; the unit answers with APRs
    void requestGet();               // the same for the current patch number
    void requestSendAll();           // patch APR, then both tone APRs
    void startBackup();              // listens for the bulk dump started on the unit
    bool isBackupListening() const { return backup.listening; }
    juce::File getDataFolder() const;

    // Tones of the latest bulk dump (backup or loaded file), for the PRESETS menu.
    struct ToneEntry { juce::String label; mks::Tone tone; };
    std::vector<ToneEntry> getToneLibrary() const;
    juce::String getToneLibrarySource() const;

    // Bulk dumps (bank files, backups) in Documents/MKS-70 Editor and its subfolders.
    struct Bank
    {
        juce::String name;
        juce::File file;
        std::array<bool, 64> patchValid {};
        std::array<mks::Patch, 64> patches {};
        std::array<bool, 50> toneValid {};
        std::array<mks::Tone, 50> tones {};
    };
    static bool readBank (const juce::MemoryBlock&, Bank&);
    std::vector<Bank> findBanks() const;
    // Loads patch `index` of a bank with its tones (user tones 1-50 come from the same bank) and sends
    // it to the unit. Returns a line for the status bar.
    juce::String loadBankPatch (const Bank&, int index);

    bool importSysex (const juce::MemoryBlock&, juce::String& message, const juce::String& fileName = {});
    juce::MemoryBlock exportSysex() const;   // patch APR + tone A APR + tone B APR

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<bool> soundKnown { false };
    std::atomic<bool> midiInActivity { false }, midiOutActivity { false };
    std::atomic<int> aprsReceived { 0 }, iprsReceived { 0 };
    std::atomic<bool> unitAnswered { false };

    juce::String takeStatus();       // message thread: the latest event worth showing
    juce::String getLastChange() const;   // "VCF CUTOFF  72", for the display

    // For tests.
    void stopSenderThreadForTest() { juce::HighResolutionTimer::stopTimer(); }
    void runSenderTick (double nowMs) { senderTick (nowMs); }
    void setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink);
    void receiveForTest (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }
    void applyIncomingForTest() { timerCallback(); }
    void finishBackupForTest() { backup.lastMs = 0.0; timerCallback(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void hiResTimerCallback() override { senderTick (juce::Time::getMillisecondCounterHiRes()); }
    void senderTick (double nowMs);
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void send (const juce::MidiMessage&);
    void queue (const mks::sysex::Bytes&);
    mks::Tone toneFromParams (int tone) const;
    mks::Patch patchFromParams() const;
    void setParamsFromImages();
    void storeImages();
    static bool isHostedByValidator();
    void openPortsFromState();
    void rememberSettings();
    void finishBackup();
    void loadToneLibraryFromLatestBackup();
    void parseBulk (const juce::MemoryBlock&, std::vector<ToneEntry>& tones, int& patches) const;
    void noteChange (const juce::String&);

    std::array<std::array<std::atomic<float>*, mks::numToneFields>, 2> toneValues {};
    std::array<std::array<juce::RangedAudioParameter*, mks::numToneFields>, 2> toneParams {};
    std::array<std::atomic<float>*, mks::numPatchFields> patchValues {};
    std::array<juce::RangedAudioParameter*, mks::numPatchFields> patchParams {};

    mutable juce::SpinLock imageLock;
    std::array<mks::Tone, 2> baseTone { mks::initTone(), mks::initTone() };   // names and unused bytes
    mks::Patch basePatch = mks::initPatch();
    std::array<mks::Tone, 2> lastSentTone { mks::initTone(), mks::initTone() };   // what the unit holds, as far as known
    mks::Patch lastSentPatch = mks::initPatch();

    juce::CriticalSection queueLock;
    std::deque<mks::sysex::Bytes> outQueue;
    double nextSendMs = 0.0;
    double paramGapMs = 8.0, minGapMs = 25.0;

    std::atomic<bool> resyncRequested { false }, sendAllRequested { false };
    std::atomic<int> incomingPending { 0 };
    // After a patch APR the unit loads both tones from its own memory and reports them (tone number +
    // tone APR, menu 22). Tone APRs queued behind the patch wait for that report, or they are overwritten.
    std::atomic<int> awaitingToneReplies { 0 };
    double holdUntilMs = 0.0;
    static constexpr double patchReplyTimeoutMs = 600.0;
    bool toneAprQueued (int tone) const;

    juce::CriticalSection inLock;
    std::vector<mks::sysex::Parsed> incoming;
    std::vector<juce::MemoryBlock> incomingRaw;
    std::vector<ToneEntry> toneLibrary;
    juce::String toneLibrarySource;
    juce::StringArray statusQueue;
    juce::String lastChange;

    struct Backup { bool listening = false; juce::MemoryBlock data; int messages = 0; double startMs = 0.0, lastMs = 0.0; };
    Backup backup;

    std::array<std::atomic<int>, 3> channelsCached;
    std::atomic<int> patchNumberCached { 0 }, targetCached { 0 };

    juce::SpinLock portLock;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::unique_ptr<juce::MidiInput> midiIn;
    std::function<void (const juce::MidiMessage&)> testSink;

    juce::ApplicationProperties appProperties;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Mks70Processor)
};
