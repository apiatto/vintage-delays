// Renders the editor to a PNG: proteus_snapshot out.png [main|ram|rom] [scale]
// Fills the panel with preset 007 of the RAM backup in testdata (fed through the normal MIDI input
// path) and the library with that backup. Built only with -DVDC_BUILD_DOC_TOOLS=ON.
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "proteus-panel.png");
    const juce::String page = argc > 2 ? argv[2] : "main";
    const float scale = argc > 3 ? (float) juce::String (argv[3]).getDoubleValue() : 2.0f;

    const auto tempData = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("proteus-snapshot-data");
    tempData.deleteRecursively();
    PrProcessor::setDataFolderForTest (tempData);

    PrProcessor proc;
    proc.stopSenderThreadForTest();
    proc.setMidiOutputForTest ([] (const juce::MidiMessage&) {});
    auto feed = [&proc] (const pr::Bytes& b) { proc.receiveForTest (juce::MidiMessage (b.data(), (int) b.size())); proc.applyIncomingForTest(); };

    const auto backupFile = juce::File (PR_TESTDATA).getChildFile ("BACKUP-RAM-2026-12-13_21-19-08.syx");
    juce::MemoryBlock mb;
    backupFile.loadFileAsData (mb);
    const auto msgs = pr::splitSysex (static_cast<const uint8_t*> (mb.getData()), mb.getSize());
    proc.loadBackupFile (backupFile);

    proc.setNowForTest (1000.0);
    proc.requestGet();
    proc.runSenderTick (1000.0);
    feed ({ 0xf0, 0x18, 0x04, 0x00, 0x0b, 0x01, '2', '0', '3', 0xf7 });
    proc.runSenderTick (1100.0);
    feed (pr::paramMessage (0, pr::gCurrentPreset, 7));
    proc.runSenderTick (1200.0);
    if (msgs.size() > 7)
        feed (msgs[7]);
    proc.setValue (PrProcessor::paramIndex ("lfo1_rate"), proc.getValue (PrProcessor::paramIndex ("lfo1_rate")));

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* editor = dynamic_cast<PrEditor*> (ed.get());
    editor->setScale100 (100);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    if (page == "ram" || page == "rom")
    {
        editor->showLibraryTab (page == "ram" ? 0 : 1);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    }
    const auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
    juce::FileOutputStream os (out);
    if (! os.openedOk())
        return 1;
    os.setPosition (0);
    os.truncate();
    juce::PNGImageFormat().writeImageToStream (img, os);
    tempData.deleteRecursively();
    std::printf ("wrote %s\n", out.getFullPathName().toRawUTF8());
    return 0;
}
