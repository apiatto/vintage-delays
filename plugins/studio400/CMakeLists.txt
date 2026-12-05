# Hardware editor for the DigiTech Studio 400: modules and parameters over SysEx.
# Built as an instrument with a silent output, like the other hardware editors.

set(S400_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(S400_FORMATS VST3 Standalone)
endif()

juce_add_plugin(Studio400Editor
    VERSION 1.0.0
    COMPANY_NAME "Slopebox Audio"
    BUNDLE_ID "audio.slopebox.studio400editor"
    PLUGIN_MANUFACTURER_CODE Slpb
    PLUGIN_CODE S4ed
    PRODUCT_NAME "Studio 400 Editor"
    FORMATS ${S400_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Fx
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(S400_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(Studio400Editor PRIVATE ${S400_SOURCES})

set(S400_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(Studio400Editor PUBLIC ${S400_DEFINITIONS})

target_link_libraries(Studio400Editor
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# MIDI behaviour test: drives the processor with a fake output.
juce_add_console_app(studio400_midi_test PRODUCT_NAME "studio400_midi_test")
target_sources(studio400_midi_test PRIVATE tests/midi_test.cpp ${S400_SOURCES})
target_compile_definitions(studio400_midi_test PRIVATE ${S400_DEFINITIONS}
    JucePlugin_Name="Studio 400 Editor")
target_link_libraries(studio400_midi_test PRIVATE
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
add_test(NAME studio400_midi COMMAND studio400_midi_test)

# Panel snapshot (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    juce_add_console_app(studio400_snapshot PRODUCT_NAME "studio400_snapshot")
    target_sources(studio400_snapshot PRIVATE tools/snapshot.cpp ${S400_SOURCES})
    target_compile_definitions(studio400_snapshot PRIVATE ${S400_DEFINITIONS}
        JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="Studio 400 Editor")
    target_link_libraries(studio400_snapshot PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags)
endif()
