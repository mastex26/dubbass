cmake_minimum_required(VERSION 3.22)
project(StepChop VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(StepChop
    PRODUCT_NAME "StepChop 2000" COMPANY_NAME "mastex26"
    PLUGIN_MANUFACTURER_CODE Mstx PLUGIN_CODE Stch
    FORMATS VST3 Standalone IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT TRUE
    VST3_CATEGORIES Instrument Sampler)
target_sources(StepChop PRIVATE src/Plugin.cpp)
target_compile_definitions(StepChop PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(StepChop PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

enable_testing()
add_executable(engine_test tests/engine_test.cpp)
add_test(NAME engine COMMAND engine_test)

juce_add_console_app(snapshot)
target_sources(snapshot PRIVATE tests/snapshot.cpp)
target_compile_definitions(snapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=0)
target_link_libraries(snapshot PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
