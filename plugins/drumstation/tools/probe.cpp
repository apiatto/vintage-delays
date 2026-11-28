// Command-line probe for decoding the DrumStation's SysEx program dump.
//
// It sends a known pattern of sound controllers to the unit's edit buffer, then waits for the
// single-program dump the user starts from the panel (MODE to SAVE, SS, +) and saves it, so each
// dump can be compared with the values that were sent. Nothing is written to the unit's memory.
//
//   drumstation_probe <pattern> <out.syx> [channel=10] [port name=DrumStation] [timeout s=120]
//
// Patterns (controllers 20-119 only):
//   none   send nothing, only capture
//   index  controller n gets value n
//   rev    controller n gets value 127 - n
//   zero   every controller gets 0
//   max    every controller gets 127
//   one:<cc>:<value>  a single controller

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>
#include <array>
#include <iostream>

namespace
{
juce::MidiDeviceInfo findDevice (const juce::Array<juce::MidiDeviceInfo>& devices, const juce::String& name)
{
    for (auto& d : devices)
        if (d.name.equalsIgnoreCase (name))
            return d;
    for (auto& d : devices)
        if (d.name.containsIgnoreCase (name))
            return d;
    return {};
}

void listDevices()
{
    std::cout << "MIDI outputs:\n";
    for (auto& d : juce::MidiOutput::getAvailableDevices())
        std::cout << "  " << d.name << "  [" << d.identifier << "]\n";
    std::cout << "MIDI inputs:\n";
    for (auto& d : juce::MidiInput::getAvailableDevices())
        std::cout << "  " << d.name << "  [" << d.identifier << "]\n";
}

struct Collector : juce::MidiInputCallback
{
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override
    {
        if (! m.isSysEx())
            return;
        auto* body = m.getSysExData();
        if (m.getSysExDataSize() > 0 && (body[0] == 0x7e || body[0] == 0x7f))
            return;   // universal SysEx from the host, not the DrumStation
        const juce::ScopedLock sl (lock);
        data.append (m.getRawData(), (size_t) m.getRawDataSize());
        lastAt = juce::Time::getMillisecondCounterHiRes();
        ++count;
    }

    juce::CriticalSection lock;
    juce::MemoryBlock data;
    double lastAt = 0.0;
    int count = 0;
};
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juce;

    if (argc < 3)
    {
        std::cout << "usage: drumstation_probe <none|index|rev|zero|max|one:cc:value> <out.syx> "
                     "[channel=10] [port=DrumStation] [timeout=120]\n\n";
        listDevices();
        return 1;
    }

    const juce::String pattern (argv[1]);
    const juce::File outFile = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
    const int channel = argc > 3 ? juce::jlimit (1, 16, juce::String (argv[3]).getIntValue()) : 10;
    const juce::String portName = argc > 4 ? juce::String (argv[4]) : juce::String ("DrumStation");
    const int timeoutSeconds = argc > 5 ? juce::String (argv[5]).getIntValue() : 120;

    std::array<int, 128> values;
    values.fill (-1);
    for (int cc = 20; cc <= 119; ++cc)
    {
        if (pattern == "index")     values[(size_t) cc] = cc;
        else if (pattern == "rev")  values[(size_t) cc] = 127 - cc;
        else if (pattern == "zero") values[(size_t) cc] = 0;
        else if (pattern == "max")  values[(size_t) cc] = 127;
    }
    if (pattern.startsWith ("one:"))
    {
        auto parts = juce::StringArray::fromTokens (pattern, ":", {});
        if (parts.size() == 3)
            values[(size_t) juce::jlimit (0, 127, parts[1].getIntValue())] = juce::jlimit (0, 127, parts[2].getIntValue());
    }
    else if (pattern != "none" && pattern != "index" && pattern != "rev" && pattern != "zero" && pattern != "max")
    {
        std::cout << "unknown pattern " << pattern << "\n";
        return 1;
    }

    const auto inInfo = findDevice (juce::MidiInput::getAvailableDevices(), portName);
    if (inInfo.identifier.isEmpty())
    {
        std::cout << "no MIDI input named " << portName << "\n";
        listDevices();
        return 1;
    }

    Collector collector;
    auto in = juce::MidiInput::openDevice (inInfo.identifier, &collector);
    if (in == nullptr)
    {
        std::cout << "cannot open input " << inInfo.name << "\n";
        return 1;
    }
    in->start();

    int sent = 0;
    if (pattern != "none")
    {
        const auto outInfo = findDevice (juce::MidiOutput::getAvailableDevices(), portName);
        auto out = outInfo.identifier.isNotEmpty() ? juce::MidiOutput::openDevice (outInfo.identifier) : nullptr;
        if (out == nullptr)
        {
            std::cout << "cannot open output " << portName << "\n";
            listDevices();
            return 1;
        }
        for (int cc = 0; cc < 128; ++cc)
            if (values[(size_t) cc] >= 0)
            {
                out->sendMessageNow (juce::MidiMessage::controllerEvent (channel, cc, values[(size_t) cc]));
                ++sent;
                juce::Thread::sleep (6);
            }
        std::cout << "sent " << sent << " controllers on channel " << channel << " to " << outInfo.name << "\n";
    }

    std::cout << "waiting up to " << timeoutSeconds << " s for the dump from " << inInfo.name
              << ": on the unit press MODE until SAVE, choose SS and press +\n" << std::flush;

    const double start = juce::Time::getMillisecondCounterHiRes();
    for (;;)
    {
        juce::Thread::sleep (50);
        const juce::ScopedLock sl (collector.lock);
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (collector.count > 0 && now - collector.lastAt > 1500.0)
            break;
        if (collector.count == 0 && now - start > timeoutSeconds * 1000.0)
        {
            std::cout << "no dump received\n";
            return 2;
        }
    }

    in->stop();
    const juce::ScopedLock sl (collector.lock);
    if (! outFile.replaceWithData (collector.data.getData(), collector.data.getSize()))
    {
        std::cout << "cannot write " << outFile.getFullPathName() << "\n";
        return 1;
    }
    std::cout << "saved " << collector.count << " SysEx message(s), " << collector.data.getSize()
              << " bytes, to " << outFile.getFullPathName() << "\n";
    return 0;
}
