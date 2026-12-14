# Hardware editor for the E-mu Proteus/1 XR: live edit with Parameter Value messages, preset dumps,
# librarian and backup, with a panel drawn in code (mockup in the project folder). Built as an
# instrument with a silent output, like the other hardware editors.

set(PR_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(PR_FORMATS VST3 Standalone)
endif()

juce_add_plugin(ProteusEditor
    COMPANY_NAME "Slopebox Audio"
    BUNDLE_ID "audio.slopebox.proteuseditor"
    PLUGIN_MANUFACTURER_CODE Slpb
    PLUGIN_CODE P1xr
    PRODUCT_NAME "Proteus 1XR Editor"
    FORMATS ${PR_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Fx
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(PR_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(ProteusEditor PRIVATE ${PR_SOURCES})

set(PR_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(ProteusEditor PUBLIC ${PR_DEFINITIONS})

target_link_libraries(ProteusEditor
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# MIDI behaviour test: the real RAM backup of Ale's unit, and the processor against a fake output.
juce_add_console_app(proteus_midi_test PRODUCT_NAME "proteus_midi_test")
target_sources(proteus_midi_test PRIVATE tests/midi_test.cpp ${PR_SOURCES})
target_compile_definitions(proteus_midi_test PRIVATE ${PR_DEFINITIONS} JucePlugin_Name="Proteus 1XR Editor"
    PR_TESTDATA="${CMAKE_CURRENT_SOURCE_DIR}/testdata")
target_link_libraries(proteus_midi_test PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
add_test(NAME proteus_midi COMMAND proteus_midi_test)

# Panel snapshot (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    juce_add_console_app(proteus_snapshot PRODUCT_NAME "proteus_snapshot")
    target_sources(proteus_snapshot PRIVATE tools/snapshot.cpp ${PR_SOURCES})
    target_compile_definitions(proteus_snapshot PRIVATE ${PR_DEFINITIONS} JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="Proteus 1XR Editor"
        PR_TESTDATA="${CMAKE_CURRENT_SOURCE_DIR}/testdata")
    target_link_libraries(proteus_snapshot PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
