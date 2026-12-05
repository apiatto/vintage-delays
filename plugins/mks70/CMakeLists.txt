# Hardware editor for the Roland MKS-70 (Vecoven 3.x firmware): tones and patches over SysEx.
# Built as an instrument with a silent output, like the other hardware editors.

set(MKS70_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(MKS70_FORMATS VST3 Standalone)
endif()

juce_add_plugin(Mks70Editor
    COMPANY_NAME "Slopebox Audio"
    BUNDLE_ID "audio.slopebox.mks70editor"
    PLUGIN_MANUFACTURER_CODE Slpb
    PLUGIN_CODE Mk70
    PRODUCT_NAME "MKS-70 Editor"
    FORMATS ${MKS70_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Fx
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(MKS70_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(Mks70Editor PRIVATE ${MKS70_SOURCES})

set(MKS70_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(Mks70Editor PUBLIC ${MKS70_DEFINITIONS})

target_link_libraries(Mks70Editor
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# MIDI behaviour test: drives the processor with a fake output.
juce_add_console_app(mks70_midi_test PRODUCT_NAME "mks70_midi_test")
target_sources(mks70_midi_test PRIVATE tests/midi_test.cpp ${MKS70_SOURCES})
target_compile_definitions(mks70_midi_test PRIVATE ${MKS70_DEFINITIONS}
    JucePlugin_Name="MKS-70 Editor")
target_link_libraries(mks70_midi_test PRIVATE
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
add_test(NAME mks70_midi COMMAND mks70_midi_test)

# Panel snapshot (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    juce_add_console_app(mks70_snapshot PRODUCT_NAME "mks70_snapshot")
    target_sources(mks70_snapshot PRIVATE tools/snapshot.cpp ${MKS70_SOURCES})
    target_compile_definitions(mks70_snapshot PRIVATE ${MKS70_DEFINITIONS}
        JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="MKS-70 Editor")
    target_link_libraries(mks70_snapshot PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags)
endif()
