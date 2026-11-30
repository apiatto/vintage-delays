# Reel Nine: Airwindows ToTape9 / ToTape9Mono (Chris Johnson, MIT) with a panel in the style of a
# 1970s four-track tape deck. One set of sources, two plugins: stereo and mono.

function(reelnine_plugin target product plugin_code mono)
    juce_add_plugin(${target}
        COMPANY_NAME "Reel Nine"
        BUNDLE_ID "audio.reelnine.${target}"
        PLUGIN_MANUFACTURER_CODE Rln9
        PLUGIN_CODE ${plugin_code}
        PRODUCT_NAME "${product}"
        FORMATS ${VDC_PLUGIN_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES Fx Distortion
        AU_MAIN_TYPE kAudioUnitType_Effect
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources(${target} PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

    target_compile_definitions(${target} PUBLIC
        REELNINE_MONO=${mono}
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(${target}
        PRIVATE
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endfunction()

reelnine_plugin(ReelNine "Reel Nine" Rn9s 0)
reelnine_plugin(ReelNineMono "Reel Nine Mono" Rn9m 1)

# Sample-for-sample comparison of the port with the original Airwindows code (no JUCE needed).
add_executable(reelnine_compare tools/compare.cpp)
target_include_directories(reelnine_compare PRIVATE Source tests)
target_compile_definitions(reelnine_compare PRIVATE _USE_MATH_DEFINES)  # M_PI on MSVC
if(NOT MSVC)
    target_compile_options(reelnine_compare PRIVATE -w)  # the original code is kept verbatim
endif()
add_test(NAME reelnine_matches_airwindows COMMAND reelnine_compare)

# Panel snapshot (needs a display; on Linux run it under xvfb-run).
if(VDC_BUILD_DOC_TOOLS)
    foreach(mono 0 1)
        juce_add_console_app(reelnine_snapshot_${mono} PRODUCT_NAME "reelnine_snapshot_${mono}")
        target_sources(reelnine_snapshot_${mono} PRIVATE
            tools/snapshot.cpp
            Source/PluginProcessor.cpp
            Source/PluginEditor.cpp)
        target_compile_definitions(reelnine_snapshot_${mono} PRIVATE
            REELNINE_MONO=${mono} JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="Reel Nine")
        target_link_libraries(reelnine_snapshot_${mono} PRIVATE
            juce::juce_audio_utils
            juce::juce_recommended_config_flags)
    endforeach()
endif()
