# Hardware editor for the Novation BassStation Rack: filter and envelope controllers now,
# the other parameters by SysEx program dump once the format is decoded.
# Built as an instrument with a silent output, like the Drumstation Editor.

set(BASSSTATION_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(BASSSTATION_FORMATS VST3 Standalone)
endif()

juce_add_plugin(BassstationEditor
    COMPANY_NAME "Slopebox Audio"
    BUNDLE_ID "audio.slopebox.bassstationeditor"
    PLUGIN_MANUFACTURER_CODE Slpb
    PLUGIN_CODE Bsed
    PRODUCT_NAME "BassStation Editor"
    FORMATS ${BASSSTATION_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(BASSSTATION_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(BassstationEditor PRIVATE ${BASSSTATION_SOURCES})

set(BASSSTATION_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(BassstationEditor PUBLIC ${BASSSTATION_DEFINITIONS})

target_link_libraries(BassstationEditor
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# MIDI behaviour test: drives the processor with a fake output.
juce_add_console_app(basstation_midi_test PRODUCT_NAME "basstation_midi_test")
target_sources(basstation_midi_test PRIVATE tests/midi_test.cpp ${BASSSTATION_SOURCES})
target_compile_definitions(basstation_midi_test PRIVATE ${BASSSTATION_DEFINITIONS}
    JucePlugin_Name="BassStation Editor"
    BASSSTATION_TEST_DUMPS="${CMAKE_CURRENT_SOURCE_DIR}/tests/dumps")
target_link_libraries(basstation_midi_test PRIVATE
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
add_test(NAME basstation_midi COMMAND basstation_midi_test)

# Panel snapshot (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    juce_add_console_app(basstation_snapshot PRODUCT_NAME "basstation_snapshot")
    target_sources(basstation_snapshot PRIVATE tools/snapshot.cpp ${BASSSTATION_SOURCES})
    target_compile_definitions(basstation_snapshot PRIVATE ${BASSSTATION_DEFINITIONS}
        JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="BassStation Editor")
    target_link_libraries(basstation_snapshot PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags)
endif()
