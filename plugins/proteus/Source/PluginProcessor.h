#pragma once
#include <array>
#include <deque>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "ProteusSysex.h"

// Hardware editor for the E-mu Proteus/1 XR, built like the other editors of the repo: an instrument
// with a silent output that opens the MIDI ports itself.
//
// The plug-in keeps an image of the preset being edited (the preset on the unit's basic channel).
// Every change goes out as a single Parameter Value message (F0 18 04 dd 03 ...): the unit plays it at
// once and its memory does not change. STORE writes the whole preset into a RAM slot (0-255) after
// saving a copy of what the slot held, and reads it back to check it.
//
// One queue on its own thread paces everything at MIDI speed: a request waits for its answer, a value
// still waiting is replaced by a newer one, nothing goes out while the unit is talking. Host
// automation only marks a value as changed. Nothing goes out until GET, SEND or a panel edit, and no
// port is opened under a validator.
class PrProcessor : public juce::AudioProcessor,
                    public juce::ChangeBroadcaster,
                    private juce::Timer,
                    private juce::HighResolutionTimer,
                    private juce::MidiInputCallback,
                    private juce::AudioProcessorValueTreeState::Listener
{
public:
    PrProcessor();
    ~PrProcessor() override;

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
    static int paramIndex (const juce::String& id);   // index into pr::params(), -1 if none
    static int indexOfNumber (int paramNumber);       // the same, by preset parameter number
    int getValue (int idx) const;
    void setValue (int idx, int v);                   // from the panel
    juce::String valueText (int idx, int v) const;
    int lastTouched() const { return lastTouchedIdx.load(); }

    // MIDI ports and device ID (message thread). An empty identifier closes the port.
    void setOutputPort (const juce::String& identifier);
    void setInputPort (const juce::String& identifier);
    bool isOutputOpen() const;
    bool isInputOpen() const;
    juce::String getOutputPortName() const { return outPortName; }
    juce::String getInputPortName() const { return inPortName; }
    int getDeviceId() const { return deviceId.load(); }
    void setDeviceId (int);
    bool getTotalRecall() const { return totalRecall; }
    void setTotalRecall (bool);

    pr::Preset getPreset() const;
    juce::String getPresetName() const;
    void setPresetName (const juce::String&);
    int getPresetNumber() const { return presetNumber.load(); }   // -1: not known
    bool isSoundKnown() const { return soundKnown.load(); }
    juce::String getUnitVersion() const { return unitVersion; }

    // Actions (message thread)
    void requestGet();                 // the preset on the basic channel
    void selectPreset (int number);    // makes it the current preset on the unit, then reads it
    void sendToUnit();                 // every parameter as Parameter Value (memory unchanged)
    void undoEdits();                  // back to the preset as last read
    void initPreset();
    void requestBackup();              // RAM 0-255 into a dated file
    void requestRomNames();            // ROM 256-383, for the library
    void storePreset (int slot);       // RAM slot 0-255, after a confirmation in the panel

    // Multitimbral mix: the 16 channels as the unit holds them (Master menu). Read with requestMix
    // (one master settings request); a change goes out at once. 257-259 act on the channel chosen
    // with 256, so a change on another channel is framed by 256 = that channel ... 256 = edit channel.
    struct MixChannel { int enable = 1, preset = 0, volume = 127, pan = 0, out = 0, program = 1; };
    enum class MixField { enable, preset, volume, pan, out, program };
    void requestMix();
    bool isMixKnown() const { return mixKnown; }
    const std::array<MixChannel, 16>& getMix() const { return mix; }
    void setMixValue (int channel, MixField, int value);
    // The channel whose preset the panel edits: the unit's basic channel (256), as on its panel.
    int getEditChannel() const { return editChannel.load(); }
    void setEditChannel (int channel);   // then reads that channel's preset
    int getMixRevision() const { return mixRevision; }
    bool isBusy() const { return busy.load(); }

    // Library: names and presets of the 384 locations (RAM from the last backup, ROM once read),
    // plus the presets of a file.
    struct Entry { bool valid = false; pr::Preset preset {}; };
    const std::array<Entry, pr::numPresets>& getUnitLibrary() const { return unitLib; }
    const std::vector<pr::Preset>& getFileLibrary() const { return fileLib; }
    juce::String getUnitLibrarySource() const { return unitLibSource; }
    juce::String getFileLibrarySource() const { return fileLibSource; }
    int getLibraryRevision() const { return libraryRevision; }
    void auditionFilePreset (int index);   // into the editor, then SEND
    bool loadFile (const juce::File&);     // one preset: into the editor; more: into the file library
    bool savePresetFile (const juce::File&) const;
    bool loadBackupFile (const juce::File&);
    juce::File getDataFolder() const;
    static void setDataFolderForTest (const juce::File&);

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

    static constexpr double msPerByte = 0.32;   // 31250 baud
    static constexpr double gapAfterParamMs = 12.0, gapAfterPresetMs = 80.0;
    static constexpr double quietAfterInputMs = 20.0;

    enum Purpose { pNone, pCurrent, pPreset, pBackup, pRom, pStoreBefore, pStoreVerify, pVersion, pChannel, pMix };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void parameterChanged (const juce::String& id, float value) override;
    void hiResTimerCallback() override { senderTick (juce::Time::getMillisecondCounterHiRes()); }
    void senderTick (double nowMs);
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

    enum class Kind { live, block, request };
    struct Out
    {
        Kind kind = Kind::live;
        pr::Bytes msg;
        int key = -1;          // a live value: replaced in place while still queued
        Purpose purpose = pNone;
        uint8_t expectCmd = 0;
        int expectNumber = -1; // -1: any
        int expectCount = 1;
        double timeoutMs = 0.0;
    };
    bool push (Out);   // false when it replaced a value still waiting
    void queueLive (int paramNumber, int value);
    void queueRequest (const pr::Bytes&, Purpose, uint8_t cmd, int number, int count, double timeoutMs);
    void processDirty();
    void sendNow (const pr::Bytes&);
    void finish (bool ok);   // queueLock held
    void handle (const pr::Parsed&, const juce::MemoryBlock& raw);
    void finished (Purpose, bool ok);   // message thread
    void applyFromUnit (int idx, int v);
    void applyImage();
    void status (const juce::String&);
    void monitor (bool out, const uint8_t* p, int n);
    double now() const;
    static bool isHostedByValidator();
    void openPortsFromState();
    void rememberSettings();
    void loadLatestBackup();
    void applyPairs (const std::vector<std::pair<int, int>>&);
    bool queueValue (int param, int value, int key);

    std::vector<std::atomic<float>*> values;
    std::vector<int> mirror;
    std::unique_ptr<std::atomic<bool>[]> dirty;
    std::atomic<bool> anyDirty { false };
    std::atomic<int> lastTouchedIdx { -1 };

    mutable juce::SpinLock imageLock;
    pr::Preset image = pr::initPreset(), lastRead = pr::initPreset();
    std::atomic<bool> soundKnown { false };
    std::atomic<int> presetNumber { -1 }, deviceId { 0 };
    bool totalRecall = false, recallPending = false;
    juce::String unitVersion;
    std::atomic<double> lastInMs { -1.0e9 };

    // Sender (queueLock)
    mutable juce::CriticalSection queueLock;
    std::deque<Out> outQueue;
    double nextSendMs = 0.0, awaitUntilMs = 0.0;
    bool awaiting = false;
    Out awaitingFor;
    int awaitLeft = 0;
    std::atomic<bool> busy { false };
    std::vector<std::pair<Purpose, bool>> finishedList;

    // Work in progress (message thread)
    int storeSlot = -1;
    pr::Preset storedImage {};
    std::vector<juce::MemoryBlock> collected;   // raw messages of a backup / ROM read
    int readingPreset = -1;
    int getRetries = 0;

    std::array<MixChannel, 16> mix {};
    bool mixKnown = false;
    int mixRevision = 0;
    std::atomic<int> editChannel { 0 };

    std::array<Entry, pr::numPresets> unitLib {};
    std::vector<pr::Preset> fileLib;
    juce::String unitLibSource, fileLibSource;
    int libraryRevision = 0;

    juce::CriticalSection inLock;
    std::vector<juce::MemoryBlock> incomingRaw;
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrProcessor)
};
