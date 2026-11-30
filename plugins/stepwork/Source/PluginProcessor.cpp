#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace stepwork;

namespace stepwork::ids
{
const juce::String kit = "kit", channel = "channel", scale = "scale", steps = "steps", swing = "swing",
                   flam = "flam", accent = "accent", playMode = "playMode", fillEvery = "fillEvery",
                   loudIsOne = "loudIsOne", exportBars = "exportBars";
}

static juce::StringArray kitNames()
{
    juce::StringArray names;
    for (auto* k : kits)
        names.add (juce::String::fromUTF8 (k->name));
    return names;
}

StepworkProcessor::StepworkProcessor()
    : AudioProcessor (BusesProperties()),
      params (*this, nullptr, "Stepwork", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout StepworkProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::kit, 1 }, "Kit", kitNames(), 0));
    StringArray oneTo16;
    for (int i = 1; i <= 16; ++i) oneTo16.add (String (i));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::channel, 1 }, "MIDI Channel", oneTo16, 9));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::scale, 1 }, "Scale", StringArray { "1/8", "1/16", "1/16T", "1/32" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::steps, 1 }, "Steps", oneTo16, 15));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::swing, 1 }, "Shuffle",
        NormalisableRange<float> (50.0f, 75.0f, 0.5f), 50.0f,
        AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::flam, 1 }, "Flam",
        NormalisableRange<float> (5.0f, 60.0f, 0.5f), 20.0f,
        AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::accent, 1 }, "Accent",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.6f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::playMode, 1 }, "Play", StringArray { "A", "B", "A/B" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::fillEvery, 1 }, "Fill", StringArray { "Off", "Every 2", "Every 4", "Every 8" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::loudIsOne, 1 }, "Variant 1 Loud", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::exportBars, 1 }, "Export Bars", StringArray { "1", "2", "4", "8" }, 2));
    return layout;
}

Settings StepworkProcessor::currentSettings() const
{
    auto get = [this] (const juce::String& id) { return params.getRawParameterValue (id)->load(); };
    Settings st;
    st.kit = juce::jlimit (0, numKits - 1, (int) get (ids::kit));
    st.channel = (int) get (ids::channel) + 1;
    st.scale = (int) get (ids::scale);
    st.steps = (int) get (ids::steps) + 1;
    st.swing = get (ids::swing) / 100.0;
    st.flamMs = get (ids::flam);
    st.accent = get (ids::accent);
    st.playMode = (int) get (ids::playMode);
    static constexpr int fills[] = { 0, 2, 4, 8 };
    st.fillEvery = fills[juce::jlimit (0, 3, (int) get (ids::fillEvery))];
    st.loudIsOne = get (ids::loudIsOne) > 0.5f;
    st.bpm = hostBpm.load();
    return st;
}

void StepworkProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    pending.clear();
    wasPlaying = false;
    expectedPpq = -1.0;
}

void StepworkProcessor::flushNoteOffs (juce::MidiBuffer& midi, int sampleOffset)
{
    for (auto& p : pending)
        midi.addEvent (juce::MidiMessage::noteOff (p.channel, p.note), sampleOffset);
    pending.clear();
}

void StepworkProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();
    const int n = buffer.getNumSamples();

    bool playing = false;
    double ppq = 0.0, bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto p = pos->getPpqPosition()) ppq = *p;
        }
    bpm = juce::jlimit (20.0, 400.0, bpm);
    hostPlaying = playing;
    hostBpm = bpm;

    const bool internal = ! playing && internalRunning.load();
    if (internal)
    {
        if (! wasPlaying)
            internalPpq = 0.0;
        ppq = internalPpq;
    }

    if (! playing && ! internal)
    {
        if (wasPlaying)
            flushNoteOffs (midi, 0);
        wasPlaying = false;
        playStep = -1;
        return;
    }

    if (! wasPlaying || std::abs (ppq - expectedPpq) > 1.0e-4)
        flushNoteOffs (midi, 0); // start, locate or cycle jump

    auto st = currentSettings();
    st.bpm = bpm;
    const int slot = currentSlot.load();
    const double ppqPerSample = bpm / 60.0 / sampleRate;
    const double end = ppq + n * ppqPerSample;

    // Note-offs left over from earlier blocks come first, so a new hit on the same note survives.
    for (auto it = pending.begin(); it != pending.end();)
    {
        if (it->samplesLeft < n)
        {
            midi.addEvent (juce::MidiMessage::noteOff (it->channel, it->note), juce::jlimit (0, n - 1, (int) it->samplesLeft));
            it = pending.erase (it);
        }
        else
        {
            it->samplesLeft -= n;
            ++it;
        }
    }

    collectEvents (store, slot, st, ppq, end, [&] (const StepEvent& e)
    {
        const int on = juce::jlimit (0, n - 1, (int) ((e.ppq - ppq) / ppqPerSample));
        const double off = on + juce::jmax (1.0, e.length / ppqPerSample);
        midi.addEvent (juce::MidiMessage::noteOn (st.channel, e.note, (juce::uint8) e.velocity), on);
        if (off < n)
            midi.addEvent (juce::MidiMessage::noteOff (st.channel, e.note), (int) off);
        else
            pending.push_back ({ e.note, st.channel, off - n });
    });

    const double cyc = cycleLength (st);
    const auto cycle = (long long) std::floor (ppq / cyc);
    playStep = juce::jlimit (0, numSteps - 1, (int) ((ppq - (double) cycle * cyc) / stepLengthForScale (st.scale)));
    playVariation = variationForCycle (store, slot, st, cycle);

    internalPpq = end;
    expectedPpq = end;
    wasPlaying = true;
}

juce::MidiFile StepworkProcessor::renderCurrent (int bars) const
{
    const int slot = currentSlot.load();
    return renderMidiFile (store, slot, currentSettings(), bars, "Stepwork P" + juce::String (slot + 1).paddedLeft ('0', 2));
}

juce::File StepworkProcessor::writeMidiForDrag (int bars) const
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Stepwork");
    dir.createDirectory();
    const int slot = currentSlot.load();
    const auto st = currentSettings();
    auto kitName = juce::String::fromUTF8 (kits[(size_t) st.kit]->name).upToFirstOccurrenceOf (" ", false, false);
    auto file = dir.getChildFile ("SW16 " + kitName + " P" + juce::String (slot + 1).paddedLeft ('0', 2)
                                  + " " + juce::String (bars) + "bar.mid");
    file.deleteFile();
    if (auto out = file.createOutputStream())
        renderCurrent (bars).writeTo (*out, 1);
    return file;
}

std::unique_ptr<juce::XmlElement> StepworkProcessor::bankToXml() const
{
    auto bank = std::make_unique<juce::XmlElement> ("Bank");
    bank->setAttribute ("version", 1);
    for (int s = 0; s < numSlots; ++s)
    {
        auto* e = bank->createNewChildElement ("Slot");
        e->setAttribute ("index", s);
        e->setAttribute ("data", store.slotToString (s));
    }
    for (int k = 0; k < numKits; ++k)
    {
        juce::StringArray notes;
        for (int r = 0; r < maxRows; ++r)
            for (int l = 1; l <= numLevels; ++l)
                notes.add (juce::String (store.getNote (k, r, l)));
        auto* e = bank->createNewChildElement ("Notes");
        e->setAttribute ("kit", k);
        e->setAttribute ("data", notes.joinIntoString (","));
    }
    juce::String mutes;
    for (int r = 0; r < maxRows; ++r)
        mutes << (store.isMuted (r) ? '1' : '0');
    bank->setAttribute ("mutes", mutes);
    return bank;
}

void StepworkProcessor::bankFromXml (const juce::XmlElement& bank)
{
    store.clearAll();
    store.resetNotes();
    for (auto* e : bank.getChildWithTagNameIterator ("Slot"))
    {
        const int s = e->getIntAttribute ("index", -1);
        if (s >= 0 && s < numSlots)
            store.slotFromString (s, e->getStringAttribute ("data"));
    }
    for (auto* e : bank.getChildWithTagNameIterator ("Notes"))
    {
        const int k = e->getIntAttribute ("kit", -1);
        auto notes = juce::StringArray::fromTokens (e->getStringAttribute ("data"), ",", {});
        if (k < 0 || k >= numKits || notes.size() != maxRows * numLevels)
            continue;
        for (int r = 0; r < maxRows; ++r)
            for (int l = 1; l <= numLevels; ++l)
                store.setNote (k, r, l, juce::jlimit (-1, 127, notes[r * numLevels + l - 1].getIntValue()));
    }
    const auto mutes = bank.getStringAttribute ("mutes");
    for (int r = 0; r < maxRows; ++r)
        store.setMuted (r, mutes[r] == '1');
}

void StepworkProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement root ("Stepwork");
    if (auto p = params.copyState().createXml())
        root.addChildElement (p.release());
    root.addChildElement (bankToXml().release());
    root.setAttribute ("slot", currentSlot.load());
    root.setAttribute ("edit", editVariation.load());
    copyXmlToBinary (root, dest);
}

void StepworkProcessor::setStateInformation (const void* data, int size)
{
    auto root = getXmlFromBinary (data, size);
    if (root == nullptr || ! root->hasTagName ("Stepwork"))
        return;
    if (auto* p = root->getChildByName (params.state.getType()))
        params.replaceState (juce::ValueTree::fromXml (*p));
    if (auto* b = root->getChildByName ("Bank"))
        bankFromXml (*b);
    currentSlot = juce::jlimit (0, numSlots - 1, root->getIntAttribute ("slot", 0));
    editVariation = juce::jlimit (0, numVariations - 1, root->getIntAttribute ("edit", 0));
}

juce::AudioProcessorEditor* StepworkProcessor::createEditor() { return new StepworkEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StepworkProcessor(); }
