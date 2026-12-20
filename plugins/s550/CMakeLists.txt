# Hardware editor for the Roland S-550 sampler: live edit with DT1 messages into the unit's RAM, reading with RQ1,
# scenes and backups as .syx, a panel drawn in code (mockup in the project folder). Built as an instrument with a
# silent output, like the other hardware editors.

set(S5_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(S5_FORMATS VST3 Standalone)
endif()

juce_add_plugin(S550Editor
    COMPANY_NAME "Slopebox Audio"
    BUNDLE_ID "audio.slopebox.s550editor"
    PLUGIN_MANUFACTURER_CODE Slpb
    PLUGIN_CODE S550
    PRODUCT_NAME "S-550 Editor"
    FORMATS ${S5_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Fx
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(S5_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(S550Editor PRIVATE ${S5_SOURCES})

set(S5_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(S550Editor PUBLIC ${S5_DEFINITIONS})

target_link_libraries(S550Editor
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# SysEx layer, no JUCE.
add_executable(s550_sysex_test tests/sysex_test.cpp)
target_compile_features(s550_sysex_test PRIVATE cxx_std_17)
add_test(NAME s550_sysex COMMAND s550_sysex_test)

# MIDI behaviour test: the processor against a fake output, and the real backup of Ale's unit when present.
juce_add_console_app(s550_midi_test PRODUCT_NAME "s550_midi_test")
target_sources(s550_midi_test PRIVATE tests/midi_test.cpp ${S5_SOURCES})
target_compile_definitions(s550_midi_test PRIVATE ${S5_DEFINITIONS} JucePlugin_Name="S-550 Editor"
    S5_TESTDATA="${CMAKE_CURRENT_SOURCE_DIR}/testdata")
target_link_libraries(s550_midi_test PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
add_test(NAME s550_midi COMMAND s550_midi_test)

# Panel snapshot (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    juce_add_console_app(s550_snapshot PRODUCT_NAME "s550_snapshot")
    target_sources(s550_snapshot PRIVATE tools/snapshot.cpp ${S5_SOURCES})
    target_compile_definitions(s550_snapshot PRIVATE ${S5_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="S-550 Editor"
        S5_TESTDATA="${CMAKE_CURRENT_SOURCE_DIR}/testdata")
    target_link_libraries(s550_snapshot PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
