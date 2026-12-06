#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace sx = s400::sysex;

namespace
{
constexpr int senderIntervalMs = 2;
constexpr double replyTimeoutMs = 2500.0;
constexpr double backupTimeoutMs = 240000.0;   // the bulk dump of 100 programs "may take several minutes"

juce::String findDevice (const juce::Array<juce::MidiDeviceInfo>& devices, const juce::String& id, const juce::String& name)
{
    for (const auto& d : devices)
        if (id.isNotEmpty() && d.identifier == id)
            return d.identifier;
    for (const auto& d : devices)
        if (name.isNotEmpty() && d.name == name)
            return d.identifier;
    // Nothing chosen yet: a port named after the unit, else the USB Uno.
    if (id.isEmpty() && name.isEmpty())
    {
        for (const auto& d : devices)
            if (d.name.toLowerCase().contains ("studio 400") || d.name.toLowerCase().contains ("studio400"))
                return d.identifier;
        for (const auto& d : devices)
            if (d.name.toLowerCase().contains ("uno"))
                return d.identifier;
    }
    return {};
}

juce::MidiMessage toMidi (const sx::Bytes& b) { return juce::MidiMessage (b.data(), (int) b.size()); }

juce::String hex (const juce::MemoryBlock& b, int maxBytes = 24)
{
    const auto n = juce::jmin ((int) b.getSize(), maxBytes);
    return juce::String::toHexString (b.getData(), n, 1).toUpperCase() + (n < (int) b.getSize() ? " ..." : "");
}
} // namespace

juce::String Studio400Processor::ModuleState::title() const
{
    if (classId == 0x01) return "MODIFIERS";
    if (classId >= 0x07 && classId <= 0x0a) return "IN MODE";
    if (classId >= 0x02 && classId <= 0x06) return "OUT MODE";
    if (classId == 0x0e) return "DIGITAL I/O";
    if (const auto* f = fx())
        return f->name;
    return "FX " + juce::String::toHexString (effectId).toUpperCase() + "h";
}

Studio400Processor::Studio400Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    juce::PropertiesFile::Options options;
    options.applicationName = "Studio 400 Editor";
    options.folderName = "Slopebox Audio";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);
    sysexChannel = juce::jlimit (1, 16, appProperties.getUserSettings()->getIntValue ("sysexChannel", 1));
    for (int i = 0; i < numAutoSlots; ++i)
    {
        autoPending[(size_t) i] = -1.0f;
        auto* p = new juce::AudioParameterFloat (juce::ParameterID ("auto" + juce::String (i + 1), 1), "Auto " + juce::String (i + 1),
                                                 juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f);
        addParameter (p);
        autoParams[(size_t) i] = p;
        autoListeners.push_back (std::make_unique<AutoListener> (*this, i));
        p->addListener (autoListeners.back().get());
    }
    openPortsFromSettings();

    quietUntilMs = juce::Time::getMillisecondCounterHiRes() + 1500.0;
    juce::Timer::startTimerHz (30);
    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

Studio400Processor::~Studio400Processor()
{
    juce::HighResolutionTimer::stopTimer();
    juce::Timer::stopTimer();
    for (int i = 0; i < numAutoSlots; ++i)
        autoParams[(size_t) i]->removeListener (autoListeners[(size_t) i].get());
    if (midiIn != nullptr)
        midiIn->stop();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiIn.reset();
    midiOut.reset();
}

bool Studio400Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void Studio400Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();
    midi.clear();
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
            if (const auto bpm = pos->getBpm(); bpm.hasValue() && *bpm > 0.0)
                hostBpm = *bpm;
}

const Studio400Processor::Division Studio400Processor::divisions[Studio400Processor::numDivisions] = {
    { "Off", 0.0 },
    { "1/1", 4.0 }, { "1/2.", 3.0 }, { "1/2", 2.0 }, { "1/2T", 4.0 / 3.0 },
    { "1/4.", 1.5 }, { "1/4", 1.0 }, { "1/4T", 2.0 / 3.0 },
    { "1/8.", 0.75 }, { "1/8", 0.5 }, { "1/8T", 1.0 / 3.0 },
    { "1/16.", 0.375 }, { "1/16", 0.25 }, { "1/16T", 1.0 / 6.0 }, { "1/32", 0.125 } };

int Studio400Processor::delayTimeParam (int module) const
{
    if (module < 0 || module >= (int) modules.size()) return -1;
    const auto* fx = modules[(size_t) module].fx();
    if (fx == nullptr) return -1;
    for (int i = 0; i < fx->numParams; ++i)
        if (getKind (module, fx->params[i].number) == s400::ValueKind::ms16)
            return fx->params[i].number;
    return -1;
}

void Studio400Processor::setSyncDivision (int module, int division)
{
    if (module < 0 || module >= 16) return;
    syncDiv[(size_t) module] = juce::jlimit (0, numDivisions - 1, division);
    lastSyncMs = 0.0;
    lastSyncWarning.clear();
    applySync();
    sendChangeMessage();
}

// Delay Time follows the song tempo: ms = 60000 / BPM x quarters. Sent only when it changes, at most every 150 ms.
void Studio400Processor::applySync()
{
    const double bpm = hostBpm.load();
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (bpm <= 0.0 || import.active || now < quietUntilMs || now - lastSyncMs < 150.0)
        return;
    for (int m = 0; m < (int) modules.size() && m < 16; ++m)
    {
        const int d = syncDiv[(size_t) m];
        const int p = delayTimeParam (m);
        if (d <= 0 || p < 0) continue;
        int ms = juce::roundToInt (60000.0 / bpm * divisions[d].quarters);
        const int max = s400::maxDelayMs (modules[(size_t) m].fx());
        if (max > 0 && ms > max)
        {
            const auto w = "Slot " + juce::String (m + 1) + ": " + divisions[d].name + " at " + juce::String (bpm, 1) + " BPM = " + juce::String (ms)
                           + " ms, longer than this delay (" + juce::String (max) + " ms max): set to " + juce::String (max) + " ms. Choose a longer delay in FX Type";
            if (w != lastSyncWarning) { lastSyncWarning = w; status (w); }
            ms = max;
        }
        if (getValue (m, p) != ms)
        {
            setValue (m, p, ms);
            lastSyncMs = now;
            sendChangeMessage();
        }
    }
}

//==============================================================================
// MIDI ports

void Studio400Processor::setOutputPort (const juce::String& identifier)
{
    std::unique_ptr<juce::MidiOutput> port;
    juce::String name;
    if (identifier.isNotEmpty())
        if ((port = juce::MidiOutput::openDevice (identifier)) != nullptr)
            name = port->getName();
    {
        const juce::SpinLock::ScopedLockType lock (portLock);
        std::swap (midiOut, port);
    }
    outPortId = identifier;
    outPortName = name;
    rememberSettings();
}

void Studio400Processor::setInputPort (const juce::String& identifier)
{
    if (midiIn != nullptr)
        midiIn->stop();
    {
        const juce::SpinLock::ScopedLockType lock (portLock);
        midiIn.reset();
    }
    juce::String name;
    if (identifier.isNotEmpty())
        if (auto port = juce::MidiInput::openDevice (identifier, this))
        {
            name = port->getName();
            port->start();
            const juce::SpinLock::ScopedLockType lock (portLock);
            midiIn = std::move (port);
        }
    inPortId = identifier;
    inPortName = name;
    rememberSettings();
}

bool Studio400Processor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }
bool Studio400Processor::isInputOpen() const { return midiIn != nullptr || testSink != nullptr; }

// Plug-in validators load the plug-in and exercise it: with the hardware ports open that could send
// SysEx to the unit, so under a validator no port is ever opened.
bool Studio400Processor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval") || host.contains ("_test");
}

void Studio400Processor::openPortsFromSettings()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    const auto out = findDevice (juce::MidiOutput::getAvailableDevices(), s->getValue ("outPort"), s->getValue ("outPortName"));
    const auto in = findDevice (juce::MidiInput::getAvailableDevices(), s->getValue ("inPort"), s->getValue ("inPortName"));
    setOutputPort (out);
    setInputPort (in);
}

void Studio400Processor::rememberSettings()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    s->setValue ("outPort", outPortId);
    s->setValue ("outPortName", outPortName);
    s->setValue ("inPort", inPortId);
    s->setValue ("inPortName", inPortName);
    s->setValue ("sysexChannel", sysexChannel.load());
    s->saveIfNeeded();
}

void Studio400Processor::setSysexChannel (int ch)
{
    sysexChannel = juce::jlimit (1, 16, ch);
    rememberSettings();
}

void Studio400Processor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

void Studio400Processor::send (const juce::MidiMessage& m)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    if (testSink != nullptr)
        testSink (m);
    else if (midiOut != nullptr)
        midiOut->sendMessageNow (m);
    else
        return;
    midiOutActivity = true;
}

void Studio400Processor::queue (const sx::Bytes& b, bool coalesce)
{
    const juce::ScopedLock sl (queueLock);
    if (coalesce)
    {
        // A newer value of the same parameter (same header, module and parameter) or the same request
        // replaces the queued one: dragging a knob must not pile up messages.
        const bool param = b.size() == 14 && b[6] == sx::proc::param;
        const long compare = param ? 11 : (long) b.size();
        for (auto& q : outQueue)
            if (q.size() == b.size() && std::equal (b.begin(), b.begin() + compare, q.begin()))
            {
                q = b;
                return;
            }
    }
    outQueue.push_back (b);
}

void Studio400Processor::senderTick (double nowMs)
{
    if (! isOutputOpen() || nowMs < nextSendMs)
        return;
    sx::Bytes next;
    {
        const juce::ScopedLock sl (queueLock);
        if (outQueue.empty())
            return;
        next = std::move (outQueue.front());
        outQueue.pop_front();
    }
    send (toMidi (next));
    nextSendMs = nowMs + gapMs;
}

//==============================================================================
// Requests (message thread)

void Studio400Processor::requestGet()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the port to the Studio 400");
        return;
    }
    get = Get::config;
    getStartedMs = juce::Time::getMillisecondCounterHiRes();
    queue (sx::simple (sysexChannel, sx::proc::requestConfig));
    queue (sx::simple (sysexChannel, sx::proc::requestInputLevels));
}

void Studio400Processor::setValue (int module, int parameter, int value)
{
    if (module < 0 || module >= (int) modules.size())
        return;
    auto& m = modules[(size_t) module];
    const auto* fx = m.fx();
    const auto kind = s400::kindIn (fx, parameter, m.values.size());
    auto range = s400::rangeOf (kind);
    if (kind == s400::ValueKind::ms16 && s400::maxDelayMs (fx) > 0)
        range.hi = s400::maxDelayMs (fx);
    value = juce::jlimit (range.lo, range.hi, value);
    const auto slots = s400::layoutOf (fx, m.values.size());
    const bool mapped = fx != nullptr && parameter < (int) slots.size() && slots[(size_t) parameter].offset >= 0
                        && slots[(size_t) parameter].offset + slots[(size_t) parameter].width <= (int) m.values.size();
    int oldValue = 0;
    if (mapped)
    {
        oldValue = getValue (module, parameter);
        if (oldValue == value)
            return;
        s400::writeParam (fx, m.values, parameter, value);
    }
    else
    {
        // No known layout: the parameter number is the byte position.
        if (parameter >= (int) m.values.size())
            m.values.resize ((size_t) parameter + 1, 0);
        if (m.values[(size_t) parameter] == value)
            return;
        m.values[(size_t) parameter] = value;
    }
    reflectInAuto (module, parameter);
    if (! isOutputOpen())
        return;
    // 18h addresses a byte of the module's block (verified 5/12 with 17h: Delay Time is parameters 6 and 7,
    // high and low byte), so a two-byte value goes out as two messages, high byte first.
    const int offset = mapped ? slots[(size_t) parameter].offset : parameter;
    if (mapped && slots[(size_t) parameter].width == 2)
    {
        // The unit takes each byte at once, so the value in between (new high + old low, or old high + new low)
        // must stay within the delay's range: a jump such as 135 -> 366 ms in a 370 ms delay sent high byte
        // first passes through 391 ms and the unit drops it (seen 6/12 with Sync). Pick a safe order, or
        // go through low byte 0, which is always safe.
        const int hi = (value >> 8) & 0xff, lo = value & 0xff, oldHi = (oldValue >> 8) & 0xff, oldLo = oldValue & 0xff;
        const bool highFirstOk = ((hi << 8) | oldLo) <= range.hi, lowFirstOk = ((oldHi << 8) | lo) <= range.hi;
        auto byteMsg = [&] (int off, int v) { return sx::setParam (sysexChannel, module, off, v); };
        if (hi == oldHi)
            queue (byteMsg (offset + 1, lo));
        else if (highFirstOk)
        {
            queue (byteMsg (offset, hi), false);
            queue (byteMsg (offset + 1, lo), false);
        }
        else if (lowFirstOk)
        {
            queue (byteMsg (offset + 1, lo), false);
            queue (byteMsg (offset, hi), false);
        }
        else
        {
            queue (byteMsg (offset + 1, 0), false);
            queue (byteMsg (offset, hi), false);
            queue (byteMsg (offset + 1, lo), false);
        }
    }
    else
        queue (sx::setParam (sysexChannel, module, offset, value));
    // The unit sometimes drops a 18h that arrives while it is still busy with the previous one (6/12: a knob
    // turned down to 0 % left FX Level at 9 on the unit). Send the final value once more when the edit settles.
    if (! (m.isEffect() && (parameter == 1 || parameter == 2)))
    {
        const int width = mapped ? slots[(size_t) parameter].width : 1;
        auto it = std::find_if (settle.begin(), settle.end(), [&] (const Settle& x) { return x.module == module && x.offset == offset; });
        if (it == settle.end()) it = settle.insert (settle.end(), Settle { module, offset, width, value, 0.0 });
        it->width = width;
        it->value = value;
        it->atMs = juce::Time::getMillisecondCounterHiRes() + settleMs;
    }
    // A new effect type or default changes the module's whole parameter list: read it again.
    // The In Mode also changes the module's ID (06 = 0A/5A, 08 = 0A/5F, seen 5/12).
    // A new FX Type makes the unit load another effect ("Loading..."): wait longer before reading.
    if (m.isEffect() && parameter == 1)
    {
        // Like a LOAD: the unit shows "Loading..." and may ignore the first GET (seen 6/12), so ask again if needed.
        loadPending = true;
        loadTries = 0;
        regetAtMs = juce::Time::getMillisecondCounterHiRes() + 1500.0;
    }
    else if ((m.isEffect() && parameter == 2) || (m.classId >= 0x07 && m.classId <= 0x0a))
        regetAtMs = juce::Time::getMillisecondCounterHiRes() + 400.0;
}

int Studio400Processor::getValue (int module, int parameter) const
{
    if (module < 0 || module >= (int) modules.size())
        return 0;
    const auto& m = modules[(size_t) module];
    if (const auto* fx = m.fx())
        return s400::readParam (fx, m.values, parameter);
    return parameter >= 0 && parameter < (int) m.values.size() ? m.values[(size_t) parameter] : 0;
}

void Studio400Processor::AutoListener::parameterValueChanged (int, float v)
{
    // Any thread (the host's automation): only noted here, applied on the message thread.
    if (! owner.updatingAutoFromEditor)
        owner.autoPending[(size_t) slot] = v;
}

std::pair<int, int> Studio400Processor::rangeFor (int module, int parameter) const
{
    auto r = s400::rangeOf (getKind (module, parameter));
    if (getKind (module, parameter) == s400::ValueKind::ms16 && module >= 0 && module < (int) modules.size()
        && s400::maxDelayMs (modules[(size_t) module].fx()) > 0)
        r.hi = s400::maxDelayMs (modules[(size_t) module].fx());
    return { r.lo, r.hi };
}

void Studio400Processor::applyAutomation()
{
    // The values a host restores with a project are not sent: only moves after loading are.
    const bool settling = juce::Time::getMillisecondCounterHiRes() - quietUntilMs < 0.0;
    for (int i = 0; i < numAutoSlots; ++i)
    {
        const float v = autoPending[(size_t) i].exchange (-1.0f);
        if (settling) continue;
        const auto a = autoSlots[(size_t) i];
        if (v < 0.0f || a.module < 0 || a.module >= (int) modules.size())
            continue;
        const auto [lo, hi] = rangeFor (a.module, a.parameter);
        applyingAutomation = true;
        setValue (a.module, a.parameter, lo + juce::roundToInt (v * (float) (hi - lo)));
        applyingAutomation = false;
        autoChanged = true;   // the editor shows the new value
    }
    if (autoChanged) { autoChanged = false; sendChangeMessage(); }
}

void Studio400Processor::reflectInAuto (int module, int parameter)
{
    const int slot = autoSlotOf (module, parameter);
    if (slot < 0 || applyingAutomation)
        return;
    const auto [lo, hi] = rangeFor (module, parameter);
    const float norm = hi > lo ? (float) (getValue (module, parameter) - lo) / (float) (hi - lo) : 0.0f;
    if (std::abs (autoParams[(size_t) slot]->get() - norm) < 1.0e-6f)
        return;
    updatingAutoFromEditor = true;
    autoParams[(size_t) slot]->setValueNotifyingHost (norm);
    updatingAutoFromEditor = false;
    autoChanged = true;
}

void Studio400Processor::assignAuto (int slot, int module, int parameter)
{
    if (slot < 0 || slot >= numAutoSlots)
        return;
    // One parameter drives at most one slot.
    for (auto& a : autoSlots)
        if (a.module == module && a.parameter == parameter)
            a = {};
    autoSlots[(size_t) slot] = module < 0 ? AutoSlot {} : AutoSlot { module, parameter };
    if (module >= 0)
        reflectInAuto (module, parameter);
    sendChangeMessage();
}

int Studio400Processor::autoSlotOf (int module, int parameter) const
{
    for (int i = 0; i < numAutoSlots; ++i)
        if (autoSlots[(size_t) i].module == module && autoSlots[(size_t) i].parameter == parameter)
            return i;
    return -1;
}

s400::ValueKind Studio400Processor::getKind (int module, int parameter) const
{
    if (module < 0 || module >= (int) modules.size())
        return s400::ValueKind::raw;
    const auto& m = modules[(size_t) module];
    if (m.classId == 0x01)
        return m.values.size() == 64 ? s400::modifierKind (parameter) : s400::ValueKind::modifier;
    if (m.classId >= 0x07 && m.classId <= 0x0a && parameter == 0)
        return s400::ValueKind::inMode;
    if (m.classId >= 0x02 && m.classId <= 0x05)
        return parameter == 0 ? s400::ValueKind::outMode : parameter == 1 ? s400::ValueKind::percent : s400::ValueKind::raw;
    return s400::kindIn (m.fx(), parameter, m.values.size());
}

void Studio400Processor::selectProgram (int bank, int number)
{
    bank = juce::jlimit (0, 1, bank);
    number = juce::jlimit (0, bank == 0 ? 99 : 190, number);
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the port to the Studio 400");
        return;
    }
    programBank = bank;
    programNumber = number;
    programName.clear();
    loadPending = true;
    queue (sx::selectProgram (sysexChannel, bank, number), false);
    queue (sx::requestProgram (sysexChannel, bank, number), false);
    // The unit shows "Loading..." for a moment after a program change and ignores requests (seen 5/12): ask later.
    loadTries = 0;
    regetAtMs = juce::Time::getMillisecondCounterHiRes() + 1000.0;
    sendChangeMessage();
}

void Studio400Processor::requestUndo()
{
    if (! isOutputOpen())
        return;
    queue (sx::simple (sysexChannel, sx::proc::resetProgram), false);
    regetAtMs = juce::Time::getMillisecondCounterHiRes() + 300.0;
    status ("Edits undone: the unit reloaded the stored program");
}

void Studio400Processor::pressKey (uint8_t code)
{
    if (! isOutputOpen())
        return;
    queue (sx::keyScan (sysexChannel, code), false);
    // The unit does not report its BYPASS/COMPARE state: follow the presses sent from here.
    lastKey = code;
    if (code == s400::sysex::key::bypass) bypassOn = ! bypassOn;
    if (code == s400::sysex::key::compare) compareOn = ! compareOn;
    sendChangeMessage();
}

juce::File Studio400Processor::getDataFolder() const
{
    if (dataFolderForTest != juce::File()) return dataFolderForTest;
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Studio 400 Editor");
}

void Studio400Processor::requestBackup()
{
    if (! isOutputOpen() || ! isInputOpen())
    {
        status ("BACKUP needs both MIDI ports");
        return;
    }
    backup = {};
    backup.active = true;
    backup.startedMs = juce::Time::getMillisecondCounterHiRes();
    queue (sx::simple (sysexChannel, sx::proc::requestUtilities), false);
    queue (sx::simple (sysexChannel, sx::proc::requestInputLevels), false);
    queue (sx::simple (sysexChannel, sx::proc::requestBulk), false);
    status ("Backup: waiting for the bulk dump (can take minutes)");
}

void Studio400Processor::finishBackupIfComplete (bool timedOut)
{
    if (! backup.active || (backup.bulk.isEmpty() && ! timedOut))
        return;
    backup.active = false;
    if (backup.bulk.isEmpty())
    {
        status ("Backup: no bulk dump from the unit (check SysEx DevChnl and MIDI Merge)");
        return;
    }
    const auto folder = getDataFolder().getChildFile ("Backup " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
    folder.createDirectory();
    folder.getChildFile ("User programs (bulk).syx").replaceWithData (backup.bulk.getData(), backup.bulk.getSize());
    if (! backup.utilities.isEmpty())
        folder.getChildFile ("Utilities.syx").replaceWithData (backup.utilities.getData(), backup.utilities.getSize());
    if (! backup.levels.isEmpty())
        folder.getChildFile ("Input levels.syx").replaceWithData (backup.levels.getData(), backup.levels.getSize());
    status ("Backup saved: " + folder.getFileName() + " (" + juce::String ((int) backup.bulk.getSize()) + " bytes)");
}

//==============================================================================
// Incoming

void Studio400Processor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (m.isProgramChange())
    {
        // The unit sends a Program Change when a program is picked on its panel (if its MIDI out does):
        // follow it so the editor shows the right program.
        pendingProgramChange = m.getProgramChangeNumber();
        midiInActivity = true;
        return;
    }
    if (! m.isSysEx())
        return;
    midiInActivity = true;
    const juce::ScopedLock sl (inLock);
    incoming.emplace_back (m.getRawData(), (size_t) m.getRawDataSize());
}

void Studio400Processor::resendSettled (double nowMs)
{
    for (auto it = settle.begin(); it != settle.end();)
    {
        if (nowMs < it->atMs) { ++it; continue; }
        if (isOutputOpen() && ! import.active)
        {
            if (it->width == 2)
            {
                queue (sx::setParam (sysexChannel, it->module, it->offset, (it->value >> 8) & 0xff), false);
                queue (sx::setParam (sysexChannel, it->module, it->offset + 1, it->value & 0xff), false);
            }
            else
                queue (sx::setParam (sysexChannel, it->module, it->offset, it->value));
        }
        it = settle.erase (it);
    }
}

void Studio400Processor::timerCallback()
{
    resendSettled (juce::Time::getMillisecondCounterHiRes());
    std::vector<juce::MemoryBlock> batch;
    {
        const juce::ScopedLock sl (inLock);
        std::swap (batch, incoming);
        for (const auto& b : batch)
            log.push_back (b);
    }
    for (const auto& raw : batch)
        handle (sx::parse (static_cast<const uint8_t*> (raw.getData()), raw.getSize()), raw);

    const int pc = pendingProgramChange.exchange (-1);
    if (pc >= 0)
    {
        // Identity Program Map read from the unit on 5/12: 0-99 = User 1-100, 100-127 = Factory 1-28.
        programBank = pc < 100 ? 0 : 1;
        programNumber = pc < 100 ? pc : pc - 100;
        programName.clear();
        loadPending = true;
        if (isOutputOpen())
        {
            queue (sx::requestProgram (sysexChannel, programBank, programNumber), false);
            regetAtMs = juce::Time::getMillisecondCounterHiRes() + 300.0;
        }
        sendChangeMessage();
    }

    applyAutomation();
    applySync();

    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (regetAtMs > 0.0 && now >= regetAtMs)
    {
        regetAtMs = 0.0;
        // The name asked right after the program change is often lost while the unit loads: ask again.
        if (loadPending && programBank >= 0 && programNumber >= 0 && programName.trim().isEmpty())
            queue (sx::requestProgram (sysexChannel, programBank, programNumber), false);
        requestGet();
    }
    if (get != Get::idle && now - getStartedMs > replyTimeoutMs && loadPending && ! import.active && loadTries < 2)
    {
        ++loadTries;   // after LOAD (or a preset recall) the unit may still be loading: ask again
        get = Get::idle;
        regetAtMs = now + 500.0;
    }
    else if (get != Get::idle && now - getStartedMs > replyTimeoutMs && import.active)
        get = Get::idle;   // IMPORT has its own retries
    else if (get != Get::idle && now - getStartedMs > replyTimeoutMs)
    {
        status (get == Get::config ? "No answer to GET: check the MIDI IN port, SysEx DevChnl and MIDI Merge OFF"
                                   : "Module list received, but no values (24h)");
        get = Get::idle;
    }
    if (backup.active && now - backup.startedMs > backupTimeoutMs)
        finishBackupIfComplete (true);
    if (import.active && import.preGet && now - import.stepStartedMs > 6000.0)
    {
        import.restoreFile = juce::File();   // edit buffer not read: no backup, and nothing put back at the end
        import.preGet = false;
        importStep (import.first);
    }
    if (import.active && ! import.preGet && import.tries < 3 && now - import.stepStartedMs > 2500.0 * (import.tries + 1))
    {
        ++import.tries;   // no values yet: ask again
        if (programName.trim().isEmpty())
            queue (sx::requestProgram (sysexChannel, programBank, programNumber), false);
        requestGet();
    }
    if (import.active && ! import.preGet && now - import.stepStartedMs > 10000.0)
    {
        ++import.done;   // no answer for this program: skip it
        if (import.current < import.last) importStep (import.current + 1);
        else importFinish ("Import done (some programs did not answer)");
    }
}

void Studio400Processor::handle (const sx::Parsed& p, const juce::MemoryBlock& raw)
{
    using K = sx::Parsed::Kind;
    if (p.kind == K::none || p.kind == K::foreign)
        return;
    if (p.channel != sysexChannel.load())
        status ("The unit answers on SysEx channel " + juce::String (p.channel) + ": channel set to match");
    if (p.channel != sysexChannel.load())
        setSysexChannel (p.channel);

    switch (p.kind)
    {
        case K::config:
        {
            std::vector<ModuleState> next;
            for (const auto& m : p.modules)
            {
                ModuleState s;
                s.classId = m.classId;
                s.effectId = m.effectId;
                // Keep the values of an unchanged module until 24h arrives.
                const auto i = next.size();
                if (i < modules.size() && modules[i].classId == m.classId && modules[i].effectId == m.effectId)
                    s.values = modules[i].values;
                next.push_back (std::move (s));
            }
            modules = std::move (next);
            std::vector<std::pair<int, int>> layout;
            for (const auto& m : p.modules) layout.emplace_back (m.classId, m.effectId);
            // Different effects without a LOAD or Program Change: the program was changed on the unit's panel,
            // and its number is not in the reply.
            if (! loadPending && ! unitLayout.empty() && layout != unitLayout)
            {
                programBank = -1;
                programNumber = -1;
                programName.clear();
            }
            unitLayout = std::move (layout);
            programKnown = true;
            if (! p.layoutOk)
                status ("Module list (26h) does not match the documented layout: " + hex (raw));
            // During IMPORT the module list can come late (the unit is still loading): ask for the values anyway.
            if (get == Get::config || import.active || loadPending)
            {
                get = Get::values;
                getStartedMs = juce::Time::getMillisecondCounterHiRes();
                queue (sx::requestAllParams (sysexChannel));
            }
            sendChangeMessage();
            break;
        }

        case K::allParams:
        {
            layoutConfirmed = p.layoutOk;
            if (p.requested == 0x7f)
            {
                for (size_t i = 0; i < p.modules.size(); ++i)
                {
                    if (i >= modules.size())
                        modules.emplace_back();
                    modules[i].values = p.modules[i].values;
                }
            }
            else if (p.requested < (int) modules.size() && ! p.modules.empty())
                modules[(size_t) p.requested].values = p.modules[0].values;
            loadPending = false;
            if (p.requested == 0x7f && ! pendingRecall.empty())
            {
                bool same = pendingRecall.size() == modules.size();
                for (size_t i = 0; same && i < modules.size(); ++i)
                    same = pendingRecall[i].classId == modules[i].classId && pendingRecall[i].effectId == modules[i].effectId;
                if (same)
                {
                    modules = std::move (pendingRecall);
                    programName = pendingRecallName;
                    sendAllValues();
                }
                else
                    status ("The program loaded for this preset now has other effects: values not sent");
                pendingRecall.clear();
                get = Get::idle;
                sendChangeMessage();
                break;
            }
            if (p.requested == 0x7f && import.active && import.preGet)
            {
                get = Get::idle;
                importSaveBefore();
                sendChangeMessage();
                break;
            }
            if (p.requested == 0x7f && import.active && programBank == import.bank && programNumber == import.current)
            {
                auto name = programName.trim();
                if (name.isEmpty()) name = "Program " + juce::String (import.current + 1);
                const auto safe = juce::File::createLegalFileName (name);
                const auto f = import.folder.getChildFile ((import.bank == 1 ? "F" : "U") + juce::String (import.current + 1).paddedLeft ('0', 3) + " " + safe + ".syx");
                if (saveProgramFile (f)) ++import.saved;
                ++import.done;
                get = Get::idle;
                if (import.current < import.last) importStep (import.current + 1);
                else importFinish ("Import done");
                sendChangeMessage();
                break;
            }
            if (get == Get::values || p.requested == 0x7f)
            {
                get = Get::idle;
                int count = 0;
                for (const auto& m : modules) count += (int) m.values.size();
                status (p.layoutOk ? "GET: " + juce::String ((int) modules.size()) + " modules, " + juce::String (count) + " values"
                                   : "GET: values (24h) do not match the documented layout, saved in the log");
            }
            sendChangeMessage();
            break;
        }

        case K::param:
            if (p.module < (int) modules.size())
            {
                auto& mod = modules[(size_t) p.module];
                auto& v = mod.values;
                // The parameter number of 18h is the byte position in the block.
                if (p.parameter >= (int) v.size())
                    v.resize ((size_t) p.parameter + 1, 0);
                v[(size_t) p.parameter] = p.value;
                sendChangeMessage();
            }
            break;

        case K::inputLevels:
            for (size_t i = 0; i < 4 && i < p.levels.size(); ++i)
                inputLevels[i] = p.levels[i];
            if (backup.active) backup.levels = raw;
            sendChangeMessage();
            break;

        case K::utilities:
            if (backup.active) backup.utilities = raw;
            break;

        case K::program:
            if (p.bank == programBank && p.program == programNumber)
                programName = p.name;
            sendChangeMessage();
            break;

        case K::bulk:
            if (backup.active)
            {
                backup.bulk = raw;
                finishBackupIfComplete (false);
            }
            else
                status ("Bulk dump received (" + juce::String ((int) raw.getSize()) + " bytes): in the log");
            break;

        case K::keyAccepted:
            if (p.keyCode == 0)
            {
                status ("The unit refused a button press");
                // Undo the state change of the refused press.
                if (lastKey == s400::sysex::key::bypass) bypassOn = ! bypassOn;
                if (lastKey == s400::sysex::key::compare) compareOn = ! compareOn;
                lastKey = 0;
                sendChangeMessage();
            }
            break;

        default:
            status ("SysEx " + juce::String::toHexString (p.procedure).toUpperCase() + "h received: in the log");
            break;
    }
}

//==============================================================================
// Log and status

int Studio400Processor::getLogCount() const
{
    const juce::ScopedLock sl (inLock);
    return (int) log.size();
}

bool Studio400Processor::saveLog (juce::File& written)
{
    juce::MemoryBlock all;
    {
        const juce::ScopedLock sl (inLock);
        for (const auto& b : log)
            all.append (b.getData(), b.getSize());
    }
    if (all.isEmpty())
        return false;
    const auto folder = getDataFolder().getChildFile ("Log");
    folder.createDirectory();
    written = folder.getChildFile ("Received " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".syx");
    return written.replaceWithData (all.getData(), all.getSize());
}

bool Studio400Processor::saveProgramFile (const juce::File& file) const
{
    if (modules.empty())
        return false;
    auto config = sx::header (1, sx::proc::config);
    sx::putSplit (config, (int) modules.size());
    for (const auto& m : modules) { sx::putSplit (config, m.classId); sx::putSplit (config, m.effectId); }
    config = sx::finish (config);
    auto values = sx::header (1, sx::proc::allParams);
    sx::putSplit (values, (int) modules.size());
    sx::putSplit (values, 0x7f);
    for (size_t i = 0; i < modules.size(); ++i)
    {
        sx::putSplit (values, (int) i);
        sx::putSplit (values, (int) modules[i].values.size());
        for (auto v : modules[i].values) sx::putSplit (values, v);
    }
    values = sx::finish (values);
    juce::MemoryBlock data (config.data(), config.size());
    data.append (values.data(), values.size());
    file.getParentDirectory().createDirectory();
    return file.replaceWithData (data.getData(), data.getSize());
}

bool Studio400Processor::readProgramFile (const juce::File& file, std::vector<ModuleState>& loaded)
{
    juce::MemoryBlock data;
    if (! file.loadFileAsData (data))
        return false;
    const auto* d = static_cast<const uint8_t*> (data.getData());
    loaded.clear();
    bool gotValues = false;
    for (size_t i = 0; i < data.getSize(); ++i)
    {
        if (d[i] != 0xf0) continue;
        size_t end = i;
        while (end < data.getSize() && d[end] != 0xf7) ++end;
        if (end >= data.getSize()) break;
        const auto p = sx::parse (d + i, end - i + 1);
        if (p.kind == sx::Parsed::Kind::config)
        {
            loaded.clear();
            for (const auto& m : p.modules) { ModuleState s; s.classId = m.classId; s.effectId = m.effectId; loaded.push_back (s); }
        }
        else if (p.kind == sx::Parsed::Kind::allParams && p.requested == 0x7f)
        {
            for (size_t m = 0; m < p.modules.size() && m < loaded.size(); ++m)
                loaded[m].values = p.modules[m].values;
            gotValues = ! loaded.empty();
        }
        i = end;
    }
    return gotValues;
}

bool Studio400Processor::openProgramFile (const juce::File& file)
{
    std::vector<ModuleState> loaded;
    if (! readProgramFile (file, loaded))
        return false;
    modules = std::move (loaded);
    programKnown = true;
    int b, n; juce::String name;
    parseOrigin (file.getFileNameWithoutExtension(), b, n, name);
    programName = name;
    sendChangeMessage();
    sendAllValues();
    return true;
}

//==============================================================================
// Presets

void Studio400Processor::parseOrigin (const juce::String& fileName, int& bank, int& number, juce::String& name)
{
    bank = number = -1;
    name = fileName;
    const auto c = fileName.substring (0, 1);
    const auto digits = fileName.substring (1, 4);
    if ((c == "U" || c == "F") && digits.containsOnly ("0123456789") && digits.length() == 3 && fileName.substring (4, 5) == " ")
    {
        bank = c == "U" ? 0 : 1;
        number = digits.getIntValue() - 1;
        name = fileName.substring (5).trim();
    }
}

int Studio400Processor::familiesOf (const juce::String& n)
{
    int f = 0;
    if (n.containsIgnoreCase ("Reverb") || n.containsIgnoreCase ("Rvb") || n == "PreDelay") f |= 1;
    if ((n.containsIgnoreCase ("Dly") || n.containsIgnoreCase ("Delay")) && n != "PreDelay") f |= 2;
    if (n.containsIgnoreCase ("Cho") || n.containsIgnoreCase ("Flange") || n.containsIgnoreCase ("Phaser") || n.containsIgnoreCase ("Rotary")
        || n.containsIgnoreCase ("Tremolo") || n.containsIgnoreCase ("Pan")) f |= 4;
    if (n.containsIgnoreCase ("Pitch") || n.containsIgnoreCase ("Detune") || n.containsIgnoreCase ("Dtn") || n.containsIgnoreCase ("Harmony")) f |= 8;
    if (n.containsIgnoreCase ("EQ")) f |= 16;
    if (n.containsIgnoreCase ("Compressor") || n == "Noise Gate") f |= 32;
    return f;
}

juce::String Studio400Processor::suggestedPresetName() const
{
    auto name = programName.trim();
    if (name.isEmpty()) name = "Program";
    if (programBank < 0 || programNumber < 0)
        return name;
    return (programBank == 0 ? "U" : "F") + juce::String (programNumber + 1).paddedLeft ('0', 3) + " " + name;
}

std::vector<Studio400Processor::PresetInfo> Studio400Processor::listPresets() const
{
    std::vector<PresetInfo> out;
    for (const auto& f : getProgramsFolder().findChildFiles (juce::File::findFiles, true, "*.syx"))
    {
        PresetInfo info;
        info.file = f;
        parseOrigin (f.getFileNameWithoutExtension(), info.bank, info.number, info.name);
        std::vector<ModuleState> mods;
        if (readProgramFile (f, mods))
        {
            int withDry = 0, dryZero = 0;
            juce::String inName, outName;
            for (const auto& m : mods)
            {
                if (m.classId >= 0x07 && m.classId <= 0x0a && ! m.values.empty())
                    inName = juce::String (s400::formatValue (s400::ValueKind::inMode, m.values[0])).fromFirstOccurrenceOf (" ", false, false);
                if (m.classId >= 0x02 && m.classId <= 0x05 && ! m.values.empty())
                    outName = juce::String (s400::formatValue (s400::ValueKind::outMode, m.values[0])).fromFirstOccurrenceOf (" ", false, false);
                if (! m.isEffect())
                    continue;
                info.effects << (info.effects.isEmpty() ? "" : " + ") << s400::shortFxName (m.effectId);
                const auto* fx = m.fx();
                const bool on = ! m.values.empty() && m.values[0] != 0;
                if (fx == nullptr || ! on || m.effectId == 0x7d || m.effectId == 0x7e)
                    continue;
                const juce::String fxName (fx->name);
                info.families |= familiesOf (fxName);
                if (fxName.startsWith ("St")) info.stereo = true;   // "Stereo ...", "St. ...", "StDual ..."
                for (int i = 0; i < fx->numParams; ++i)
                    if (juce::String (fx->params[i].name).equalsIgnoreCase ("Dry Level"))
                    {
                        ++withDry;
                        if (s400::readParam (fx, m.values, fx->params[i].number) == 0) ++dryZero;
                    }
            }
            if (outName.contains ("Stereo")) info.stereo = true;
            info.wet = withDry > 0 && dryZero == withDry;   // every active effect with a Dry Level has it at 0%
            if (inName.isNotEmpty() || outName.isNotEmpty())
                info.inOut = "In " + inName + " / Out " + outName;
        }
        out.push_back (info);
    }
    std::sort (out.begin(), out.end(), [] (const PresetInfo& a, const PresetInfo& b)
    {
        if ((a.bank >= 0) != (b.bank >= 0)) return a.bank >= 0;
        if (a.bank != b.bank) return a.bank < b.bank;
        if (a.number != b.number) return a.number < b.number;
        return a.name.compareIgnoreCase (b.name) < 0;
    });
    return out;
}

bool Studio400Processor::recallPreset (const juce::File& file, bool loadOriginFirst)
{
    std::vector<ModuleState> loaded;
    if (! readProgramFile (file, loaded))
    {
        status ("Not a Studio 400 program: " + file.getFileName());
        return false;
    }
    int bank, number; juce::String name;
    parseOrigin (file.getFileNameWithoutExtension(), bank, number, name);
    if (name.contains (" - before import")) name = name.upToFirstOccurrenceOf (" - before import", false, false).trim();
    bool same = unitLayout.size() == loaded.size();
    for (size_t i = 0; same && i < loaded.size(); ++i)
        same = unitLayout[i].first == loaded[i].classId && unitLayout[i].second == loaded[i].effectId;
    if ((same && ! loadOriginFirst) || ! isOutputOpen() || bank < 0)
    {
        modules = std::move (loaded);
        programKnown = true;
        programName = name;
        sendChangeMessage();
        if (! same && bank < 0 && isOutputOpen())
            status ("This preset has other effects and no program number: load a program with the same effects, then SEND");
        else
            sendAllValues();
        return true;
    }
    // Other effects: load the program it came from, then send the values once its GET is in.
    pendingRecall = std::move (loaded);
    pendingRecallName = name;
    selectProgram (bank, number);
    status ("Loading " + juce::String (bank == 0 ? "User " : "Factory ") + juce::String (number + 1) + " for its effects, then the preset values");
    return true;
}

void Studio400Processor::startImport (int from, int to, int bank)
{
    if (! isOutputOpen() || ! isInputOpen())
    {
        status ("IMPORT needs both MIDI ports");
        return;
    }
    import = {};
    import.active = true;
    import.bank = bank == 1 ? 1 : 0;
    const int top = import.bank == 1 ? 190 : 99;
    import.first = juce::jlimit (0, top, juce::jmin (from, to));
    import.last = juce::jlimit (0, top, juce::jmax (from, to));
    import.returnBank = programBank;
    import.returnNumber = programNumber;
    import.folder = getProgramsFolder().getChildFile ((import.bank == 1 ? "Factory " : "From the unit ") + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M"));
    import.folder.createDirectory();
    // Changing program loses the edits in the unit's edit buffer: read it first (the editor may show something
    // older), keep it here and put it back at the end.
    import.preGet = true;
    import.stepStartedMs = juce::Time::getMillisecondCounterHiRes();
    if (programBank >= 0 && programNumber >= 0 && programName.trim().isEmpty())
        queue (sx::requestProgram (sysexChannel, programBank, programNumber), false);   // so the backup has its name
    requestGet();
    status ("Import: reading the unit's edit buffer first");
}

void Studio400Processor::importSaveBefore()
{
    import.preGet = false;
    if (! modules.empty())
    {
        auto base = suggestedPresetName();
        if (base.contains (" - before import")) base = base.upToFirstOccurrenceOf (" - before import", false, false);
        const auto f = getProgramsFolder().getChildFile ("Before import")
                           .getChildFile (juce::File::createLegalFileName (base + " - before import "
                                                                              + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M")) + ".syx");
        if (saveProgramFile (f)) import.restoreFile = f;
    }
    importStep (import.first);
}

void Studio400Processor::importStep (int number)
{
    import.current = number;
    import.tries = 0;
    import.stepStartedMs = juce::Time::getMillisecondCounterHiRes();
    selectProgram (import.bank, number);   // asks for the values 1 s later
    status ("Import: " + juce::String (import.bank == 1 ? "Factory " : "User ") + juce::String (number + 1) + " (" + juce::String (import.done + 1) + " of " + juce::String (getImportTotal()) + ")");
}

void Studio400Processor::importFinish (const juce::String& why)
{
    const auto r = import;
    import.active = false;
    if (r.returnBank >= 0 && r.returnNumber >= 0)
    {
        if (r.restoreFile.existsAsFile())
            recallPreset (r.restoreFile, true);          // back to that program, with the edits it had
        else
            selectProgram (r.returnBank, r.returnNumber);
    }
    status (why + ": " + juce::String (r.saved) + " programs saved in " + r.folder.getFileName());
    sendChangeMessage();
}

void Studio400Processor::cancelImport()
{
    if (import.active)
        importFinish ("Import stopped");
}

void Studio400Processor::sendAllValues()
{
    if (! isOutputOpen())
    {
        status ("Program loaded in the editor: choose the MIDI OUT port and press SEND");
        return;
    }
    bool same = unitLayout.size() == modules.size();
    for (size_t i = 0; same && i < modules.size(); ++i)
        same = unitLayout[i].first == modules[i].classId && unitLayout[i].second == modules[i].effectId;
    if (! same)
    {
        // Only values can be sent: the effects of a module are not changed this way.
        status (unitLayout.empty() ? "Press GET first: the editor must know the unit's effects before sending"
                                   : "The unit's current program has different effects: load one with the same effects, then SEND");
        return;
    }
    int count = 0;
    for (size_t m = 0; m < modules.size(); ++m)
        for (size_t b = 0; b < modules[m].values.size(); ++b, ++count)
            queue (sx::setParam (sysexChannel, (int) m, (int) b, modules[m].values[b]));
    status ("Sending " + juce::String (count) + " values to the unit (edit buffer, nothing stored)");
}

void Studio400Processor::clearLog()
{
    const juce::ScopedLock sl (inLock);
    log.clear();
}

void Studio400Processor::status (const juce::String& s)
{
    statusQueue.add (s);
    sendChangeMessage();
}

juce::String Studio400Processor::takeStatus()
{
    if (statusQueue.isEmpty())
        return {};
    const auto s = statusQueue[statusQueue.size() - 1];
    statusQueue.clear();
    return s;
}

//==============================================================================
// State: the program as last read, so a project reopens with the same panel. Nothing is sent on load.

void Studio400Processor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree t ("Studio400State");
    t.setProperty ("bank", programBank, nullptr);
    t.setProperty ("number", programNumber, nullptr);
    t.setProperty ("name", programName, nullptr);
    t.setProperty ("known", programKnown, nullptr);
    {
        juce::StringArray s;
        for (auto d : syncDiv) s.add (juce::String (d));
        t.setProperty ("sync", s.joinIntoString (" "), nullptr);
        if (hostBpm.load() > 0.0) t.setProperty ("bpm", hostBpm.load(), nullptr);
    }
    for (const auto& m : modules)
    {
        juce::ValueTree c ("Module");
        c.setProperty ("class", m.classId, nullptr);
        c.setProperty ("effect", m.effectId, nullptr);
        juce::StringArray v;
        for (auto x : m.values) v.add (juce::String (x));
        c.setProperty ("values", v.joinIntoString (" "), nullptr);
        t.appendChild (c, nullptr);
    }
    for (int i = 0; i < numAutoSlots; ++i)
        if (autoSlots[(size_t) i].module >= 0)
        {
            juce::ValueTree a ("Auto");
            a.setProperty ("slot", i, nullptr);
            a.setProperty ("module", autoSlots[(size_t) i].module, nullptr);
            a.setProperty ("parameter", autoSlots[(size_t) i].parameter, nullptr);
            t.appendChild (a, nullptr);
        }
    juce::MemoryOutputStream out (dest, false);
    t.writeToStream (out);
}

void Studio400Processor::setStateInformation (const void* data, int size)
{
    const auto t = juce::ValueTree::readFromData (data, (size_t) size);
    if (! t.hasType ("Studio400State"))
        return;
    programBank = t.getProperty ("bank", -1);
    programNumber = t.getProperty ("number", -1);
    programName = t.getProperty ("name").toString();
    programKnown = t.getProperty ("known", false);
    modules.clear();
    autoSlots = {};
    syncDiv = {};
    {
        const auto s = juce::StringArray::fromTokens (t.getProperty ("sync").toString(), " ", "");
        for (int i = 0; i < s.size() && i < 16; ++i) syncDiv[(size_t) i] = juce::jlimit (0, numDivisions - 1, s[i].getIntValue());
        const double bpm = t.getProperty ("bpm", 0.0);
        if (bpm > 0.0 && hostBpm.load() <= 0.0) hostBpm = bpm;
    }
    quietUntilMs = juce::Time::getMillisecondCounterHiRes() + 1500.0;
    for (const auto& c : t)
    {
        if (c.hasType ("Auto"))
        {
            const int slot = c.getProperty ("slot", -1);
            if (slot >= 0 && slot < numAutoSlots)
                autoSlots[(size_t) slot] = { (int) c.getProperty ("module", -1), (int) c.getProperty ("parameter", -1) };
            continue;
        }
        ModuleState m;
        m.classId = c.getProperty ("class");
        m.effectId = c.getProperty ("effect");
        for (const auto& s : juce::StringArray::fromTokens (c.getProperty ("values").toString(), " ", ""))
            if (s.isNotEmpty())
                m.values.push_back (s.getIntValue());
        modules.push_back (std::move (m));
    }
    sendChangeMessage();
}

juce::AudioProcessorEditor* Studio400Processor::createEditor() { return new Studio400Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Studio400Processor(); }
