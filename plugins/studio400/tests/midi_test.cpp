// MIDI behaviour of the Studio 400 editor without hardware: message builders, the parser on the
// documented layouts, and the GET / edit flow of the processor against a fake output.
#include "../Source/PluginProcessor.h"
#include <cstdio>

namespace sx = s400::sysex;

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

static sx::Bytes msg (int ch, uint8_t procedure, std::vector<int> data)
{
    auto b = sx::header (ch, procedure);
    for (auto d : data) sx::putSplit (b, d);
    return sx::finish (b);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;

    // Builders
    CHECK ((sx::simple (1, 0x25) == sx::Bytes { 0xf0, 0x00, 0x00, 0x10, 0x00, 0x47, 0x25, 0xf7 }));
    CHECK ((sx::requestAllParams (3) == sx::Bytes { 0xf0, 0x00, 0x00, 0x10, 0x02, 0x47, 0x23, 0x00, 0x7f, 0xf7 }));
    CHECK ((sx::setParam (1, 2, 0x0b, 0xc8) == sx::Bytes { 0xf0, 0x00, 0x00, 0x10, 0x00, 0x47, 0x18, 0x00, 0x02, 0x00, 0x0b, 0x01, 0x48, 0xf7 }));
    CHECK ((sx::selectProgram (1, 1, 149) == sx::Bytes { 0xf0, 0x00, 0x00, 0x10, 0x00, 0x47, 0x1f, 0x00, 0x01, 0x01, 0x15, 0xf7 }));
    CHECK ((sx::keyScan (1, 0x09) == sx::Bytes { 0xf0, 0x00, 0x00, 0x10, 0x00, 0x47, 0x54, 0x09, 0xf7 }));
    CHECK (s400::findFx (0x83) != nullptr && s400::findFx (0x2b)->numParams == 31);

    // Parser: 26h and 24h as documented
    auto cfg = sx::parse (msg (1, 0x26, { 2, 0x0d, 0x83, 0x01, 0x01 }));
    CHECK (cfg.kind == sx::Parsed::Kind::config && cfg.layoutOk && cfg.modules.size() == 2 && cfg.modules[0].effectId == 0x83);
    auto all = sx::parse (msg (1, 0x24, { 2, 0x7f, 0, 3, 1, 2, 200, 1, 2, 9, 8 }));
    CHECK (all.kind == sx::Parsed::Kind::allParams && all.layoutOk && all.modules.size() == 2);
    CHECK (all.modules[0].values == (std::vector<int> { 1, 2, 200 }) && all.modules[1].values == (std::vector<int> { 9, 8 }));
    auto bad = sx::parse (msg (1, 0x24, { 2, 0x7f, 0, 3, 1, 2 }));
    CHECK (! bad.layoutOk);
    auto prg = sx::parse (msg (1, 0x42, { 0, 1, 0, 0, 0x0a, 6, 2, 0x0c, 0x10, 0, 2, 0x22, 0x24, 'H', 'i', 0, 7 }));
    CHECK (prg.kind == sx::Parsed::Kind::program && prg.name == "Hi" && prg.modules.size() == 2);

    // Processor: GET flow and edit
    Studio400Processor proc;
    proc.stopSenderThreadForTest();
    std::vector<sx::Bytes> sent;
    proc.setMidiOutputForTest ([&sent] (const juce::MidiMessage& m)
                               { sent.emplace_back (m.getRawData(), m.getRawData() + m.getRawDataSize()); });
    auto feed = [&proc] (const sx::Bytes& b) { proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); proc.applyIncomingForTest(); };
    double t = 1000.0;
    auto drain = [&] { for (int i = 0; i < 50; ++i) proc.runSenderTick (t += 25.0); };

    proc.setSysexChannel (1);
    proc.requestGet();
    drain();
    CHECK (sent.size() == 2 && sent[0][6] == 0x25 && sent[1][6] == 0x13);
    feed (msg (1, 0x26, { 2, 0x0d, 0x16, 0x01, 0x01 }));
    drain();
    CHECK (sent.size() == 3 && sent[2] == sx::requestAllParams (1));
    feed (msg (1, 0x24, { 2, 0x7f, 0, 4, 1, 0x16, 0, 100, 0, 2, 5, 6 }));
    CHECK (proc.getModules().size() == 2 && proc.isLayoutConfirmed());
    CHECK (proc.getModules()[0].fx() != nullptr && juce::String (proc.getModules()[0].fx()->name) == "Quad Dly(700ms)");
    CHECK (proc.getModules()[0].values[3] == 100);

    sent.clear();
    for (int v = 10; v <= 60; v += 10)
        proc.setValue (0, 3, v);   // dragging: only the newest value goes out
    drain();
    CHECK (sent.size() == 1 && sent[0] == sx::setParam (1, 0, 3, 60));

    // The unit answers on another channel: the editor follows it.
    feed (msg (5, 0x14, { 70, 70, 30, 100 }));
    CHECK (proc.getSysexChannel() == 5 && proc.getInputLevels()[3] == 100);

    // An unknown answer is kept in the log.
    CHECK (proc.getLogCount() == 3);

    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
