#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int senderIntervalMs = 2;

namespace StateIDs
{
const juce::Identifier mem { "memory" }, known { "known" }, tone { "currentTone" }, patch { "currentPatch" };
}

juce::String findDevice (const juce::Array<juce::MidiDeviceInfo>& devices, const juce::String& id, const juce::String& name)
{
    for (const auto& d : devices)
        if (id.isNotEmpty() && d.identifier == id)
            return d.identifier;
    for (const auto& d : devices)
        if (name.isNotEmpty() && d.name == name)
            return d.identifier;
    if (id.isEmpty() && name.isEmpty())
        for (const auto& d : devices)
            if (d.name.toLowerCase().contains ("s-550") || d.name.toLowerCase().contains ("s550"))
                return d.identifier;
    return {};
}

juce::String toHex (const uint8_t* d, size_t n) { return juce::String::toHexString (d, (int) n, 0); }

juce::File& dataFolderOverride()
{
    static juce::File f;
    return f;
}

std::vector<juce::MemoryBlock> splitSysex (const juce::MemoryBlock& data)
{
    std::vector<juce::MemoryBlock> out;
    const auto* d = static_cast<const uint8_t*> (data.getData());
    int start = -1;
    for (int i = 0; i < (int) data.getSize(); ++i)
    {
        if (d[i] == 0xf0)
            start = i;
        else if (d[i] == 0xf7 && start >= 0)
        {
            out.emplace_back (d + start, (size_t) (i - start + 1));
            start = -1;
        }
    }
    return out;
}

bool excluded (const s5::Param& p, bool tone)
{
    const juce::String id (p.id);
    if (p.size != 1)
        return true;   // sample points: shown, edited in the wave page later
    if (tone)
        return id.startsWith ("rec") || id.startsWith ("zoom") || id == "copySource" || id == "envZoom";
    return id == "copySource";
}
} // namespace

//==============================================================================

const std::vector<S5Processor::Def>& S5Processor::defs()
{
    static const std::vector<Def> d = []
    {
        std::vector<Def> v;
        for (const auto& p : s5::toneParams())
            if (! excluded (p, true))
                v.push_back ({ true, &p, "t_" + juce::String (p.id) });
        for (const auto& p : s5::patchParams())
            if (! excluded (p, false))
                v.push_back ({ false, &p, "p_" + juce::String (p.id) });
        return v;
    }();
    return d;
}

S5Processor::S5Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "S550Editor", createLayout()),
      mem ((size_t) memBytes, 0)
{
    const auto& ds = defs();
    dirty.reset (new std::atomic<bool>[ds.size()]);
    for (size_t i = 0; i < ds.size(); ++i)
    {
        dirty[i] = false;
        values.push_back (apvts.getRawParameterValue (ds[i].id));
        apvts.addParameterListener (ds[i].id, this);
        mirror.push_back (juce::roundToInt (values.back()->load()));
    }
    for (auto& k : known)
        k = false;

    juce::PropertiesFile::Options options;
    options.applicationName = "S-550 Editor";
    options.folderName = "Slopebox Audio";
    options.filenameSuffix = ".settings";
    options.osxLibrarySubFolder = "Application Support";
    appProperties.setStorageParameters (options);
    deviceId = juce::jlimit (0, 15, appProperties.getUserSettings()->getIntValue ("deviceId", 0));

    applyCurrent();
    openPortsFromState();
    juce::Timer::startTimerHz (30);
    juce::HighResolutionTimer::startTimer (senderIntervalMs);
}

S5Processor::~S5Processor()
{
    juce::HighResolutionTimer::stopTimer();
    juce::Timer::stopTimer();
    for (const auto& d : defs())
        apvts.removeParameterListener (d.id, this);
    if (midiIn != nullptr)
        midiIn->stop();
    const juce::SpinLock::ScopedLockType lock (portLock);
    midiIn.reset();
    midiOut.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout S5Processor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (size_t i = 0; i < defs().size(); ++i)
    {
        const auto& d = defs()[i];
        const int idx = (int) i;
        const String name = String (d.tone ? "Tone " : "Patch ") + d.p->name;
        const int def = juce::jlimit (d.p->min, d.p->max, 0);
        layout.add (std::make_unique<AudioParameterInt> (ParameterID { d.id, 1 }, name, d.p->min, d.p->max, def,
            AudioParameterIntAttributes().withStringFromValueFunction ([idx] (int v, int) { return valueText (idx, v); })));
    }
    return layout;
}

bool S5Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void S5Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // No audio and no MIDI from here: the S-550 comes back through the audio interface.
    buffer.clear();
    midi.clear();
}

double S5Processor::now() const { return testNowMs >= 0.0 ? testNowMs : juce::Time::getMillisecondCounterHiRes(); }

int S5Processor::paramIndex (const juce::String& id)
{
    const auto& ds = defs();
    for (size_t i = 0; i < ds.size(); ++i)
        if (ds[i].id == id)
            return (int) i;
    return -1;
}

int S5Processor::getValue (int idx) const
{
    if (idx < 0 || idx >= (int) values.size())
        return 0;
    return juce::roundToInt (values[(size_t) idx]->load());
}

void S5Processor::setValue (int idx, int v)
{
    if (idx < 0 || idx >= (int) values.size())
        return;
    const auto& d = defs()[(size_t) idx];
    if (auto* p = apvts.getParameter (d.id))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (d.p->min, d.p->max, v)));
}

juce::String S5Processor::valueText (int idx, int v)
{
    if (idx < 0 || idx >= (int) defs().size())
        return {};
    const auto& p = *defs()[(size_t) idx].p;
    // Envelope sustain/end points are stored 0-7 and shown as the point number 1-8, like the graph.
    if (juce::String (p.id).endsWith ("Sus") || juce::String (p.id).endsWith ("End"))
        return juce::String (v + 1);
    if (p.kind == s5::Kind::list && p.items != nullptr && v >= p.min && v <= p.max)
        return p.items[v - p.min];
    if (p.kind == s5::Kind::note)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (names[v % 12]) + juce::String (v / 12 - 1) + " (" + juce::String (v) + ")";
    }
    if (p.kind == s5::Kind::signedNumber && v > 0)
        return "+" + juce::String (v);
    return juce::String (v);
}

uint8_t S5Processor::encode (const s5::Param& p, int v)
{
    v = juce::jlimit (p.min, p.max, v);
    return (uint8_t) (p.kind == s5::Kind::signedNumber ? (uint8_t) (int8_t) v : v);
}

int S5Processor::decode (const s5::Param& p, uint8_t b)
{
    const int v = p.kind == s5::Kind::signedNumber ? (int) (int8_t) b : (int) b;
    return juce::jlimit (p.min, p.max, v);
}

// Any thread, the audio thread included (automation): only marks the value.
void S5Processor::parameterChanged (const juce::String& id, float)
{
    const int idx = paramIndex (id);
    if (idx < 0)
        return;
    dirty[(size_t) idx] = true;
    anyDirty = true;
}

// Sender thread: the changed values into the image, and out to the unit.
void S5Processor::processDirty()
{
    const auto& ds = defs();
    for (size_t i = 0; i < ds.size(); ++i)
    {
        if (! dirty[i].exchange (false))
            continue;
        const int v = juce::roundToInt (values[i]->load());
        if (mirror[i] == v)
            continue;
        mirror[i] = v;
        const auto& d = ds[i];
        const int index = d.tone ? curTone.load() : curPatch.load();
        const uint8_t b = encode (*d.p, v);
        {
            const juce::SpinLock::ScopedLockType lock (memLock);
            mem[(size_t) (memOffset (d.tone, index) + d.p->offset)] = b;
        }
        ++revision;
        queueBytes (d.tone ? s5::toneAddr (index) : s5::patchAddr (index), d.p->offset, &b, 1, true);
    }
}

// Writes the image of the current tone and patch into the parameters without sending anything back.
void S5Processor::applyCurrent()
{
    const auto& ds = defs();
    std::vector<int> v (ds.size());
    {
        const juce::SpinLock::ScopedLockType lock (memLock);
        for (size_t i = 0; i < ds.size(); ++i)
        {
            const auto& d = ds[i];
            const int at = memOffset (d.tone, d.tone ? curTone.load() : curPatch.load()) + d.p->offset;
            mirror[i] = v[i] = decode (*d.p, mem[(size_t) at]);
        }
    }
    for (size_t i = 0; i < ds.size(); ++i)
        if (auto* p = apvts.getParameter (ds[i].id))
            if (juce::roundToInt (values[i]->load()) != v[i])
                p->setValueNotifyingHost (p->convertTo0to1 ((float) v[i]));
    // What the host sent back as "changed" is the image itself: nothing to send.
    for (size_t i = 0; i < ds.size(); ++i)
        dirty[i] = false;
    appliedRevision = revision.load();
    sendChangeMessage();
}

//==============================================================================
// Memory

std::vector<uint8_t> S5Processor::getPatch (int n) const
{
    const juce::SpinLock::ScopedLockType lock (memLock);
    const auto at = mem.begin() + memOffset (false, n);
    return { at, at + s5::patchBytes };
}

std::vector<uint8_t> S5Processor::getTone (int n) const
{
    const juce::SpinLock::ScopedLockType lock (memLock);
    const auto at = mem.begin() + memOffset (true, n);
    return { at, at + s5::toneBytes };
}

std::vector<uint8_t> S5Processor::getFunction() const
{
    const juce::SpinLock::ScopedLockType lock (memLock);
    return { mem.begin() + functionAt, mem.begin() + functionAt + s5::functionBytes };
}

std::vector<uint8_t> S5Processor::getMidi() const
{
    const juce::SpinLock::ScopedLockType lock (memLock);
    return { mem.begin() + midiAt, mem.begin() + midiAt + s5::midiBytes };
}

juce::String S5Processor::patchName (int n) const
{
    const auto p = getPatch (n);
    return juce::String (s5::readText (p.data(), 0, s5::patchNameLen)).trimEnd();
}

juce::String S5Processor::toneName (int n) const
{
    const auto t = getTone (n);
    return juce::String (s5::readText (t.data(), 0, s5::toneNameLen)).trimEnd();
}

void S5Processor::selectTone (int n)
{
    n = juce::jlimit (0, s5::numTones - 1, n);
    curTone = n;
    applyCurrent();
    if (! isToneKnown (n) && isOutputOpen())
        queueRequest (s5::toneAddr (n), s5::toneSpan, pTone);
}

void S5Processor::selectPatch (int n)
{
    n = juce::jlimit (0, s5::numPatches - 1, n);
    curPatch = n;
    applyCurrent();
    if (! isPatchKnown (n) && isOutputOpen())
        queueRequest (s5::patchAddr (n), s5::patchSpan, pPatch);
    else
        followPatchTone();
}

std::vector<int> S5Processor::patchTones (int patch) const
{
    std::vector<int> out;
    if (! isPatchKnown (patch))
        return out;
    const auto p = getPatch (patch);
    const int km = p[0x0f];
    const bool second = km >= 1 && km <= 3;
    for (int row = 0; row < (second ? 2 : 1); ++row)
        for (int k = 0; k < s5::numKeys; ++k)
        {
            const int t = p[(size_t) ((row == 0 ? s5::patchKey1 : s5::patchKey2) + k)];
            if (t < 0 || t >= s5::numTones || std::find (out.begin(), out.end(), t) != out.end())
                continue;
            if (isToneKnown (t) && getTone (t)[0x47] == 0 && toneName (t).isEmpty())
                continue;
            out.push_back (t);
        }
    std::sort (out.begin(), out.end());
    return out;
}

int S5Processor::middleCTone (int patch) const
{
    if (! isPatchKnown (patch))
        return -1;
    return getPatch (patch)[(size_t) (s5::patchKey1 + 60 - s5::firstKey)];
}

void S5Processor::followPatchTone()
{
    const int patch = curPatch.load();
    const auto ts = patchTones (patch);
    if (ts.empty() || std::find (ts.begin(), ts.end(), curTone.load()) != ts.end())
        return;
    const int mc = middleCTone (patch);
    selectTone (std::find (ts.begin(), ts.end(), mc) != ts.end() ? mc : ts.front());
}

void S5Processor::setToneName (const juce::String& s)
{
    uint8_t b[s5::toneNameLen];
    for (int i = 0; i < s5::toneNameLen; ++i)
        b[i] = (uint8_t) (i < s.length() && s[i] >= 32 && s[i] < 127 ? s[i] : ' ');
    const int n = curTone.load();
    {
        const juce::SpinLock::ScopedLockType lock (memLock);
        std::copy (b, b + s5::toneNameLen, mem.begin() + memOffset (true, n));
    }
    ++revision;
    queueBytes (s5::toneAddr (n), 0, b, s5::toneNameLen, true);
    sendChangeMessage();
}

void S5Processor::setPatchName (const juce::String& s)
{
    uint8_t b[s5::patchNameLen];
    for (int i = 0; i < s5::patchNameLen; ++i)
        b[i] = (uint8_t) (i < s.length() && s[i] >= 32 && s[i] < 127 ? s[i] : ' ');
    const int n = curPatch.load();
    {
        const juce::SpinLock::ScopedLockType lock (memLock);
        std::copy (b, b + s5::patchNameLen, mem.begin() + memOffset (false, n));
    }
    ++revision;
    queueBytes (s5::patchAddr (n), 0, b, s5::patchNameLen, true);
    sendChangeMessage();
}

void S5Processor::setKey (int row, int key, int tone) { setKeys (row, key, key, tone); }

void S5Processor::setKeys (int row, int fromKey, int toKey, int tone)
{
    if (fromKey > toKey)
        std::swap (fromKey, toKey);
    fromKey = juce::jlimit (0, s5::numKeys - 1, fromKey);
    toKey = juce::jlimit (0, s5::numKeys - 1, toKey);
    const int n = curPatch.load();
    const int first = (row == 0 ? s5::patchKey1 : s5::patchKey2) + fromKey;
    const int count = toKey - fromKey + 1;
    std::vector<uint8_t> b ((size_t) count, (uint8_t) juce::jlimit (0, s5::numTones - 1, tone));
    {
        const juce::SpinLock::ScopedLockType lock (memLock);
        std::copy (b.begin(), b.end(), mem.begin() + memOffset (false, n) + first);
    }
    ++revision;
    queueBytes (s5::patchAddr (n), first, b.data(), count, true);
    sendChangeMessage();
}

void S5Processor::setPartValue (PartField f, int part, int value)
{
    if (! isFunctionKnown() || part < 0 || part > 7)
        return;
    const int off = (f == partChannel ? s5::fnMultiCh : f == partPatch ? s5::fnMultiPatch : s5::fnMultiLevel) + part;
    const uint8_t b = (uint8_t) (f == partChannel ? juce::jlimit (0, 16, value)
                                 : f == partPatch ? juce::jlimit (0, s5::numPatches - 1, value) : juce::jlimit (0, 127, value));
    {
        const juce::SpinLock::ScopedLockType lock (memLock);
        mem[(size_t) (functionAt + off)] = b;
    }
    ++revision;
    queueBytes (s5::functionBase, off, &b, 1, true);
    sendChangeMessage();
}

void S5Processor::setVoiceMode (int value)
{
    if (! isFunctionKnown())
        return;
    const uint8_t b = (uint8_t) juce::jlimit (0, 23, value);
    {
        const juce::SpinLock::ScopedLockType lock (memLock);
        mem[(size_t) (functionAt + s5::fnVoiceMode)] = b;
    }
    ++revision;
    queueBytes (s5::functionBase, s5::fnVoiceMode, &b, 1, true);
    sendChangeMessage();
}

void S5Processor::setPoints (int start, int loop, int end)
{
    const int n = curTone.load();
    if (! isToneKnown (n))
    {
        status ("Read the tone first (GET or GET ALL): its points are not known yet");
        return;
    }
    auto t = getTone (n);
    const int top = juce::jlimit (0, s5::segmentsPerBank - 1, (int) t[0x0e]);
    const int len = juce::jlimit (1, s5::segmentsPerBank - top, (int) t[0x0f]);
    // Points count from the start of the tone's first segment (verified on Ale's backup: start 0 with
    // segment top > 0, end never above segment length x 12288 - 1).
    const int hi = len * s5::samplesPerSegment - 1;   // last sample of the last segment (36863 for 3)
    juce::ignoreUnused (top);
    end = juce::jlimit (4, hi, end);
    start = juce::jlimit (0, end - 4, start);
    loop = juce::jlimit (start, end - 4, loop);
    uint8_t pts[9];
    auto put = [] (uint8_t* p, int v) { p[0] = (uint8_t) ((v >> 16) & 0xff); p[1] = (uint8_t) ((v >> 8) & 0xff); p[2] = (uint8_t) (v & 0xff); };
    put (pts, start);
    put (pts + 3, end);
    put (pts + 6, loop);
    // Loop length = end - loop (8 of 13 tones on Ale's disk). A one-shot tone with no loop (loop 0,
    // length 0) keeps length 0 unless its loop point is moved.
    const int oldLoop = (t[0x16] << 16) | (t[0x17] << 8) | t[0x18], oldLen = (t[0x66] << 16) | (t[0x67] << 8) | t[0x68];
    const bool writeLength = ! (oldLen == 0 && oldLoop == 0 && loop == 0);
    uint8_t ll[3];
    put (ll, loopLengthFor (loop, end));
    {
        const juce::SpinLock::ScopedLockType lock (memLock);
        std::copy (pts, pts + 9, mem.begin() + memOffset (true, n) + 0x10);
        if (writeLength)
            std::copy (ll, ll + 3, mem.begin() + memOffset (true, n) + 0x66);
    }
    ++revision;
    queueBytes (s5::toneAddr (n), 0x10, pts, 9, true);
    if (writeLength)
        queueBytes (s5::toneAddr (n), 0x66, ll, 3, true);
    sendChangeMessage();
}

void S5Processor::setPatchOutput (int patch, int value)
{
    if (patch == curPatch.load())
    {
        setValue (paramIndex ("p_outAssign"), value);
        return;
    }
    if (! isPatchKnown (patch))
        return;
    const uint8_t b = (uint8_t) juce::jlimit (0, 8, value);
    {
        const juce::SpinLock::ScopedLockType lock (memLock);
        mem[(size_t) (memOffset (false, patch) + 0xf3)] = b;
    }
    ++revision;
    queueBytes (s5::patchAddr (patch), 0xf3, &b, 1, true);
    sendChangeMessage();
}

// MIDI thread (or a file): DT1 data into the image. Addresses outside patches/tones/function/MIDI are ignored.
bool S5Processor::storeIncoming (const s5::Parsed& p)
{
    if ((p.address & 1) != 0 || p.nibbles.size() < 2)
        return false;
    if (s5::locate (p.address).area == s5::Area::wave)
    {
        // Samples: two bytes each, at sample index (address - bank) / 2.
        const auto loc = s5::locate (p.address);
        if (loc.index < 0 || loc.index >= s5::numWaveBanks)
            return false;
        {
            const juce::SpinLock::ScopedLockType lock (memLock);
            for (size_t i = 0; i + 1 < p.nibbles.size(); i += 2)
            {
                const int at = loc.byteOffset + (int) i / 2;
                if (at >= 0 && at < s5::samplesPerBank)
                    wave[(size_t) (loc.index * s5::samplesPerBank + at)] = (int16_t) s5::getSample (&p.nibbles[i]);
            }
        }
        ++waveRevision;
        return true;
    }
    bool any = false, current = false;
    {
        const juce::SpinLock::ScopedLockType lock (memLock);
        for (size_t i = 0; i + 1 < p.nibbles.size(); i += 2)
        {
            const auto loc = s5::locate (p.address + (uint32_t) i);
            int at = -1, k = -1;
            switch (loc.area)
            {
                case s5::Area::patch:
                    if (loc.index < s5::numPatches) { at = memOffset (false, loc.index) + loc.byteOffset; k = loc.index; current |= loc.index == curPatch.load(); }
                    break;
                case s5::Area::tone:
                    at = memOffset (true, loc.index) + loc.byteOffset; k = s5::numPatches + loc.index; current |= loc.index == curTone.load();
                    break;
                case s5::Area::function: at = functionAt + loc.byteOffset; k = s5::numPatches + s5::numTones; break;
                case s5::Area::midi:     at = midiAt + loc.byteOffset;     k = s5::numPatches + s5::numTones + 1; break;
                case s5::Area::none: case s5::Area::sw: case s5::Area::wave: break;
            }
            if (at < 0 || at >= memBytes)
                continue;
            mem[(size_t) at] = (uint8_t) (((p.nibbles[i] & 0x0f) << 4) | (p.nibbles[i + 1] & 0x0f));
            known[(size_t) k] = true;
            any = true;
        }
    }
    if (any)
    {
        ++revision;
        if (current)
            currentTouched = true;
    }
    return any;
}

//==============================================================================
// Ports and settings

void S5Processor::setOutputPort (const juce::String& identifier)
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
    sendChangeMessage();
}

void S5Processor::setInputPort (const juce::String& identifier)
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
    sendChangeMessage();
}

bool S5Processor::isOutputOpen() const { return midiOut != nullptr || testSink != nullptr; }
bool S5Processor::isInputOpen() const { return midiIn != nullptr || testSink != nullptr; }

// Under a plug-in validator no port is ever opened: it moves every parameter.
bool S5Processor::isHostedByValidator()
{
    const auto host = juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toLowerCase();
    return host.contains ("auval") || host.contains ("pluginval") || host.contains ("_test") || host.contains ("_snapshot");
}

void S5Processor::openPortsFromState()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    setOutputPort (findDevice (juce::MidiOutput::getAvailableDevices(), s->getValue ("outPort"), s->getValue ("outPortName")));
    setInputPort (findDevice (juce::MidiInput::getAvailableDevices(), s->getValue ("inPort"), s->getValue ("inPortName")));
}

void S5Processor::rememberSettings()
{
    if (isHostedByValidator())
        return;
    auto* s = appProperties.getUserSettings();
    s->setValue ("outPort", outPortId);
    s->setValue ("outPortName", outPortName);
    s->setValue ("inPort", inPortId);
    s->setValue ("inPortName", inPortName);
    s->setValue ("deviceId", deviceId.load());
    s->saveIfNeeded();
}

void S5Processor::setDeviceId (int d) { deviceId = juce::jlimit (0, 15, d); rememberSettings(); sendChangeMessage(); }

void S5Processor::setMidiOutputForTest (std::function<void (const juce::MidiMessage&)> sink)
{
    const juce::SpinLock::ScopedLockType lock (portLock);
    testSink = std::move (sink);
}

//==============================================================================
// Sending

namespace
{
struct KeyBytes { uint8_t cat, code, release; };   // release 0 = a single message
KeyBytes panelBytes (S5Processor::PanelKey k)
{
    switch (k)
    {
        case S5Processor::keyRight:   return { 0x01, 0x00, 0 };
        case S5Processor::keyLeft:    return { 0x01, 0x01, 0 };
        case S5Processor::keyUp:      return { 0x01, 0x02, 0 };
        case S5Processor::keyDown:    return { 0x01, 0x03, 0 };
        case S5Processor::keyMode:    return { 0x01, 0x0b, 0 };
        case S5Processor::keyMenu:    return { 0x01, 0x0c, 0 };
        case S5Processor::keySub:     return { 0x01, 0x0d, 0 };
        case S5Processor::keyCom:     return { 0x01, 0x0e, 0 };
        case S5Processor::keyExecute: return { 0x01, 0x0f, 0 };
        case S5Processor::keyInc:     return { 0x09, 0x04, 0x0c };
        case S5Processor::keyDec:     return { 0x09, 0x05, 0x0d };
    }
    return { 0x01, 0x0b, 0 };
}
}

void S5Processor::armExecute (bool on)
{
    executeArmedUntil = on ? now() + executeArmMs : -1.0;
}

bool S5Processor::isExecuteArmed() const
{
    return executeArmedUntil.load() >= 0.0 && now() <= executeArmedUntil.load();
}

int S5Processor::queuedPanelSteps() const
{
    const juce::ScopedLock sl (queueLock);
    return (int) std::count_if (outQueue.begin(), outQueue.end(), [] (const Out& q) { return q.panelStep; });
}

bool S5Processor::pressPanelKey (PanelKey k)
{
    // A key queued behind a read would reach the unit later, on a screen the user no longer sees.
    if (isBusy())
    {
        if (k == keyExecute)
            executeArmedUntil = -1.0;
        status ("Panel key not sent: wait for the reading from the S-550 to finish");
        return false;
    }
    if (k == keyExecute)
    {
        bool queued;
        {
            const juce::ScopedLock sl (queueLock);
            queued = ! outQueue.empty();
        }
        if (queued)
        {
            executeArmedUntil = -1.0;
            status ("EXECUTE not sent: other messages are still going to the S-550, try again");
            return false;
        }
        if (! isExecuteArmed())
        {
            executeArmedUntil = -1.0;
            status ("EXECUTE not sent: press ARM first (it confirms what the S-550 screen asks, disk included)");
            return false;
        }
        executeArmedUntil = -1.0;
    }
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the S-550 port in SETUP");
        return false;
    }
    const auto kb = panelBytes (k);
    if (kb.release != 0 && queuedPanelSteps() >= maxQueuedPanelSteps)
        return false;
    auto make = [this] (uint8_t cat, uint8_t code, double gap, bool step)
    {
        const uint8_t d[2] = { cat, code };
        Out o;
        o.msg = s5::dataMessage (deviceId.load(), s5::DT1, s5::swBase, d, 2);
        o.gapMs = gap;   // key -1: every press is sent, none replaces another
        o.panelStep = step;
        return o;
    };
    if (kb.release != 0)
    {
        // Press and release go in together, so a release always follows its press.
        const juce::ScopedLock sl (queueLock);
        outQueue.push_back (make (kb.cat, kb.code, 50.0, true));
        outQueue.push_back (make (kb.cat, kb.release, gapAfterDt1Ms, false));
    }
    else
        push (make (kb.cat, kb.code, gapAfterDt1Ms, false));
    return true;
}

bool S5Processor::isPanelKeyWrite (const s5::Parsed& p)
{
    if (p.cmd != s5::DT1 || p.address != s5::swBase || p.nibbles.size() != 2)
        return false;
    const uint8_t cat = p.nibbles[0], code = p.nibbles[1];
    if (cat == 0x01)
        return code <= 0x03 || (code >= 0x0b && code <= 0x0f);
    return cat == 0x09 && (code == 0x04 || code == 0x05 || code == 0x0c || code == 0x0d);
}

// The only function bytes the editor writes: voice mode, part channels, part patches, part levels.
bool S5Processor::isPlayPageWrite (const s5::Parsed& p)
{
    if (p.cmd != s5::DT1 || p.address < s5::functionBase || p.address >= s5::functionBase + s5::functionSpan || p.nibbles.empty())
        return false;
    const int first = (int) (p.address - s5::functionBase) / 2, last = first + (int) p.nibbles.size() / 2 - 1;
    auto inside = [&] (int a, int b) { return first >= a && last <= b; };
    return inside (s5::fnVoiceMode, s5::fnMultiPatch + 7) || inside (s5::fnMultiLevel, s5::fnMultiLevel + 7);
}

void S5Processor::sendNow (const s5::Bytes& b)
{
    // Last line of defence: data never goes to function, MIDI, the remote switches or the wave memory.
    if (auto p = s5::parse (b.data(), b.size()))
        if ((p->cmd == s5::DT1 || p->cmd == s5::DAT || p->cmd == s5::WSD) && p->address >= s5::functionBase
            && ! (p->address >= s5::toneBase && p->address < s5::swBase) && ! isPlayPageWrite (*p) && ! isPanelKeyWrite (*p))
        {
            status ("Blocked: the editor does not write MIDI settings, wave data or other function data");
            return;
        }
    const juce::MidiMessage m (b.data(), (int) b.size());
    {
        const juce::SpinLock::ScopedLockType lock (portLock);
        if (testSink != nullptr)
            testSink (m);
        else if (midiOut != nullptr)
            midiOut->sendMessageNow (m);
        else
            return;
    }
    midiOutActivity = true;
    monitor (true, b.data(), (int) b.size());
}

void S5Processor::push (Out o)
{
    const juce::ScopedLock sl (queueLock);
    if (! o.request && o.key >= 0)
        for (auto& q : outQueue)
            if (! q.request && q.key == o.key)
            {
                q.msg = std::move (o.msg);   // a newer value of something still waiting
                return;
            }
    outQueue.push_back (std::move (o));
}

void S5Processor::queueBytes (uint32_t blockAddr, int byteOffset, const uint8_t* bytes, int n, bool live)
{
    if (! isOutputOpen())
        return;
    const uint32_t a = blockAddr + (uint32_t) (2 * byteOffset);
    auto msgs = s5::dt1Block (deviceId.load(), a, bytes, (size_t) n, (size_t) dt1Nibbles);
    for (size_t i = 0; i < msgs.size(); ++i)
    {
        Out o;
        o.msg = std::move (msgs[i]);
        // A live change is keyed by its address and length: a newer one replaces it while it waits.
        o.key = live ? ((int64_t) (a + (uint32_t) i * dt1Nibbles) << 16) | (int64_t) n : -1;
        push (std::move (o));
    }
}

void S5Processor::queueRequest (uint32_t a, uint32_t size, Purpose purpose)
{
    Out o;
    o.request = true;
    o.msg = s5::rq1 (deviceId.load(), a, size);
    o.purpose = purpose;
    o.expectNibbles = (int) size;
    // The answer: 139 bytes for every 128 nibbles. Ale's unit sends about 0.55 ms per byte (slower than MIDI
    // speed: 32 patches took 9.7 s), so a wide margin; once data flows the idle timeout decides.
    o.timeoutMs = 1500.0 + (double) size * (139.0 / 128.0) * 0.6 * 1.5;
    busy = true;
    push (std::move (o));
}

void S5Processor::senderTick (double t)
{
    if (anyDirty.exchange (false))
        processDirty();

    const juce::ScopedLock sl (queueLock);
    if (awaiting)
    {
        const int got = receivedNibbles.load();
        if (got >= awaitingFor.expectNibbles)
            finish (true);
        else if (got > 0 && t - lastInMs.load() > answerIdleMs)
            finish (false);   // the unit stopped before the end
        else if (got == 0 && t >= awaitUntilMs)
            finish (false);   // no answer at all
        else if (t >= awaitStartMs + 3.0 * (awaitUntilMs - awaitStartMs))
            finish (false);   // far too slow
        else
            return;
    }
    if (t < nextSendMs || t - lastInMs.load() < quietAfterInputMs || outQueue.empty())
        return;

    Out o = std::move (outQueue.front());
    outQueue.pop_front();
    if (o.request)
        receivedNibbles = 0;
    sendNow (o.msg);
    nextSendMs = t + (double) o.msg.size() * msPerByte + o.gapMs;
    if (o.request)
    {
        awaiting = true;
        awaitStartMs = t;
        awaitUntilMs = nextSendMs + o.timeoutMs;
        awaitingFor = std::move (o);
    }
}

// queueLock held.
void S5Processor::finish (bool ok)
{
    if (! awaiting)
        return;
    awaiting = false;
    if (ok && awaitingFor.purpose == pWave)
        if (auto p = s5::parse (awaitingFor.msg.data(), awaitingFor.msg.size()))
        {
            const auto loc = s5::locate (p->address);
            const int seg = loc.byteOffset / s5::samplesPerSegment;
            if (loc.area == s5::Area::wave && loc.index < s5::numWaveBanks && seg < s5::segmentsPerBank)
                segKnown[(size_t) (loc.index * s5::segmentsPerBank + seg)] = true;
        }
    finishedList.emplace_back (awaitingFor.purpose, ok);
    awaitingFor = {};
    nextSendMs = juce::jmax (nextSendMs, now() + gapAfterDt1Ms);
    busy = std::any_of (outQueue.begin(), outQueue.end(), [] (const Out& q) { return q.request; });
}

//==============================================================================
// Actions

void S5Processor::requestCurrent()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the S-550 port in SETUP");
        return;
    }
    queueRequest (s5::toneAddr (curTone.load()), s5::toneSpan, pTone);
    queueRequest (s5::patchAddr (curPatch.load()), s5::patchSpan, pPatch);
    status ("GET: reading tone " + juce::String (s5::toneName (curTone.load())) + " and patch "
            + juce::String (s5::patchName (curPatch.load())) + "...");
}

void S5Processor::requestAll()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the S-550 port in SETUP");
        return;
    }
    queueRequest (s5::functionBase, s5::functionSpan, pFunction);
    queueRequest (s5::midiBase, s5::midiSpan, pMidi);
    queueRequest (s5::patchBase, (uint32_t) s5::numPatches * s5::patchSpan, pAllPatches);
    queueRequest (s5::toneBase, (uint32_t) s5::numTones * s5::toneSpan, pAllTones);
    backupAfterAll = true;
    status ("GET ALL: reading function, MIDI, 32 patches and 64 tones (about 25 s)...");
}

void S5Processor::sendTone()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the S-550 port in SETUP");
        return;
    }
    const int n = curTone.load();
    const auto t = getTone (n);
    queueBytes (s5::toneAddr (n), 0, t.data(), s5::toneBytes, false);
    status ("SEND: tone " + juce::String (s5::toneName (n)) + " \"" + toneName (n) + "\" into the S-550 RAM (the floppy does not change)");
}

void S5Processor::sendPatch()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the S-550 port in SETUP");
        return;
    }
    const int n = curPatch.load();
    const auto p = getPatch (n);
    queueBytes (s5::patchAddr (n), 0, p.data(), s5::patchBytes, false);
    status ("SEND: patch " + juce::String (s5::patchName (n)) + " \"" + patchName (n) + "\" into the S-550 RAM (the floppy does not change)");
}

std::vector<s5::Bytes> S5Processor::sceneMessages (bool patches, bool tones, bool fnMidi, int onlyTone, int onlyPatch) const
{
    std::vector<s5::Bytes> out;
    const int dev = deviceId.load();
    auto add = [&] (uint32_t a, const std::vector<uint8_t>& b)
    {
        for (auto& m : s5::dt1Block (dev, a, b.data(), b.size(), (size_t) dt1Nibbles))
            out.push_back (std::move (m));
    };
    if (fnMidi && isFunctionKnown()) add (s5::functionBase, getFunction());
    if (fnMidi && isMidiKnown()) add (s5::midiBase, getMidi());
    for (int n = 0; n < s5::numPatches; ++n)
        if ((patches && isPatchKnown (n)) || n == onlyPatch)
            add (s5::patchAddr (n), getPatch (n));
    for (int n = 0; n < s5::numTones; ++n)
        if ((tones && isToneKnown (n)) || n == onlyTone)
            add (s5::toneAddr (n), getTone (n));
    return out;
}

bool S5Processor::writeMessages (const juce::File& f, const std::vector<s5::Bytes>& msgs) const
{
    if (msgs.empty())
        return false;
    juce::MemoryBlock data;
    for (const auto& m : msgs)
        data.append (m.data(), m.size());
    f.getParentDirectory().createDirectory();
    return f.replaceWithData (data.getData(), data.getSize());
}

bool S5Processor::saveSceneFile (const juce::File& f) const { return writeMessages (f, sceneMessages (true, true, true)); }
bool S5Processor::saveToneFile (const juce::File& f) const { return writeMessages (f, sceneMessages (false, false, false, curTone.load(), -1)); }
bool S5Processor::savePatchFile (const juce::File& f) const { return writeMessages (f, sceneMessages (false, false, false, -1, curPatch.load())); }

void S5Processor::saveBackup (const juce::String& prefix)
{
    const auto f = getDataFolder().getChildFile ("Backups")
                       .getChildFile (prefix + "-" + juce::Time::getCurrentTime().formatted ("%Y-%m-%d_%H-%M-%S") + ".syx");
    if (writeMessages (f, sceneMessages (true, true, true)))
        status ("Saved " + f.getFileName());
    else
        status ("Could not write the backup " + f.getFullPathName());
}

// A .syx of DT1 messages (a scene, a backup, one tone, one patch). Patches and tones go into the image at their own
// numbers; function and MIDI data in the file are not used (the editor never writes them to the unit).
bool S5Processor::loadFile (const juce::File& f, bool sendToUnit)
{
    juce::MemoryBlock data;
    if (! f.loadFileAsData (data))
        return false;
    std::vector<s5::Parsed> dt1;
    for (const auto& m : splitSysex (data))
        if (auto p = s5::parse (static_cast<const uint8_t*> (m.getData()), m.getSize()))
            if (p->cmd == s5::DT1 && p->checksumOk
                && (p->address < s5::functionBase || (p->address >= s5::toneBase && p->address < s5::swBase)))
                dt1.push_back (*p);
    if (dt1.empty())
    {
        status ("No S-550 patch or tone data in " + f.getFileName());
        return false;
    }
    if (sendToUnit && isOutputOpen())
        saveBackup ("Before load");

    std::array<bool, s5::numPatches> patches {};
    std::array<bool, s5::numTones> tones {};
    for (const auto& p : dt1)
    {
        storeIncoming (p);
        for (size_t i = 0; i < p.nibbles.size(); i += 2)
        {
            const auto loc = s5::locate (p.address + (uint32_t) i);
            if (loc.area == s5::Area::patch && loc.index < s5::numPatches) patches[(size_t) loc.index] = true;
            if (loc.area == s5::Area::tone) tones[(size_t) loc.index] = true;
        }
    }
    int np = 0, nt = 0, firstTone = -1, firstPatch = -1;
    for (int n = 0; n < s5::numPatches; ++n)
        if (patches[(size_t) n])
        {
            ++np;
            if (firstPatch < 0) firstPatch = n;
            if (sendToUnit) { const auto b = getPatch (n); queueBytes (s5::patchAddr (n), 0, b.data(), s5::patchBytes, false); }
        }
    for (int n = 0; n < s5::numTones; ++n)
        if (tones[(size_t) n])
        {
            ++nt;
            if (firstTone < 0) firstTone = n;
            if (sendToUnit) { const auto b = getTone (n); queueBytes (s5::toneAddr (n), 0, b.data(), s5::toneBytes, false); }
        }
    if (firstTone >= 0 && nt == 1) curTone = firstTone;
    if (firstPatch >= 0 && np == 1) curPatch = firstPatch;
    applyCurrent();
    status (f.getFileName() + ": " + juce::String (np) + " patches, " + juce::String (nt) + " tones"
            + (sendToUnit && isOutputOpen() ? " sent to the S-550 RAM" : " in the editor (SEND to play them)"));
    return true;
}

juce::File S5Processor::getDataFolder() const
{
    if (dataFolderOverride() != juce::File())
        return dataFolderOverride();
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("S-550 Editor");
}

void S5Processor::setDataFolderForTest (const juce::File& folder) { dataFolderOverride() = folder; }

//==============================================================================
// Incoming

void S5Processor::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    if (m.isActiveSense() || m.isMidiClock())
        return;
    lastInMs = now();
    midiInActivity = true;
    if (! m.isSysEx())
        return;
    const auto* d = m.getRawData();
    const auto n = (size_t) m.getRawDataSize();
    monitor (false, d, (int) n);
    if (auto p = s5::parse (d, n))
    {
        if (p->cmd == s5::DT1 && p->checksumOk)
        {
            receivedNibbles += (int) p->nibbles.size();
            storeIncoming (*p);
        }
        else if (p->cmd == s5::DT1)
            status ("Checksum error in a message from the S-550");
        else if (p->cmd == s5::RJC || p->cmd == s5::ERR)
            status ("The S-550 rejected a transfer");
    }
}

void S5Processor::timerCallback()
{
    std::vector<std::pair<Purpose, bool>> done;
    {
        const juce::ScopedLock sl (queueLock);
        done.swap (finishedList);
    }
    for (auto& d : done)
        finished (d.first, d.second);

    if (currentTouched.exchange (false))
        applyCurrent();
    else if (appliedRevision.load() != revision.load())
    {
        appliedRevision = revision.load();
        sendChangeMessage();
    }
}

void S5Processor::finished (Purpose purpose, bool ok)
{
    static const char* what[] = { "", "tone", "patch", "function", "MIDI", "32 patches", "64 tones", "wave segment" };
    if (! ok)
    {
        status (juce::String ("No complete answer for the ") + what[purpose]
                + ": check the port, the device ID and Exclusive ON (MIDI > Message, column B)");
        if (purpose == pAllTones)
            backupAfterAll = false;
        if (purpose == pWave)
            waveSegmentsLeft = juce::jmax (0, waveSegmentsLeft.load() - 1);
        return;
    }
    if (purpose == pWave)
    {
        const int left = --waveSegmentsLeft;
        status (left > 0 ? "READ WAVE: " + juce::String (left) + " segment(s) to go..." : juce::String ("READ WAVE done"));
        ++waveRevision;
        return;
    }
    if (purpose == pTone) status ("Tone " + juce::String (s5::toneName (curTone.load())) + " \"" + toneName (curTone.load()) + "\" read");
    if (purpose == pPatch) status ("Patch " + juce::String (s5::patchName (curPatch.load())) + " \"" + patchName (curPatch.load()) + "\" read");
    if (purpose == pAllTones && backupAfterAll)
    {
        backupAfterAll = false;
        status ("GET ALL done");
        saveBackup ("BACKUP");
    }
    applyCurrent();
    if (purpose == pPatch || purpose == pAllPatches || purpose == pAllTones)
        followPatchTone();
}

void S5Processor::status (const juce::String& s)
{
    const juce::ScopedLock sl (statusLock);
    statusQueue.add (s);
}

juce::String S5Processor::takeStatus()
{
    const juce::ScopedLock sl (statusLock);
    if (statusQueue.isEmpty())
        return {};
    auto s = statusQueue[0];
    statusQueue.remove (0);
    return s;
}

void S5Processor::monitor (bool out, const uint8_t* p, int n)
{
    if (p == nullptr || n <= 0)
        return;
    juce::String line = juce::Time::getCurrentTime().formatted ("%H:%M:%S ") + (out ? "OUT " : "IN  ")
                        + toHex (p, (size_t) juce::jmin (n, 20)) + (n > 20 ? " ... (" + juce::String (n) + " bytes)" : juce::String());
    const juce::ScopedLock sl (monitorLock);
    monitorLines.add (line);
    if (monitorLines.size() > 300)
        monitorLines.removeRange (0, monitorLines.size() - 300);
}

juce::StringArray S5Processor::getMonitor() const
{
    const juce::ScopedLock sl (monitorLock);
    return monitorLines;
}

//==============================================================================
// State: the image goes with the project. Restoring it never sends anything.

void S5Processor::getStateInformation (juce::MemoryBlock& dest)
{
    auto& s = apvts.state;
    {
        const juce::SpinLock::ScopedLockType lock (memLock);
        s.setProperty (StateIDs::mem, juce::Base64::toBase64 (mem.data(), mem.size()), nullptr);
    }
    juce::String k;
    for (auto& b : known)
        k << (b.load() ? '1' : '0');
    s.setProperty (StateIDs::known, k, nullptr);
    s.setProperty (StateIDs::tone, curTone.load(), nullptr);
    s.setProperty (StateIDs::patch, curPatch.load(), nullptr);
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void S5Processor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    const auto& s = apvts.state;
    juce::MemoryOutputStream mo;
    if (juce::Base64::convertFromBase64 (mo, s.getProperty (StateIDs::mem).toString()) && (int) mo.getDataSize() == memBytes)
    {
        const juce::SpinLock::ScopedLockType lock (memLock);
        std::memcpy (mem.data(), mo.getData(), (size_t) memBytes);
    }
    const auto k = s.getProperty (StateIDs::known).toString();
    for (size_t i = 0; i < known.size(); ++i)
        known[i] = (int) i < k.length() && k[(int) i] == '1';
    curTone = juce::jlimit (0, s5::numTones - 1, (int) s.getProperty (StateIDs::tone, 0));
    curPatch = juce::jlimit (0, s5::numPatches - 1, (int) s.getProperty (StateIDs::patch, 0));
    ++revision;
    applyCurrent();   // restoring the parameters must not send anything
    status ("Project image restored: SEND TONE / SEND PATCH play it on the S-550");
}

//==============================================================================

juce::AudioProcessorEditor* S5Processor::createEditor() { return new S5Editor (*this); }

void S5Processor::readToneWave()
{
    if (! isOutputOpen())
    {
        status ("No MIDI output: choose the S-550 port in SETUP");
        return;
    }
    const int n = curTone.load();
    const auto t = getTone (n);
    const int bank = waveBankOfTone (n, t[0x0d]);
    const int top = juce::jlimit (0, s5::segmentsPerBank - 1, (int) t[0x0e]);
    const int len = juce::jlimit (1, s5::segmentsPerBank - top, (int) t[0x0f]);
    for (int s = top; s < top + len; ++s)
    {
        segKnown[(size_t) (bank * s5::segmentsPerBank + s)] = false;
        queueRequest (s5::segmentAddr (bank, s), s5::segmentSpan, pWave);
    }
    waveSegmentsLeft += len;
    // About 27 kB per segment at the unit's pace (0.55 ms a byte).
    status ("READ WAVE: " + juce::String (len) + " segment(s) of wave " + juce::String::charToString ((juce::juce_wchar) ('A' + bank))
            + ", about " + juce::String (juce::roundToInt (len * 15.0)) + " s (read only)...");
}

std::vector<int16_t> S5Processor::getWave (int bank, int from, int count) const
{
    std::vector<int16_t> out ((size_t) juce::jmax (0, count), 0);
    bank = juce::jlimit (0, s5::numWaveBanks - 1, bank);
    const juce::SpinLock::ScopedLockType lock (memLock);
    for (int i = 0; i < count; ++i)
    {
        const int at = from + i;
        if (at >= 0 && at < s5::samplesPerBank)
            out[(size_t) i] = wave[(size_t) (bank * s5::samplesPerBank + at)];
    }
    return out;
}

int S5Processor::getEditorWidth() { return appProperties.getUserSettings()->getIntValue ("editorWidth", 1180); }

void S5Processor::setEditorWidth (int w)
{
    if (appProperties.getUserSettings()->getIntValue ("editorWidth", 0) != w)
        appProperties.getUserSettings()->setValue ("editorWidth", w);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new S5Processor(); }
