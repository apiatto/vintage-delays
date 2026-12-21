#pragma once
#include <array>
#include <deque>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "S550Sysex.h"

// Hardware editor for the Roland S-550, built like the other editors of the repo: an instrument with a
// silent output that opens the MIDI ports itself.
//
// The plug-in keeps an image of the parameter memory of the unit: 32 patches, 64 tones, function and
// MIDI. Everything on the S-550 is RAM, so a DT1 changes the working memory and never the floppy.
// Panel edits and host automation change one byte of the tone or patch being edited and go out as a
// two-nibble DT1. DT1 messages that the unit sends (answers to RQ1, tone edits made on its panel) go
// into the image. The editor never writes the function or MIDI areas (device ID, exclusive switch,
// external controller) nor the wave data: they are only read.
//
// One queue on its own thread paces everything at MIDI speed: a request waits for its answer, a value
// still waiting is replaced by a newer one, nothing goes out while the unit is talking. Nothing goes
// out until GET or SEND or a panel edit, and no port is opened under a validator.
class S5Processor : public juce::AudioProcessor,
                    public juce::ChangeBroadcaster,
                    private juce::Timer,
                    private juce::HighResolutionTimer,
                    private juce::MidiInputCallback,
                    private juce::AudioProcessorValueTreeState::Listener
{
public:
    S5Processor();
    ~S5Processor() override;

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    // Wave memory (read only): READ WAVE reads the segments of the tone being edited with RQ1.
    static int waveBankOfTone (int tone, int bankParam) { return (tone >= s5::tonesPerBlock ? 2 : 0) + (bankParam & 1); }
    void readToneWave();
    bool isSegmentKnown (int bank, int seg) const { return segKnown[(size_t) (bank * s5::segmentsPerBank + seg)].load(); }
    std::vector<int16_t> getWave (int bank, int fromSample, int count) const;   // 12-bit values, -2048..2047
    int getWaveRevision() const { return waveRevision.load(); }
    int waveSegmentsPending() const { return waveSegmentsLeft.load(); }
    int getEditorWidth();
    void setEditorWidth (int w);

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

    // ---- Parameters: the tone being edited and the patch being edited --------------------------
    struct Def
    {
        bool tone = true;              // tone or patch parameter
        const s5::Param* p = nullptr;
        juce::String id;               // "t_..." or "p_..."
    };
    static const std::vector<Def>& defs();
    static int paramIndex (const juce::String& id);
    int getValue (int idx) const;
    void setValue (int idx, int v);                   // from the panel
    static juce::String valueText (int idx, int v);
    juce::AudioProcessorValueTreeState apvts;

    // ---- Memory image -----------------------------------------------------------------------------
    static constexpr int patchesAt = 0, tonesAt = s5::numPatches * s5::patchBytes,
                         functionAt = tonesAt + s5::numTones * s5::toneBytes,
                         midiAt = functionAt + s5::functionBytes, memBytes = midiAt + s5::midiBytes;
    std::vector<uint8_t> getPatch (int n) const;
    std::vector<uint8_t> getTone (int n) const;
    std::vector<uint8_t> getFunction() const;
    std::vector<uint8_t> getMidi() const;
    bool isPatchKnown (int n) const { return known[(size_t) n].load(); }
    bool isToneKnown (int n) const { return known[(size_t) (s5::numPatches + n)].load(); }
    bool isFunctionKnown() const { return known[(size_t) (s5::numPatches + s5::numTones)].load(); }
    bool isMidiKnown() const { return known[(size_t) (s5::numPatches + s5::numTones + 1)].load(); }
    juce::String patchName (int n) const;
    juce::String toneName (int n) const;
    int getRevision() const { return revision.load(); }

    int getCurrentTone() const { return curTone.load(); }
    int getCurrentPatch() const { return curPatch.load(); }
    void selectTone (int n);           // into the editor; read from the unit if not known yet
    void selectPatch (int n);
    // Tones the patch plays, the one on middle C (1st row) first, then the 2nd row there, then the others;
    // empty slots (unnamed tones with level 0) left out. At most 4.
    // Every tone the patch plays, once each, in tone number order. The 2nd tone row counts only in the
    // key modes that play it (V-Sw, X-Fade, V-Mix). Empty tones (level 0, no name) are left out.
    std::vector<int> patchTones (int patch) const;
    int middleCTone (int patch) const;   // the 1st tone at middle C, -1 if the patch is not known
    void setToneName (const juce::String&);
    void setPatchName (const juce::String&);
    void setKey (int row, int key, int tone);   // row 0 = 1st tone, 1 = 2nd tone; key 0-108
    void setKeys (int row, int fromKey, int toKey, int tone);
    // PLAY page (function area, RAM): part A-H channel (0-15, 16 = Off), patch (0-31), level; voice mode;
    // a patch's output (0-7 = 1-8, 8 = tone). Needs GET ALL first. Device ID and Exclusive are never written.
    enum PartField { partChannel, partPatch, partLevel };
    void setPartValue (PartField, int part, int value);
    void setVoiceMode (int value);
    void setPatchOutput (int patch, int value);
    // Start, loop and end of the tone being edited (samples in the wave bank), kept inside the tone's
    // segments and in order; loop length follows. Sent as DT1 (RAM).
    void setPoints (int start, int loop, int end);
    static int loopLengthFor (int loop, int end) { return end - loop; }
    static bool isPlayPageWrite (const s5::Parsed&);
    // Virtual front panel (remote keys, as found by audiocontrol.org on the S-330): DT1 of two raw bytes
    // [category, code] at 00 04 00 00. INC/DEC are a press and a release 50 ms apart.
    enum PanelKey { keyRight, keyLeft, keyUp, keyDown, keyMode, keyMenu, keySub, keyCom, keyExecute, keyInc, keyDec };
    // Returns false when the key was not sent (no output, a read running, EXECUTE not armed, too many steps queued).
    bool pressPanelKey (PanelKey);
    // INC/DEC presses still waiting to go out: the dial stops adding steps beyond this, so the value
    // does not keep moving after the user stops turning it.
    static constexpr int maxQueuedPanelSteps = 3;
    int queuedPanelSteps() const;
    // EXECUTE can confirm disk operations on the unit: it is sent only when armed first.
    // Arming lasts executeArmMs and ends with the first EXECUTE sent.
    static constexpr double executeArmMs = 5000.0;
    void armExecute (bool on);
    bool isExecuteArmed() const;
    static bool isPanelKeyWrite (const s5::Parsed&);

    // ---- MIDI ports ---------------------------------------------------------------------------
    void setOutputPort (const juce::String& identifier);
    void setInputPort (const juce::String& identifier);
    bool isOutputOpen() const;
    bool isInputOpen() const;
    juce::String getOutputPortName() const { return outPortName; }
    juce::String getInputPortName() const { return inPortName; }
    int getDeviceId() const { return deviceId.load(); }
    void setDeviceId (int);

    // ---- Actions (message thread) ---------------------------------------------------------------
    void requestCurrent();             // the tone and the patch being edited
    void requestAll();                 // function, MIDI, 32 patches, 64 tones; saves a backup file
    void sendTone();                   // the tone being edited, as DT1 (RAM only)
    void sendPatch();
    bool saveSceneFile (const juce::File&) const;             // every known block as DT1
    bool saveToneFile (const juce::File&) const;
    bool savePatchFile (const juce::File&) const;
    bool loadFile (const juce::File&, bool sendToUnit);       // DT1 .syx: patches/tones (function/MIDI read only)
    bool isBusy() const { return busy.load(); }
    juce::File getDataFolder() const;
    static void setDataFolderForTest (const juce::File&);

    juce::String takeStatus();
    juce::StringArray getMonitor() const;
    std::atomic<bool> midiInActivity { false }, midiOutActivity { false };

    // For tests.
    void stopSenderThreadForTest() { juce::HighResolutionTimer::stopTimer(); }
    void runSenderTick (double nowMs) { senderTick (nowMs); }
    void setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink);
    void receiveForTest (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }
    void applyIncomingForTest() { timerCallback(); }
    void setNowForTest (double ms) { testNowMs = ms; }
    size_t queuedForTest() const { const juce::ScopedLock sl (queueLock); return outQueue.size(); }

    static constexpr double msPerByte = 0.32;   // 31250 baud
    static constexpr double gapAfterDt1Ms = 20.0, quietAfterInputMs = 20.0, answerIdleMs = 400.0;
    static constexpr int dt1Nibbles = 128;      // the unit answers in DT1 of 128 nibbles (139 bytes)

    enum Purpose { pNone, pTone, pPatch, pFunction, pMidi, pAllPatches, pAllTones, pWave };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void parameterChanged (const juce::String& id, float value) override;
    void hiResTimerCallback() override { senderTick (juce::Time::getMillisecondCounterHiRes()); }
    void senderTick (double nowMs);
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

    struct Out
    {
        bool request = false;
        s5::Bytes msg;
        int64_t key = -1;          // a live value: replaced in place while still queued
        Purpose purpose = pNone;
        int expectNibbles = 0;
        double timeoutMs = 0.0;
        double gapMs = gapAfterDt1Ms;   // silence after this message
        bool panelStep = false;         // an INC/DEC press (not its release)
    };
    void push (Out);
    void queueBytes (uint32_t blockAddr, int byteOffset, const uint8_t* bytes, int n, bool live);
    void queueRequest (uint32_t a, uint32_t size, Purpose);
    void processDirty();
    void sendNow (const s5::Bytes&);
    void finish (bool ok);
    void followPatchTone();   // edit a tone the current patch plays   // queueLock held
    void finished (Purpose, bool ok);   // message thread
    bool storeIncoming (const s5::Parsed&);   // into the image; true if it touched memory
    void applyCurrent();     // image of the current tone/patch into the parameters, sends nothing
    int memOffset (bool tone, int index) const { return tone ? tonesAt + index * s5::toneBytes : patchesAt + index * s5::patchBytes; }
    static uint8_t encode (const s5::Param&, int v);
    static int decode (const s5::Param&, uint8_t b);
    void status (const juce::String&);
    void monitor (bool out, const uint8_t* p, int n);
    double now() const;
    std::atomic<double> executeArmedUntil { -1.0 };
    static bool isHostedByValidator();
    void openPortsFromState();
    void rememberSettings();
    std::vector<s5::Bytes> sceneMessages (bool patches, bool tones, bool fnMidi, int onlyTone = -1, int onlyPatch = -1) const;
    bool writeMessages (const juce::File&, const std::vector<s5::Bytes>&) const;
    void saveBackup (const juce::String& prefix);

    std::vector<std::atomic<float>*> values;
    std::vector<int> mirror;
    std::unique_ptr<std::atomic<bool>[]> dirty;
    std::atomic<bool> anyDirty { false };

    mutable juce::SpinLock memLock;
    std::vector<int16_t> wave = std::vector<int16_t> ((size_t) (s5::numWaveBanks * s5::samplesPerBank), 0);
    std::array<std::atomic<bool>, (size_t) (s5::numWaveBanks * s5::segmentsPerBank)> segKnown {};
    std::atomic<int> waveRevision { 0 }, waveSegmentsLeft { 0 };
    std::vector<uint8_t> mem;
    std::array<std::atomic<bool>, s5::numPatches + s5::numTones + 2> known {};
    std::atomic<int> revision { 0 }, appliedRevision { -1 }, curTone { 0 }, curPatch { 0 }, deviceId { 0 };
    std::atomic<bool> currentTouched { false };
    std::atomic<double> lastInMs { -1.0e9 };

    // Sender (queueLock)
    mutable juce::CriticalSection queueLock;
    std::deque<Out> outQueue;
    double nextSendMs = 0.0, awaitUntilMs = 0.0, awaitStartMs = 0.0;
    bool awaiting = false;
    Out awaitingFor;
    std::atomic<int> receivedNibbles { 0 };
    std::atomic<bool> busy { false };
    std::vector<std::pair<Purpose, bool>> finishedList;
    bool backupAfterAll = false;

    juce::StringArray statusQueue;
    juce::CriticalSection statusLock;
    mutable juce::CriticalSection monitorLock;
    juce::StringArray monitorLines;

    juce::SpinLock portLock;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::unique_ptr<juce::MidiInput> midiIn;
    juce::String outPortId, outPortName, inPortId, inPortName;
    std::function<void (const juce::MidiMessage&)> testSink;
    double testNowMs = -1.0;

    juce::ApplicationProperties appProperties;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (S5Processor)
};
