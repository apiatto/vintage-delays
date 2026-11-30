# Reel Nine: Airwindows ToTape9 / ToTape9Mono (Chris Johnson, MIT) with its own panel.
# The plugin targets are added once the panel design is settled; for now only the DSP check.

# Sample-for-sample comparison of the port with the original Airwindows code (no JUCE needed).
add_executable(reelnine_compare tools/compare.cpp)
target_include_directories(reelnine_compare PRIVATE Source tests)
if(NOT MSVC)
    target_compile_options(reelnine_compare PRIVATE -w)  # the original code is kept verbatim
endif()
target_compile_definitions(reelnine_compare PRIVATE _USE_MATH_DEFINES)  # M_PI on MSVC
add_test(NAME reelnine_matches_airwindows COMMAND reelnine_compare)
