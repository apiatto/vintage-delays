# Hardware editor for the Roland D-10: tones (LA synthesis) and the Performance patch over SysEx.
# Built as an instrument with a silent output, like the other hardware editors.

set(D10_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(D10_FORMATS VST3 Standalone)
endif()

juce_add_plugin(D10Editor
    COMPANY_NAME "Slopebox Audio"
    BUNDLE_ID "audio.slopebox.d10editor"
    PLUGIN_MANUFACTURER_CODE Slpb
    PLUGIN_CODE D10e
    PRODUCT_NAME "D-10 Editor"
    FORMATS ${D10_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Fx
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(D10_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(D10Editor PRIVATE ${D10_SOURCES})

set(D10_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(D10Editor PUBLIC ${D10_DEFINITIONS})

target_link_libraries(D10Editor
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# MIDI behaviour test: drives the processor with a fake output.
juce_add_console_app(d10_midi_test PRODUCT_NAME "d10_midi_test")
target_sources(d10_midi_test PRIVATE tests/midi_test.cpp ${D10_SOURCES})
target_compile_definitions(d10_midi_test PRIVATE ${D10_DEFINITIONS}
    JucePlugin_Name="D-10 Editor")
target_link_libraries(d10_midi_test PRIVATE
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
add_test(NAME d10_midi COMMAND d10_midi_test)

# Panel snapshot (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    juce_add_console_app(d10_snapshot PRODUCT_NAME "d10_snapshot")
    target_sources(d10_snapshot PRIVATE tools/snapshot.cpp ${D10_SOURCES})
    target_compile_definitions(d10_snapshot PRIVATE ${D10_DEFINITIONS}
        JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="D-10 Editor")
    target_link_libraries(d10_snapshot PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags)
endif()
