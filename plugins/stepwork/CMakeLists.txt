# Stepwork SW-16: step sequencer for drum machines. A MIDI effect (AU MIDI FX in Logic) that plays
# the pattern in time with the host and drags it into Logic as a MIDI region.

set(STEPWORK_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(STEPWORK_FORMATS VST3 Standalone)
endif()

juce_add_plugin(Stepwork
    COMPANY_NAME "Slopebox Audio"
    BUNDLE_ID "audio.slopebox.stepwork"
    PLUGIN_MANUFACTURER_CODE Slpb
    PLUGIN_CODE Stpw
    PRODUCT_NAME "Stepwork SW-16"
    FORMATS ${STEPWORK_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Generator
    AU_MAIN_TYPE kAudioUnitType_MIDIProcessor
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Stepwork PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Stepwork PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Stepwork
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Engine test: DMX notes per level, swing, flam, A/B and fill cycles, MIDI file export.
juce_add_console_app(stepwork_engine_test PRODUCT_NAME "stepwork_engine_test")
target_sources(stepwork_engine_test PRIVATE tests/engine_test.cpp)
target_include_directories(stepwork_engine_test PRIVATE Source)
target_compile_definitions(stepwork_engine_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(stepwork_engine_test PRIVATE
    juce::juce_audio_basics
    juce::juce_recommended_config_flags)
add_test(NAME stepwork_engine COMMAND stepwork_engine_test)

# Panel snapshot for the manual (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    juce_add_console_app(stepwork_snapshot PRODUCT_NAME "stepwork_snapshot")
    target_sources(stepwork_snapshot PRIVATE tools/snapshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(stepwork_snapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="Stepwork SW-16")
    target_link_libraries(stepwork_snapshot PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
