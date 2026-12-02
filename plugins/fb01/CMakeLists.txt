# Hardware editor for the Yamaha FB-01: voices and configurations over SysEx.
# Built as an instrument with a silent output, like the other hardware editors.

set(FB01_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(FB01_FORMATS VST3 Standalone)
endif()

juce_add_plugin(Fb01Editor
    COMPANY_NAME "Slopebox Audio"
    BUNDLE_ID "audio.slopebox.fb01editor"
    PLUGIN_MANUFACTURER_CODE Slpb
    PLUGIN_CODE Fbed
    PRODUCT_NAME "FB-01 Editor"
    FORMATS ${FB01_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Fx
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(FB01_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(Fb01Editor PRIVATE ${FB01_SOURCES})

set(FB01_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(Fb01Editor PUBLIC ${FB01_DEFINITIONS})

target_link_libraries(Fb01Editor
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# MIDI behaviour test: drives the processor with a fake output.
juce_add_console_app(fb01_midi_test PRODUCT_NAME "fb01_midi_test")
target_sources(fb01_midi_test PRIVATE tests/midi_test.cpp ${FB01_SOURCES})
target_compile_definitions(fb01_midi_test PRIVATE ${FB01_DEFINITIONS}
    JucePlugin_Name="FB-01 Editor")
target_link_libraries(fb01_midi_test PRIVATE
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
add_test(NAME fb01_midi COMMAND fb01_midi_test)

# Panel snapshot (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    juce_add_console_app(fb01_snapshot PRODUCT_NAME "fb01_snapshot")
    target_sources(fb01_snapshot PRIVATE tools/snapshot.cpp ${FB01_SOURCES})
    target_compile_definitions(fb01_snapshot PRIVATE ${FB01_DEFINITIONS}
        JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="FB-01 Editor")
    target_link_libraries(fb01_snapshot PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags)
endif()
