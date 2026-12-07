// Renders the editor to a PNG: jp8000_snapshot out.png [main|browser|utilities] [width]
// Fills the panel with a made-up performance (fed through the normal MIDI input path) and, for the
// browser, a made-up backup. Built only with -DVDC_BUILD_DOC_TOOLS=ON.
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "jp8000-panel.png");
    const juce::String page = argc > 2 ? argv[2] : "main";
    const int width = argc > 3 ? juce::String (argv[3]).getIntValue() : 1386;

    const auto tempData = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("jp8000-snapshot-data");
    tempData.deleteRecursively();
    tempData.getChildFile ("Backups").createDirectory();
    {
        const char* names[] = { "SuperSaw Lead", "Trance Pad", "Hoover", "Acid Bass", "Feedback Pluck", "PWM Strings", "Noise Sweep", "Sync Lead" };
        juce::MemoryBlock mb;
        auto add = [&mb] (const jp::Bytes& b) { mb.append (b.data(), b.size()); };
        for (int n = 0; n < 128; ++n)
        {
            jp::Patch p {};
            jp::setName (p.data(), (juce::String (names[n % 8]) + " " + juce::String (n / 8 + 1)).toStdString());
            add (jp::dt1 (0x10, jp::userPatchAddr (n), p.data(), jp::patchBytes8000));
        }
        for (int n = 0; n < 64; ++n)
        {
            jp::Performance perf {};
            jp::setName (perf.common.data(), ("Perform " + juce::String (n + 1)).toStdString());
            add (jp::dt1 (0x10, jp::userPerfAddr (n), perf.common.data(), jp::commonBytes8000));
        }
        tempData.getChildFile ("Backups").getChildFile ("Backup 2026-01-01 00-00-00.syx").replaceWithData (mb.getData(), mb.getSize());
        // A soundset in the Banks folder, with the two-letter category prefixes.
        {
            const char* set[] = { "BA Acid Rubber", "LD Hoover Wars", "PD Glass Choir", "BA Sub Puncher", "LD Saw Sync", "AR Gate Pulse",
                                  "PD Warm Strings", "FX Noise Riser", "KY Wurly Dream", "BA Moog Walker", "LD Trance Lead", "PD Space Pad" };
            juce::MemoryBlock sb;
            for (int n = 0; n < 64; ++n)
            {
                jp::Patch p {};
                jp::setName (p.data(), (juce::String (set[n % 12]) + (n >= 12 ? " " + juce::String (n / 12 + 1) : juce::String())).toStdString());
                const auto b = jp::dt1 (0x10, jp::userPatchAddr (n), p.data(), jp::patchBytes8000);
                sb.append (b.data(), b.size());
            }
            tempData.getChildFile ("Banks/Soundsets").createDirectory();
            tempData.getChildFile ("Banks/Soundsets/Trance Soundset A.syx").replaceWithData (sb.getData(), sb.getSize());
        }
        tempData.getChildFile ("Patches").createDirectory();
        for (auto* n : { "My SuperSaw", "Dark Pad", "Hoover 2" })
            tempData.getChildFile ("Patches").getChildFile (juce::String (n) + ".syx").create();
    }
    JpProcessor::setDataFolderForTest (tempData);

    JpProcessor proc;
    proc.stopSenderThreadForTest();
    proc.setMidiOutputForTest ([] (const juce::MidiMessage&) {});
    // A sound as if read from the unit.
    {
        jp::Performance p {};
        jp::setName (p.common.data(), "Chariot Dual");
        p.common[0x10] = 1;
        jp::set2 (p.common.data() + 0x22, 136);
        p.part[0] = { 1, 10, 0, 24, 7, 0, 0, 0 };
        p.part[1] = { 1, 11, 1, 24, 0, 0, 0, 0 };
        for (int part = 0; part < 2; ++part)
        {
            auto& pt = p.patch[(size_t) part];
            for (int i = 0; i < jp::numParams; ++i)
                if (jp::params[i].area == jp::Area::patch)
                    pt[(size_t) jp::params[i].index] = (uint8_t) juce::jlimit (0, jp::params[i].max, jp::params[i].def);
            jp::setName (pt.data(), part == 0 ? "SuperSaw Lead" : "Warm Pad");
            const uint8_t v[][2] = { { 0x11, 70 }, { 0x12, 20 }, { 0x1e, 0 }, { 0x1f, 96 }, { 0x20, 64 }, { 0x29, 88 }, { 0x2a, 30 },
                                     { 0x2f, 0 }, { 0x30, 70 }, { 0x31, 50 }, { 0x32, 40 }, { 0x33, 110 }, { 0x36, 0 }, { 0x37, 80 },
                                     { 0x38, 127 }, { 0x39, 45 }, { 0x3e, 60 }, { 0x40, 80 }, { 0x41, 50 }, { 0x42, 40 }, { 0x27, 2 } };
            for (auto& kv : v)
                pt[kv[0]] = kv[1];
        }
        auto feed = [&proc] (const jp::Bytes& b) { proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); };
        proc.requestGet();
        auto answer = [&] (jp::Address a, const uint8_t* d, int n) { feed (jp::dt1 (0x10, a, d, (size_t) n)); proc.applyIncomingForTest(); };
        double t = 0.0;
        auto run = [&] { for (int i = 0; i < 20; ++i) { t += 25.0; proc.setNowForTest (t); proc.runSenderTick (t); } };
        run(); answer (jp::tempPerf, p.common.data(), 0x24);
        run(); answer (jp::partAddr (jp::tempPerf, 0), p.part[0].data(), 7);
        run(); answer (jp::partAddr (jp::tempPerf, 1), p.part[1].data(), 7);
        run(); answer (jp::patchInPerfAddr (jp::tempPerf, 0), p.patch[0].data(), 239);
        run(); answer (jp::patchInPerfAddr (jp::tempPerf, 1), p.patch[1].data(), 239);
        jp::System s {};
        s[0x02] = 15; s[0x05] = 1; s[0x07] = 1; s[0x08] = 2; s[0x09] = 15; s[0x0a] = 50; s[0x14] = 2;
        proc.requestSystem();
        run(); answer (jp::systemAddr, s.data(), 0x17);
        proc.takeStatus();
    }

    proc.loadBank (tempData.getChildFile ("Banks/Soundsets/Trance Soundset A.syx"), 1);
    proc.takeStatus();
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    editor->setSize (width, juce::roundToInt (width * 1460.0 / 2772.0));
    if (page != "main")
    {
        // Click the tab: the tabs are children of the panel, after the controls.
        auto* panel = editor->getChildComponent (0);
        for (auto* c : panel->getChildren())
            if (auto* tab = dynamic_cast<juce::Component*> (c))
                if (tab->getBounds() == juce::Rectangle<int> (page != "utilities" ? 330 : 506, 182, 200, 91))
                {
                    const auto pos = tab->getLocalBounds().getCentre().toFloat();
                    juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), pos, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                        tab, tab, juce::Time::getCurrentTime(), pos, juce::Time::getCurrentTime(), 1, false);
                    tab->mouseDown (e);
                }
    }
    if (page == "search")
    {
        std::function<void (juce::Component&)> find = [&] (juce::Component& c)
        {
            if (auto* te = dynamic_cast<juce::TextEditor*> (&c); te != nullptr && te->getTextToShowWhenEmpty().contains ("search"))
                te->setText ("bass", true);
            for (auto* ch : c.getChildren())
                find (*ch);
        };
        find (*editor);
    }
    for (int i = 0; i < 3; ++i)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }
    const auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    juce::PNGImageFormat png;
    out.deleteFile();
    juce::FileOutputStream os (out);
    png.writeImageToStream (img, os);
    std::printf ("%s\n", out.getFullPathName().toRawUTF8());
    tempData.deleteRecursively();
    return 0;
}
