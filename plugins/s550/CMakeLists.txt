# Hardware editor for the Roland S-550 sampler (work in progress).
# Step 1: the system exclusive layer (Source/S550Sysex.h) and its tests; read-only tools for the unit in tools/.
# The AU/VST3 editor target is added once the first reads from Ale's unit have confirmed the open points.

add_executable(s550_sysex_test tests/sysex_test.cpp)
target_compile_features(s550_sysex_test PRIVATE cxx_std_17)
add_test(NAME s550_sysex COMMAND s550_sysex_test)
