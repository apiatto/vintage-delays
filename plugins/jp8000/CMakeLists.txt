# Hardware editor for the Roland JP-8000 (and JP-8080): performance and patches over SysEx,
# with the panel of the JE-8086 "jeTrancy" skin (GPLv3, see Resources/skin/LEGGIMI.txt).
# Built as an instrument with a silent output, like the other hardware editors.

set(JP_FORMATS AU VST3 Standalone)
if(NOT APPLE)
    set(JP_FORMATS VST3 Standalone)
endif()

juce_add_plugin(JP8000Editor
    COMPANY_NAME "Slopebox Audio"
    BUNDLE_ID "audio.slopebox.jp8000editor"
    PLUGIN_MANUFACTURER_CODE Slpb
    PLUGIN_CODE JP8e
    PRODUCT_NAME "JP-8000 Editor"
    FORMATS ${JP_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Fx
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(JP8000EditorData
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES
        Resources/skin/panel.jpg
        Resources/skin/knob_page0.png
        Resources/skin/slider.png
        Resources/skin/led_red.png
        Resources/skin/led2_red.png
        Resources/skin/button_black_led.png
        Resources/skin/button_black.png
        Resources/skin/button_red.png
        Resources/skin/button_white_led.png
        Resources/skin/tab_blank.png
        Resources/skin/Metropolis-SemiBold.ttf
        Resources/skin/Vipnagorgialla_Rg.ttf)

set(JP_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_sources(JP8000Editor PRIVATE ${JP_SOURCES})

set(JP_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(JP8000Editor PUBLIC ${JP_DEFINITIONS})

target_link_libraries(JP8000Editor
    PRIVATE
        JP8000EditorData
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# MIDI behaviour test: drives the processor with a fake output.
juce_add_console_app(jp8000_midi_test PRODUCT_NAME "jp8000_midi_test")
target_sources(jp8000_midi_test PRIVATE tests/midi_test.cpp ${JP_SOURCES})
target_compile_definitions(jp8000_midi_test PRIVATE ${JP_DEFINITIONS}
    JucePlugin_Name="JP-8000 Editor")
target_link_libraries(jp8000_midi_test PRIVATE
    JP8000EditorData
    juce::juce_audio_utils
    juce::juce_recommended_config_flags)
add_test(NAME jp8000_midi COMMAND jp8000_midi_test)

# Panel snapshot (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    juce_add_console_app(jp8000_snapshot PRODUCT_NAME "jp8000_snapshot")
    target_sources(jp8000_snapshot PRIVATE tools/snapshot.cpp ${JP_SOURCES})
    target_compile_definitions(jp8000_snapshot PRIVATE ${JP_DEFINITIONS}
        JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="JP-8000 Editor")
    target_link_libraries(jp8000_snapshot PRIVATE
        JP8000EditorData
        juce::juce_audio_utils
        juce::juce_recommended_config_flags)
endif()
