#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <deque>
#include "JpSysex.h"
#include "JpParams.h"

// Hardware editor for the Roland JP-8000 (and JP-8080), built like the other editors of the repo: an
// instrument with a silent output that opens the MIDI ports itself.
//
// What the unit plays is its temporary performance: common settings, the Upper and Lower part and
// the two patches. The plug-in keeps an image of it. Every host parameter is one value of that image
// (the patch parameters are those of the part in edit, Upper or Lower); a change goes to the unit as
// one DT1 of one or two bytes. GET reads the image with RQ1; nothing is sent until GET or SEND.
//
// Everything that goes out passes through one queue with a pause after each message, and a request
// waits for its answer before anything else is sent: the JP-8000 can lock up when SysEx arrives
// while it is still answering, or faster than it can take it.
class JpProcessor : public juce::AudioProcessor,
                    public juce::ChangeBroadcaster,
                    private juce::Timer,
                    private juce::HighResolutionTimer,
                    private juce::MidiInputCallback,
                    private juce::AudioProcessorValueTreeState::Listener
{
public:
    JpProcessor();
    ~JpProcessor() override;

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
    static int paramIndex (const juce::String& id);   // into jp::params, -1 if none
    int getValue (int paramIdx) const;                // raw value of a parameter
    void setValue (int paramIdx, int raw);            // from the panel (message thread)
    juce::String valueText (int paramIdx, int raw) const;

    // MIDI ports (message thread). An empty identifier closes the port.
    void setOutputPort (const juce::String& identifier);
    void setInputPort (const juce::String& identifier);
    bool isOutputOpen() const;
    bool isInputOpen() const;
    juce::String getOutputPortName() const { return outPortName; }
    juce::String getInputPortName() const { return inPortName; }

    int getDeviceId() const { return deviceIdCached.load(); }   // 17-32
    void setDeviceId (int);
    jp::Model getModel() const { return (jp::Model) modelCached.load(); }
    void setModel (jp::Model);
    bool getTotalRecall() const { return totalRecall; }
    void setTotalRecall (bool);   // on project load, send the saved sound to the unit
    bool getFollowProgramChange() const { return followProgramChange; }
    void setFollowProgramChange (bool);   // a program change from the unit triggers one GET

    // Part in edit: 0 = Upper, 1 = Lower. Also sets Panel Select on the unit.
    int getEditPart() const { return editPart.load(); }
    void setEditPart (int);

    // The image as the plug-in holds it.
    jp::Performance getPerformance() const;
    jp::System getSystem() const;
    juce::String getPatchName (int part) const;
    juce::String getPerformanceName() const;
    void setPatchName (const juce::String&);   // patch in edit
    void setPerformanceName (const juce::String&);
    // Part settings of either part (MIDI channel, transpose...), by offset in the part block.
    int getPartValue (int part, int offset) const;
    void setPartValue (int part, int offset, int raw);
    // System (UTILITIES page): read with requestSystem, every change goes out at once.
    int getSystemValue (int offset) const;
    void setSystemValue (int offset, int raw);
    bool isSoundKnown() const { return soundKnown.load(); }
    bool isSystemKnown() const { return systemKnown.load(); }

    // Actions (message thread)
    void requestGet();
    void requestSystem();
    void sendToUnit();
    void undoEdits();
    void stepProgram (int delta, bool performance);   // DEC / INC
    void requestBackup();
    bool isBusy() const { return backup.active || write.stage != Write::idle || getting; }
    float getBackupProgress() const;
    juce::String busyText() const;   // what is still running, for the LCD
    // WRITE: reads the slot first and keeps a copy in "Before write", then stores the patch in edit
    // (or the whole performance) into user memory.
    void writePatch (int slot);
    void writePerformance (int slot);

    // Libraries: the two banks on show in the browser. Side 0 = the JP-8000 (last backup, or a
    // bank file), side 1 = any bank file, to compare and copy from.
    const jp::Library& getLibrary (int side = 0) const { return *lib (side); }
    juce::String getLibrarySource (int side = 0) const { return librarySource[(size_t) (side & 1)]; }
    juce::File getLibraryFile (int side = 0) const { return libraryFile[(size_t) (side & 1)]; }
    bool isLibraryModified (int side = 0) const { return libraryModified[(size_t) (side & 1)]; }
    int getLibraryRevision() const { return libraryRevision.load(); }   // changes with any bank on show
    static std::unique_ptr<jp::Library> readBank (const juce::File&);   // nullptr: nothing usable
    bool loadBank (const juce::File&, int side = 0);    // .syx or .mid
    bool loadPresetFolderAsBank (int side);             // the single-patch files, one per slot
    bool saveBank (const juce::File&, int side = 0);    // a library as a .syx of user-memory DT1
    void loadLibraryPatch (int n, int side = 0);         // into the part in edit (temporary area)
    void loadLibraryPerformance (int n, int side = 0);   // into the temporary performance
    void loadPatchData (const jp::Patch&, const juce::String& label);
    void loadPerformanceData (const jp::Performance&, bool haveUpper, bool haveLower, const juce::String& label);
    // Copies between the banks on show (in memory: SAVE BANK keeps them, WRITE sends them).
    void copyPatch (const jp::Library& from, int n, int toSide, int to);
    void copyPerformance (const jp::Library& from, int n, int toSide, int to);
    // Extra folders shown in the bank menus (for instance another editor's library).
    juce::StringArray getExtraBankFolders();
    void setExtraBankFolders (const juce::StringArray&);
    bool savePreset (const juce::File&) const;    // the patch in edit, as DT1 to the temporary patch
    bool loadPreset (const juce::File&);          // a single patch into the part in edit
    juce::File getDataFolder() const;
    juce::File getPresetFolder() const { return getDataFolder().getChildFile ("Patches"); }
    juce::File getBankFolder() const { return getDataFolder().getChildFile ("Banks"); }
    static void setDataFolderForTest (const juce::File&);
    static std::vector<jp::Bytes> readSysexFile (const juce::File&);   // .syx or .mid

    // Last width of the editor window, kept between sessions.
    int getEditorWidth() { return appProperties.getUserSettings()->getIntValue ("editorWidth", 1386); }
    void setEditorWidth (int w) { appProperties.getUserSettings()->setValue ("editorWidth", w); }

    juce::String takeStatus();
    juce::StringArray getMonitor() const;   // last messages in and out
    std::atomic<bool> midiInActivity { false }, midiOutActivity { false };

    // For tests.
    void stopSenderThreadForTest() { juce::HighResolutionTimer::stopTimer(); }
    void runSenderTick (double nowMs) { senderTick (nowMs); }
    void setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink);
    void receiveForTest (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }
    void applyIncomingForTest() { timerCallback(); }
    void setNowForTest (double ms) { testNowMs = ms; }
    size_t queuedForTest() const { const juce::ScopedLock sl (queueLock); return outQueue.size(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void parameterChanged (const juce::String& id, float value) override;
    void hiResTimerCallback() override { senderTick (juce::Time::getMillisecondCounterHiRes()); }
    void senderTick (double nowMs);
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void send (const juce::MidiMessage&);
    enum Tag { tagNone, tagGet, tagSystem, tagBackup, tagWrite, numTags };
    struct Out { jp::Bytes msg; jp::Address awaitFrom = 0; int awaitSize = 0; int tag = tagNone; int tries = 0; double pauseMs = 0.0; };
    void queue (const jp::Bytes& msg);
    void queueRequest (jp::Address a, int size, int tag);
    void queueBlock (jp::Address a, const uint8_t* data, int size);
    void queuePerformance (jp::Address base, const jp::Performance&);
    void finishRequest (bool answered);   // queueLock held
    void setFromUnit (const jp::Location&, uint8_t value);   // a value the unit already holds
    void checkGet();
    void checkWrite();
    void handle (const jp::Parsed&, const juce::MemoryBlock& raw);
    void handleCc (int channel, int cc, int value);
    void applyImage();   // parameters from the image, without echoing them to the unit
    void storeState();
    void status (const juce::String&);
    void monitor (bool out, const uint8_t* p, int n);
    double now() const;
    int device() const { return deviceIdCached.load() - 1; }
    static bool isHostedByValidator();
    void openPortsFromState();
    void rememberSettings();
    int readParam (const jp::Performance&, const jp::System&, int paramIdx, int part) const;
    void writeParam (jp::Performance&, jp::System&, int paramIdx, int part, int raw);
    jp::Address addressOf (int paramIdx, int part) const;
    void finishBackup();
    void continueWrite();
    void setLibrary (std::unique_ptr<jp::Library>, const juce::String& source, const juce::File& file, int side);

    std::vector<std::atomic<float>*> values;   // one per jp::params entry

    mutable juce::SpinLock imageLock;
    jp::Performance image {}, lastSent {}, lastRead {};
    jp::System system {}, systemSent {};
    std::atomic<bool> soundKnown { false }, systemKnown { false }, applying { false };
    std::atomic<int> editPart { 0 }, deviceIdCached { 17 }, modelCached { 0 };
    bool totalRecall = false, recallPending = false, followProgramChange = false;
    std::atomic<double> lastInMs { -1.0e9 };

    // GET: the requests go out one at a time; the answers fill this image.
    jp::Library incoming {};
    std::atomic<bool> getting { false };
    double regetAtMs = 0.0;

    struct Write
    {
        enum Stage { idle, reading, verifying } stage = idle;
        bool isPerf = false;
        int slot = 0;
        std::vector<jp::Bytes> before, after;
        jp::Patch patch {};
        jp::Performance perf {};
    } write;

    struct Backup
    {
        bool active = false;
        int total = 0, round = 0;
        std::vector<Out> retry;   // requests without a valid answer, asked again at the end (queueLock)
        std::vector<jp::Bytes> messages;
    } backup;

    // Requests still out, by tag, and how many got no answer (queueLock).
    std::array<int, numTags> pending {}, failed {};
    std::atomic<int> badMessages { 0 };   // Roland messages with a wrong checksum (bytes lost on the way)

    std::unique_ptr<jp::Library> library, libraryB;
    std::array<juce::String, 2> librarySource;
    std::array<juce::File, 2> libraryFile;
    std::array<bool, 2> libraryModified { false, false };
    std::atomic<int> libraryRevision { 0 };
    jp::Library* lib (int side) const { return (side & 1) ? libraryB.get() : library.get(); }

    mutable juce::CriticalSection queueLock;
    std::deque<Out> outQueue;
    double nextSendMs = 0.0, awaitUntilMs = 0.0;
    bool awaiting = false;
    jp::Address awaitFrom = 0;
    int awaitSize = 0;
    std::vector<bool> awaitHave;
    Out current;   // the request being waited for
    static constexpr double gapMs = 20.0;

    juce::CriticalSection inLock;
    std::vector<juce::MemoryBlock> incomingRaw;
    std::vector<std::array<int, 3>> incomingCc;
    juce::StringArray statusQueue;
    mutable juce::CriticalSection monitorLock;
    juce::StringArray monitorLines;

    juce::SpinLock portLock;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::unique_ptr<juce::MidiInput> midiIn;
    juce::String outPortId, outPortName, inPortId, inPortName;
    std::function<void (const juce::MidiMessage&)> testSink;
    double testNowMs = -1.0;

    juce::ApplicationProperties appProperties;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JpProcessor)
};
