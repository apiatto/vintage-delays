# Hardware editor for the Electrix Filter Factory: every control is a MIDI controller.
# Built as an instrument with a silent output, like the Drumstation Editor.

set(FILTERFACTORY_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(FILTERFACTORY_FORMATS VST3 Standalone)
endif()

juce_add_plugin(FilterFactoryEditor
    COMPANY_NAME "Slopebox Audio"
    BUNDLE_ID "audio.slopebox.filterfactoryeditor"
    PLUGIN_MANUFACTURER_CODE Slpb
    PLUGIN_CODE Ffed
    PRODUCT_NAME "FilterFactory Editor"
    FORMATS ${FILTERFACTORY_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Instrument Fx
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(FILTERFACTORY_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(FilterFactoryEditor PRIVATE ${FILTERFACTORY_SOURCES})

set(FILTERFACTORY_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(FilterFactoryEditor PUBLIC ${FILTERFACTORY_DEFINITIONS})

target_link_libraries(FilterFactoryEditor
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# MIDI behaviour test: drives the processor with a fake output.
juce_add_console_app(filterfactory_midi_test PRODUCT_NAME "filterfactory_midi_test")
target_sources(filterfactory_midi_test PRIVATE tests/midi_test.cpp ${FILTERFACTORY_SOURCES})
target_compile_definitions(filterfactory_midi_test PRIVATE ${FILTERFACTORY_DEFINITIONS}
    JucePlugin_Name="FilterFactory Editor")
target_link_libraries(filterfactory_midi_test PRIVATE
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
add_test(NAME filterfactory_midi COMMAND filterfactory_midi_test)

# Panel snapshot (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    juce_add_console_app(filterfactory_snapshot PRODUCT_NAME "filterfactory_snapshot")
    target_sources(filterfactory_snapshot PRIVATE tools/snapshot.cpp ${FILTERFACTORY_SOURCES})
    target_compile_definitions(filterfactory_snapshot PRIVATE ${FILTERFACTORY_DEFINITIONS}
        JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="FilterFactory Editor")
    target_link_libraries(filterfactory_snapshot PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags)
endif()
