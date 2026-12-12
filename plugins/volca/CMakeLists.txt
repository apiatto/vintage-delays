# Hardware editors for the Korg volca bass and volca keys: one source, two plug-ins (VOLCA_KEYS=0/1).
# Built as instruments with a silent output, like the Filter Factory Editor.

set(VOLCA_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(VOLCA_FORMATS VST3 Standalone)
endif()

set(VOLCA_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

set(VOLCA_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

function(volca_editor target model keys code product bundle)
    juce_add_plugin(${target}
        COMPANY_NAME "Slopebox Audio"
        BUNDLE_ID "audio.slopebox.${bundle}"
        PLUGIN_MANUFACTURER_CODE Slpb
        PLUGIN_CODE ${code}
        PRODUCT_NAME "${product}"
        FORMATS ${VOLCA_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        VST3_CATEGORIES Instrument Synth
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(${target} PRIVATE ${VOLCA_SOURCES})
    target_compile_definitions(${target} PUBLIC ${VOLCA_DEFINITIONS} VOLCA_KEYS=${keys})
    target_link_libraries(${target}
        PRIVATE
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    # MIDI behaviour test: drives the processor with a fake output.
    juce_add_console_app(${model}_midi_test PRODUCT_NAME "${model}_midi_test")
    target_sources(${model}_midi_test PRIVATE tests/midi_test.cpp ${VOLCA_SOURCES})
    target_compile_definitions(${model}_midi_test PRIVATE ${VOLCA_DEFINITIONS} VOLCA_KEYS=${keys}
        JucePlugin_Name="${product}")
    target_link_libraries(${model}_midi_test PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
    add_test(NAME ${model}_midi COMMAND ${model}_midi_test)

    # Panel snapshot (needs a display; on Linux run it under xvfb-run).
    if(VDC_BUILD_DOC_TOOLS)
        juce_add_console_app(${model}_snapshot PRODUCT_NAME "${model}_snapshot")
        target_sources(${model}_snapshot PRIVATE tools/snapshot.cpp ${VOLCA_SOURCES})
        target_compile_definitions(${model}_snapshot PRIVATE ${VOLCA_DEFINITIONS} VOLCA_KEYS=${keys}
            JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="${product}")
        target_link_libraries(${model}_snapshot PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
    endif()
endfunction()

volca_editor(VolcaBassEditor volcabass 0 Vbse "Volca Bass Editor" volcabasseditor)
volca_editor(VolcaKeysEditor volcakeys 1 Vkse "Volca Keys Editor" volcakeyseditor)
