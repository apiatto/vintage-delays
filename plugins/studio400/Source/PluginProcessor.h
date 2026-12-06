#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <deque>
#include "S400Sysex.h"
#include "S400FxTable.h"
#include "S400Values.h"

// Hardware editor for the DigiTech Studio 400, built like the other editors of the repo: an instrument
// with a silent output that opens the MIDI ports itself (here the USB Uno).
//
// A Studio 400 program is a set of modules whose parameter lists depend on the effect loaded in each,
// so the editor has no fixed host parameters: GET asks the unit for the module configuration (25h) and
// for every current value (23h 7F), and the panel is built from that. A change goes to the unit as one
// 18h message, which edits the unit's edit buffer only: nothing is stored until STORE on the unit.
// Every SysEx message received is also kept in a session log that can be saved as .syx, for decoding.
class Studio400Processor : public juce::AudioProcessor,
                           public juce::ChangeBroadcaster,
                           private juce::Timer,
                           private juce::HighResolutionTimer,
                           private juce::MidiInputCallback
{
public:
    Studio400Processor();
    ~Studio400Processor() override;

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    // Last width of the editor window, kept between sessions.
    int getEditorWidth() { return appProperties.getUserSettings()->getIntValue ("editorWidth", 1180); }
    void setEditorWidth (int w) { appProperties.getUserSettings()->setValue ("editorWidth", w); }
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
    juce::String getOutputPortName() const { return outPortName; }
    juce::String getInputPortName() const { return inPortName; }

    int getSysexChannel() const { return sysexChannel.load(); }   // 1-16, UTILITY page 3
    void setSysexChannel (int);

    // The program as last read from the unit (message thread).
    struct ModuleState
    {
        int classId = 0, effectId = 0;
        std::vector<int> values;
        bool isEffect() const { return s400::sysex::isEffectClass (classId); }
        const s400::FxType* fx() const { return isEffect() ? s400::findFx (effectId) : nullptr; }
        juce::String title() const;
    };
    const std::vector<ModuleState>& getModules() const { return modules; }
    bool isProgramKnown() const { return programKnown; }
    int getProgramBank() const { return programBank; }       // 0 User, 1 Factory, -1 unknown
    int getProgramNumber() const { return programNumber; }   // 0-based
    juce::String getProgramName() const { return programName; }
    std::array<int, 4> getInputLevels() const { return inputLevels; }
    bool isLayoutConfirmed() const { return layoutConfirmed; }   // the last 24h matched the documented layout

    void setValue (int module, int parameter, int value);   // the copy here and, with a port open, the unit
    int getValue (int module, int parameter) const;
    s400::ValueKind getKind (int module, int parameter) const;         // by parameter number (Delay Time = two bytes)

    // Tempo sync of Delay Time: the host's BPM and a note division per slot (0 = off).
    struct Division { const char* name; double quarters; };
    static constexpr int numDivisions = 15;
    static const Division divisions[numDivisions];
    int getSyncDivision (int module) const { return module >= 0 && module < 16 ? syncDiv[(size_t) module] : 0; }
    void setSyncDivision (int module, int division);
    int delayTimeParam (int module) const;   // parameter number of the slot's Delay Time, or -1
    double getHostBpm() const { return hostBpm.load(); }
    void setHostBpmForTest (double b) { hostBpm = b; }
    void applySyncForTest() { lastSyncMs = 0.0; applySync(); }
    void requestGet();
    void selectProgram (int bank, int number);              // 1Fh, then the program's name (01h) and GET
    void requestUndo();                                     // 20h: the unit reloads the stored program
    void pressKey (uint8_t code);                           // 54h: a front-panel button
    void requestBackup();                                   // 49h + 11h + 13h, written to a dated folder
    juce::File getDataFolder() const;
    void setDataFolderForTest (const juce::File& f) { dataFolderForTest = f; }

    // The Mac library: a program file holds the module list (26h) and the values (24h), as the unit sends them.
    juce::File getProgramsFolder() const { return getDataFolder().getChildFile ("Programs"); }
    bool saveProgramFile (const juce::File&) const;
    bool openProgramFile (const juce::File&);   // loads it here and, when the unit has the same effects, sends it
    void sendAllValues();                       // every value to the unit's edit buffer (18h), nothing stored

    // Presets: the program files in the Programs folder. A name starting "U041 " or "F003 " says which
    // program of the unit it came from, so a preset with other effects can first load that program.
    // families: bit 0 Reverb, 1 Delay, 2 Modulation, 3 Pitch, 4 EQ, 5 Dynamics (active effects only).
    struct PresetInfo { juce::File file; juce::String name, effects, inOut; int bank = -1, number = -1;
                        int families = 0; bool stereo = false, wet = false; };
    static int familiesOf (const juce::String& fxName);
    std::vector<PresetInfo> listPresets() const;
    static void parseOrigin (const juce::String& fileName, int& bank, int& number, juce::String& name);
    juce::String suggestedPresetName() const;   // "U041 Mono Delay Triplet" when the program is known
    bool recallPreset (const juce::File&, bool loadOriginFirst = false);   // to the unit's edit buffer; nothing is stored on the unit
    // Import: reads User programs from..to (0-based) one by one (LOAD + GET) and saves each as a preset.
    // It changes the unit's current program, never its memory.
    void startImport (int from, int to, int bank = 0);   // bank 0 User (1-100), 1 Factory (1-191)
    void cancelImport();
    bool isImporting() const { return import.active; }
    int getImportDone() const { return import.done; }
    int getImportTotal() const { return import.last - import.first + 1; }

    // Every SysEx received since the plug-in opened (or since the log was cleared).
    int getLogCount() const;
    bool saveLog (juce::File& written);
    void clearLog();

    juce::String takeStatus();   // message thread: the latest event worth showing
    std::atomic<bool> midiInActivity { false }, midiOutActivity { false };

    // Automation from the host: eight slots ("Auto 1-8"), each pointed at one parameter of one module.
    // A move of the slot sends that parameter to the unit (18h), like turning its knob.
    static constexpr int numAutoSlots = 8;
    struct AutoSlot { int module = -1, parameter = -1; };
    void assignAuto (int slot, int module, int parameter);   // module -1 clears the slot
    int autoSlotOf (int module, int parameter) const;         // -1 when not assigned
    AutoSlot getAutoSlot (int slot) const { return autoSlots[(size_t) slot]; }
    void applyAutomationForTest() { quietUntilMs = 0.0; applyAutomation(); }
    juce::AudioParameterFloat* getAutoParameter (int slot) const { return autoParams[(size_t) slot]; }

    // For tests.
    void stopSenderThreadForTest() { juce::HighResolutionTimer::stopTimer(); }
    void runSenderTick (double nowMs) { senderTick (nowMs); }
    void setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink);
    void receiveForTest (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }
    void applyIncomingForTest() { timerCallback(); }

private:
    struct AutoListener : juce::AudioProcessorParameter::Listener
    {
        Studio400Processor& owner; int slot;
        AutoListener (Studio400Processor& o, int s) : owner (o), slot (s) {}
        void parameterValueChanged (int, float v) override;
        void parameterGestureChanged (int, bool) override {}
    };
    std::array<juce::AudioParameterFloat*, numAutoSlots> autoParams {};
    std::array<AutoSlot, numAutoSlots> autoSlots {};
    std::array<std::atomic<float>, numAutoSlots> autoPending;
    std::vector<std::unique_ptr<AutoListener>> autoListeners;
    bool updatingAutoFromEditor = false, autoChanged = false, applyingAutomation = false;
    double quietUntilMs = 0.0;
    void applyAutomation();
    void applySync();
    struct Settle { int module, offset, width, value; double atMs; };
    std::vector<Settle> settle;
    static constexpr double settleMs = 400.0;
public:
    void resendSettled (double nowMs);
private:
public:
    bool bypassOn = false, compareOn = false;   // as pressed from the editor (presses on the panel are not seen)
private:
    uint8_t lastKey = 0;
    std::array<int, 16> syncDiv {};
    std::atomic<double> hostBpm { 0.0 };
    double lastSyncMs = 0.0;
    juce::String lastSyncWarning;
    void reflectInAuto (int module, int parameter);
    std::pair<int, int> rangeFor (int module, int parameter) const;

    void timerCallback() override;
    void hiResTimerCallback() override { senderTick (juce::Time::getMillisecondCounterHiRes()); }
    void senderTick (double nowMs);
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    void send (const juce::MidiMessage&);
    void queue (const s400::sysex::Bytes&, bool coalesce = true);
    void handle (const s400::sysex::Parsed&, const juce::MemoryBlock& raw);
    void status (const juce::String&);
    std::vector<std::pair<int, int>> unitLayout;   // class and effect of each module, as the unit last reported
    static bool isHostedByValidator();
    void openPortsFromSettings();
    void rememberSettings();
    void finishBackupIfComplete (bool timedOut);

    std::vector<ModuleState> modules;
    bool programKnown = false, layoutConfirmed = false;
    int programBank = -1, programNumber = -1;
    juce::String programName;
    std::array<int, 4> inputLevels { 0, 0, 0, 0 };

    enum class Get { idle, config, values };
    Get get = Get::idle;
    double getStartedMs = 0.0, regetAtMs = 0.0;

    struct Import { bool active = false, preGet = false; int tries = 0, bank = 0, first = 0, last = -1, current = -1, done = 0, saved = 0, returnBank = -1, returnNumber = -1;
                    double stepStartedMs = 0.0; juce::File folder, restoreFile; };
    Import import;
    void importStep (int number);
    void importSaveBefore();
    void importFinish (const juce::String& why);
    std::vector<ModuleState> pendingRecall;   // a preset waiting for its program to load
    juce::String pendingRecallName;
    static bool readProgramFile (const juce::File&, std::vector<ModuleState>&);

    struct Backup { bool active = false; double startedMs = 0.0; juce::MemoryBlock bulk, utilities, levels; };
    Backup backup;
    juce::File dataFolderForTest;

    juce::CriticalSection queueLock;
    std::deque<s400::sysex::Bytes> outQueue;
    double nextSendMs = 0.0;
    static constexpr double gapMs = 20.0;

    juce::CriticalSection inLock;
    std::vector<juce::MemoryBlock> incoming;
    std::atomic<int> pendingProgramChange { -1 };   // a Program Change from the unit (panel change), 0-127
    int loadTries = 0;                               // GET retries after LOAD
    bool loadPending = false;                        // the program number is known: LOAD or Program Change
    std::vector<juce::MemoryBlock> log;

    juce::StringArray statusQueue;
    std::atomic<int> sysexChannel { 1 };

    juce::SpinLock portLock;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::unique_ptr<juce::MidiInput> midiIn;
    juce::String outPortId, outPortName, inPortId, inPortName;
    std::function<void (const juce::MidiMessage&)> testSink;

    juce::ApplicationProperties appProperties;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Studio400Processor)
};
