#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <deque>
#include "D10Map.h"

// Hardware editor for the Roland D-10, built like the other editors of the repo: an instrument with a
// silent output that opens the MIDI ports itself.
//
// The tone in edit is the Tone Temporary area of one part of the unit (Upper or Lower in Performance
// mode, part 1-8 in Multi Timbral mode). Every tone parameter is a host parameter; a change goes to the
// unit as one DT1 of one byte, which the unit plays at once without touching its memory. GET reads the
// tone (and the patch in Performance mode) with RQ1; nothing at all is sent until GET or SEND.
class D10Processor : public juce::AudioProcessor,
                     public juce::ChangeBroadcaster,
                     private juce::Timer,
                     private juce::HighResolutionTimer,
                     private juce::MidiInputCallback
{
public:
    D10Processor();
    ~D10Processor() override;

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

    juce::AudioProcessorValueTreeState apvts;

    // Host parameter ids
    static juce::String commonId (int field) { return "c_" + juce::String (d10::commonFields()[(size_t) field].id); }
    static juce::String muteId (int partial) { return "mute" + juce::String (partial + 1); }
    static juce::String partialId (int partial, int field)
    {
        return "p" + juce::String (partial + 1) + "_" + juce::String (d10::partialFields()[(size_t) field].id);
    }

    // MIDI ports (message thread). An empty identifier closes the port.
    void setOutputPort (const juce::String& identifier);
    void setInputPort (const juce::String& identifier);
    bool isOutputOpen() const;
    bool isInputOpen() const;
    juce::String getOutputPortName() const;
    juce::String getInputPortName() const;

    int getUnitNumber() const { return unitCached.load(); }   // 17-32; the device ID is one less
    void setUnitNumber (int);
    enum Mode { performance = 0, multi = 1 };
    int getMode() const { return modeCached.load(); }
    void setMode (int);
    int getPart() const { return partCached.load(); }         // 0-7 (Performance: 0 = Upper, 1 = Lower)
    void setPart (int);

    // The tone as the parameters hold it, with its name.
    d10::Tone getTone() const;
    juce::String getToneName() const;
    void setToneName (const juce::String&);
    bool isSoundKnown() const { return soundKnown.load(); }   // read from the unit or sent to it

    // Patch of Performance mode, as last read (message thread).
    const d10::Patch& getPatch() const { return patch; }
    bool isPatchKnown() const { return patchKnown; }
    void setPatchValue (int offset, int value);

    // Actions (message thread)
    void requestGet();
    void sendToUnit();
    void undoEdits();                     // the tone as last read from the unit, sent again
    void writeTone (int slot);            // i01-i64: reads the slot first and keeps a copy, then Write Request
    void writePatch (int number);         // A11-B88, Performance mode only
    void requestBackup();
    // Last width of the editor window, kept between sessions.
    int getEditorWidth() { return appProperties.getUserSettings()->getIntValue ("editorWidth", 1480); }
    void setEditorWidth (int w) { appProperties.getUserSettings()->setValue ("editorWidth", w); }
    // System area (TUNE/FUNC): master tune, and in Multi Timbral reverb, partial reserve, level and pan of the parts.
    static constexpr int systemBytes = 0x32;
    enum SystemOffset { sysMasterTune = 0x00, sysReverbMode = 0x01, sysReverbTime = 0x02, sysReverbLevel = 0x03,
                        sysReserve = 0x04, sysLevel = 0x21, sysPan = 0x2A };
    void requestSystem();
    void setSystem (int offset, int value);   // sends it to the unit at once (DT1 to 10 00 xx)
    bool isSystemKnown() const { return systemKnown; }
    int getSystem (int offset) const { return offset >= 0 && offset < systemBytes ? systemData[(size_t) offset] : 0; }
    bool loadSyx (const juce::File&);
    bool saveSyx (const juce::File&) const;
    juce::File getDataFolder() const;
    // Tests keep their files (write copies, backups) in a temporary folder, never in Documents.
    static void setDataFolderForTest (const juce::File&);

    // Tones i01-i64 from the last backup (names only until loaded).
    struct UserTone { bool known = false; d10::Tone tone {}; };
    const std::array<UserTone, 64>& getUserTones() const { return userTones; }
    void loadUserTone (int slot);
    // Patches A11-B88 from the last backup; selectPatch sends one to the patch temporary area (the unit
    // loads its tones; nothing is written to memory) and reads the sound back.
    struct UserPatch { bool known = false; d10::Patch patch {}; };
    const std::array<UserPatch, 128>& getUserPatches() const { return userPatches; }
    void selectPatch (int number);
    // Timbres I-A11..I-B88 (Multi Timbral) from the last backup: 8 bytes, tone group/number and settings.
    struct UserTimbre { bool known = false; std::array<uint8_t, 8> data {}; };
    const std::array<UserTimbre, 128>& getUserTimbres() const { return userTimbres; }
    void selectTimbre (int number);
    // A tone from anywhere (a bank file, the library): into the part in edit, sent if the sound is known.
    void loadTone (const d10::Tone&, const juce::String& label);
    // The tones of a .syx bank: tone memory i01-i64 (D-10/D-20/D-110 dumps, MT-32 timbre banks) or the
    // tone temporary areas (single tones). Empty if the file holds no complete tone.
    struct BankTone { juce::String ref; d10::Tone tone {}; };
    static std::vector<BankTone> readBank (const juce::File&);

    juce::String takeStatus();
    std::atomic<bool> midiInActivity { false }, midiOutActivity { false };

    // For tests.
    void stopSenderThreadForTest() { juce::HighResolutionTimer::stopTimer(); }
    void runSenderTick (double nowMs) { senderTick (nowMs); }
    void setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink);
    void receiveForTest (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }
    void applyIncomingForTest() { timerCallback(); }
    void setNowForTest (double ms) { testNowMs = ms; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void hiResTimerCallback() override { senderTick (juce::Time::getMillisecondCounterHiRes()); }
    void senderTick (double nowMs);
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void send (const juce::MidiMessage&);
    void queue (const d10::sysex::Bytes&);
    void queueTone (const d10::Tone&);
    void handle (const d10::sysex::Parsed&, const juce::MemoryBlock& raw);
    void applyTone (const d10::Tone&);    // parameters from an image, without echoing it to the unit
    d10::Tone toneFromParams() const;
    void status (const juce::String&);
    double now() const;
    int device() const { return unitCached.load() - 1; }
    static bool isHostedByValidator();
    void openPortsFromState();
    void rememberSettings();
    void finishBackup();
    void nextBackupRequest (double nowMs);
    void continueWrite();
    void storeImages();

    std::vector<std::atomic<float>*> commonValues, muteValues;
    std::vector<std::vector<std::atomic<float>*>> partialValues;

    // Name bytes (not a host parameter) and what was last sent / read.
    std::array<char, d10::toneNameLength> nameChars {};
    mutable juce::SpinLock imageLock;
    d10::Tone lastSent {}, lastRead {}, toneBase {};
    std::array<d10::Tone, 8> partUndo {}, partLeft {};   // per part: UNDO reference and state when left
    std::array<bool, 8> partHasUndo {};
    std::atomic<bool> soundKnown { false }, applying { false };
    d10::Patch patch {};
    bool patchKnown = false;

    std::atomic<int> unitCached { 17 }, modeCached { 0 }, partCached { 0 };

    // GET
    int pendingToneBytes = 0;
    bool waitingTone = false, waitingPatch = false;
    double getStartedMs = 0.0, regetAtMs = 0.0;
    d10::Tone incomingTone {};
    std::vector<bool> toneHave;
    std::array<uint8_t, systemBytes> systemData {};
    std::vector<bool> systemHave = std::vector<bool> ((size_t) systemBytes, false);
    bool systemKnown = false;

    // Write
    struct Write
    {
        enum Stage { idle, reading, writing } stage = idle;
        bool isPatch = false;
        int target = 0;
        double startedMs = 0.0;
        std::vector<d10::sysex::Bytes> before;
    } write;

    // Backup
    // Backup: one request at a time, the next one after the answer to the previous has ended (the D-10
    // ignores a request that arrives while it is still sending).
    struct Backup
    {
        bool active = false;
        double startedMs = 0.0, lastMs = 0.0, requestMs = 0.0;
        bool answered = false;
        size_t next = 0;
        std::vector<d10::sysex::Bytes> requests, messages;
    } backup;
    std::array<UserTone, 64> userTones {};
    std::array<UserPatch, 128> userPatches {};
    std::array<UserTimbre, 128> userTimbres {};
    void readUserBanks (const std::vector<d10::sysex::Bytes>&);

    juce::CriticalSection queueLock;
    std::deque<d10::sysex::Bytes> outQueue;
    double nextSendMs = 0.0;
    static constexpr double gapMs = 20.0;

    juce::CriticalSection inLock;
    std::vector<juce::MemoryBlock> incoming;
    juce::StringArray statusQueue;

    juce::SpinLock portLock;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::unique_ptr<juce::MidiInput> midiIn;
    juce::String outPortId, outPortName, inPortId, inPortName;
    std::function<void (const juce::MidiMessage&)> testSink;
    double testNowMs = -1.0;

    juce::ApplicationProperties appProperties;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (D10Processor)
};
