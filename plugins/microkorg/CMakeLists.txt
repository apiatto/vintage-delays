# Hardware editor for the Korg microKORG: live edit over CC/NRPN and program dumps, librarian and
# backup, with a panel drawn in code (mockup v2 in the project folder). Built as an instrument with a
# silent output, like the other hardware editors.

set(MK_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(MK_FORMATS VST3 Standalone)
endif()

juce_add_plugin(MicroKorgEditor
    COMPANY_NAME "Slopebox Audio"
    BUNDLE_ID "audio.slopebox.microkorgeditor"
    PLUGIN_MANUFACTURER_CODE Slpb
    PLUGIN_CODE MKe1
    PRODUCT_NAME "MK-2000 Editor"
    FORMATS ${MK_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Fx
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(MK_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(MicroKorgEditor PRIVATE ${MK_SOURCES})

set(MK_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(MicroKorgEditor PUBLIC ${MK_DEFINITIONS})

target_link_libraries(MicroKorgEditor
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# MIDI behaviour test: drives the processor with a fake output.
juce_add_console_app(microkorg_midi_test PRODUCT_NAME "microkorg_midi_test")
target_sources(microkorg_midi_test PRIVATE tests/midi_test.cpp ${MK_SOURCES})
target_compile_definitions(microkorg_midi_test PRIVATE ${MK_DEFINITIONS} JucePlugin_Name="MK-2000 Editor")
target_link_libraries(microkorg_midi_test PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
add_test(NAME microkorg_midi COMMAND microkorg_midi_test)

# Panel snapshot (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    juce_add_console_app(microkorg_snapshot PRODUCT_NAME "microkorg_snapshot")
    target_sources(microkorg_snapshot PRIVATE tools/snapshot.cpp ${MK_SOURCES})
    target_compile_definitions(microkorg_snapshot PRIVATE ${MK_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="MK-2000 Editor")
    target_link_libraries(microkorg_snapshot PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
