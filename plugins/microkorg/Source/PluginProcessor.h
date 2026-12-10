#pragma once
#include <map>
#include <optional>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <deque>
#include "MkParams.h"

// Hardware editor for the Korg microKORG, built like the other editors of the repo: an instrument
// with a silent output that opens the MIDI ports itself.
//
// The plug-in keeps an image of the program in the unit's edit buffer. A knob the microKORG has on
// its panel goes out as its control change (or NRPN); everything else goes out as the whole program
// (Current Program Dump, 297 bytes), at most one every 250 ms while a control moves. The unit has no
// SysEx message for a single parameter.
//
// Against the freezes seen with other editors, everything passes through one queue on its own
// thread: bytes are paced at MIDI speed with a pause after each SysEx, a request waits for its answer
// before anything else goes out, a pending value is replaced rather than queued again, an NRPN is
// never split, and what the unit echoes back is not sent again. Host automation only marks a value
// as changed: the audio thread never builds or sends MIDI. Nothing goes out until GET or SEND.
class MkProcessor : public juce::AudioProcessor,
                    public juce::ChangeBroadcaster,
                    private juce::Timer,
                    private juce::HighResolutionTimer,
                    private juce::MidiInputCallback,
                    private juce::AudioProcessorValueTreeState::Listener
{
public:
    MkProcessor();
    ~MkProcessor() override;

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
    static int paramIndex (const juce::String& id);   // -1 if none
    int getValue (int paramIdx) const;
    void setValue (int paramIdx, int v);              // from the panel
    juce::String valueText (int paramIdx, int v) const;

    // MIDI ports and channel (message thread). An empty identifier closes the port.
    void setOutputPort (const juce::String& identifier);
    void setInputPort (const juce::String& identifier);
    bool isOutputOpen() const;
    bool isInputOpen() const;
    juce::String getOutputPortName() const { return outPortName; }
    juce::String getInputPortName() const { return inPortName; }
    int getChannel() const { return channel.load(); }   // 0-15
    void setChannel (int);
    bool getTotalRecall() const { return totalRecall; }
    void setTotalRecall (bool);
    bool getFollowProgramChange() const { return followProgramChange; }
    void setFollowProgramChange (bool);

    // Timbre on show (0/1); live edits of a timbre select it on the unit first.
    int getEditTimbre() const { return editTimbre.load(); }
    void setEditTimbre (int);

    mk::Program getProgram() const;
    juce::String getProgramName() const;
    void setProgramName (const juce::String&);
    bool isSoundKnown() const { return soundKnown.load(); }
    int getUnitProgram() const { return unitProgram.load(); }   // last program change seen, -1 unknown

    // Actions (message thread)
    void requestGet();
    void sendToUnit();
    void undoEdits();
    void requestBackup();
    void writeProgram (int slot);   // edit buffer into slot 0-127, after a confirmation in the panel
    enum class RandomScope { timbre, both, effects };
    void randomize (RandomScope, juce::Random&);
    bool isBusy() const { return busy.load(); }
    juce::String busyText() const;

    // Library: two banks of 128 programs on show in the BROWSER. Side 0 = the microKORG (the last
    // backup, or a bank file), side 1 = any bank file. Copies between them stay in memory until
    // SAVE BANK; only WRITE changes the unit.
    struct Library
    {
        std::array<mk::Program, mk::numPrograms> programs {};
        bool valid = false, modified = false;
        juce::String source;
        juce::File file;
    };
    const Library& getLibrary (int side = 0) const { return libs[(size_t) (side & 1)]; }
    int getLibraryRevision() const { return libraryRevision; }
    // The 128 programs of a bank file (4C or 50 dump, .syx or .mid), names filled in where missing.
    std::optional<std::array<mk::Program, mk::numPrograms>> readBank (const juce::File&);
    bool loadBank (const juce::File&, int side = 0);
    bool saveBank (const juce::File&, int side);       // as a Program Data Dump (4C)
    void copyProgram (const mk::Program&, int toSide, int toSlot);
    void auditionLibraryProgram (int slot, int side = 0);   // into the edit buffer (not written)
    void auditionProgram (const mk::Program&, const juce::String& where);
    juce::File getBankFolder() const { return getDataFolder().getChildFile ("Banks"); }
    // Folders shown in the bank menus besides Backups and Banks.
    static juce::Array<juce::File> auraBankFolders();
    juce::StringArray getExtraBankFolders();
    void setExtraBankFolders (const juce::StringArray&);
    bool saveProgramFile (const juce::File&) const;
    bool loadProgramFile (const juce::File&);
    juce::File getDataFolder() const;
    static void setDataFolderForTest (const juce::File&);
    static std::vector<mk::Bytes> readSysexFile (const juce::File&);
    // Names for programs the unit sends without one (12 spaces): taken from bank files with the
    // same sound (bytes 12-253). Searched in the data folder and in the AURA / Mystery Islands
    // preset folders (read only). Returns the number of names filled in.
    int fillMissingNames (mk::Program* programs, int count);
    static void addNameSearchFolderForTest (const juce::File&);

    // Global settings (table 6): the last read, empty until read. sendGlobal stores a whole Global
    // block in the unit (after a confirmation in the panel); SysEx reception stays enabled.
    const mk::Bytes& getGlobal() const { return global; }
    int getGlobalRevision() const { return globalRevision; }
    void readGlobal();
    bool sendGlobal (const mk::Bytes&);
    int getLiveCc (const mk::ParamDef& d) const { return liveCc (d); }
    int getTimbreSelectCc() const { return timbreCc.load(); }

    juce::String takeStatus();
    juce::StringArray getMonitor() const;
    std::atomic<bool> midiInActivity { false }, midiOutActivity { false };

    int getEditorScale100() { return appProperties.getUserSettings()->getIntValue ("editorScale", 100); }
    void setEditorScale100 (int s) { appProperties.getUserSettings()->setValue ("editorScale", s); }

    // For tests.
    void stopSenderThreadForTest() { juce::HighResolutionTimer::stopTimer(); }
    void runSenderTick (double nowMs) { senderTick (nowMs); }
    void setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink);
    void receiveForTest (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }
    void applyIncomingForTest() { timerCallback(); }
    void setNowForTest (double ms) { testNowMs = ms; }
    size_t queuedForTest() const { const juce::ScopedLock sl (queueLock); return outQueue.size(); }

    static constexpr double dumpDebounceMs = 150.0, dumpMinIntervalMs = 250.0;
    static constexpr double msPerByte = 0.32;     // 31250 baud
    static constexpr double gapAfterShortMs = 2.0, gapAfterSysexMs = 40.0;
    static constexpr double echoWindowMs = 300.0;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void parameterChanged (const juce::String& id, float value) override;
    void hiResTimerCallback() override { senderTick (juce::Time::getMillisecondCounterHiRes()); }
    void senderTick (double nowMs);
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

    enum class Kind { live, dump, request };
    struct Out
    {
        Kind kind = Kind::live;
        std::vector<mk::Bytes> msgs;
        int key = -1;           // a live value: replaced in place while still queued
        int expect = -1;        // a request: the function that answers it
        double timeoutMs = 0.0;
        int timbre = -2;        // a live value for timbre 0/1 (needs Timbre Select first)
    };
    void push (Out);
    void queueLive (int paramIdx, int value);
    void queueDump();
    void queueRequest (const mk::Bytes&, int expect, double timeoutMs);
    void processDirty();
    void sendNow (const mk::Bytes&);
    void answered (bool ok);   // queueLock held
    void handle (const mk::Parsed&, const juce::MemoryBlock& raw);
    void handleCc (int ch, int cc, int value);
    void applyFromUnit (int paramIdx, int v);
    void applyImage();
    void status (const juce::String&);
    void monitor (bool out, const uint8_t* p, int n);
    double now() const;
    static bool isHostedByValidator();
    void openPortsFromState();
    void rememberSettings();
    bool isEcho (int cc, int value, double t);
    int liveCc (const mk::ParamDef&) const;   // -1: off in the unit's CC map
    void applyGlobalMap();
    void setLibraryFromPrograms (const uint8_t* data, const juce::String& source, int side = 0, const juce::File& file = {});

    std::vector<std::atomic<float>*> values;
    std::vector<int> mirror;                    // the value the image holds (sender thread + message thread, imageLock)
    std::unique_ptr<std::atomic<bool>[]> dirty;
    std::atomic<bool> anyDirty { false };

    mutable juce::SpinLock imageLock;
    mk::Program image = mk::initProgram(), lastRead = mk::initProgram();
    mk::Bytes global;
    std::array<std::atomic<int>, mk::ccMapSize> ccMap;   // -2: not read yet (default CC), -1: off
    std::atomic<int> timbreCc { 95 };
    int globalRevision = 0;
    bool globalSendPending = false;
    std::atomic<bool> soundKnown { false }, ccEnabled { true }, memoryProtect { false };
    std::atomic<int> editTimbre { 0 }, channel { 0 }, unitProgram { -1 };
    bool totalRecall = false, recallPending = false, followProgramChange = false;
    std::atomic<double> lastInMs { -1.0e9 };
    double getAtMs = -1.0;

    // Sender (queueLock)
    mutable juce::CriticalSection queueLock;
    std::deque<Out> outQueue;
    double nextSendMs = 0.0, awaitUntilMs = 0.0, dumpAtMs = -1.0, lastDumpMs = -1.0e9;
    bool awaiting = false;
    int awaitFunc = -1, queuedTimbre = -1, unitTimbre = -1;
    std::atomic<bool> busy { false };
    int pendingWrite = -1;
    struct Sent { int cc, value; double t; };
    std::vector<Sent> recentCc;   // queueLock

    std::array<Library, 2> libs;
    Library& library = libs[0];
    int libraryRevision = 0;

    juce::CriticalSection inLock;
    std::vector<juce::MemoryBlock> incomingRaw;
    std::map<std::string, std::string> nameIndex;
    bool nameIndexBuilt = false;
    juce::CriticalSection nameLock;
    std::vector<std::array<int, 3>> incomingCc;
    juce::StringArray statusQueue;
    mutable juce::CriticalSection monitorLock;
    juce::StringArray monitorLines;
    int nrpnMsb = -1, nrpnLsb = -1;

    juce::SpinLock portLock;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::unique_ptr<juce::MidiInput> midiIn;
    juce::String outPortId, outPortName, inPortId, inPortName;
    std::function<void (const juce::MidiMessage&)> testSink;
    double testNowMs = -1.0;

    juce::ApplicationProperties appProperties;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MkProcessor)
};
