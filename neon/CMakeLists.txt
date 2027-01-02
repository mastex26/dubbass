cmake_minimum_required(VERSION 3.22)
project(NeonMix VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
if (MSVC)
    add_compile_options(/utf-8)
endif()
juce_add_plugin(NeonMix
    PRODUCT_NAME "MSX NeonMix AI" COMPANY_NAME "Mastex"
    PLUGIN_MANUFACTURER_CODE Mstx PLUGIN_CODE Neon
    FORMATS VST3 Standalone
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE
    VST3_CATEGORIES Fx Mastering)
target_sources(NeonMix PRIVATE src/Plugin.cpp)
target_compile_definitions(NeonMix PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(NeonMix PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

enable_testing()
add_executable(engine_test tests/engine_test.cpp)
add_test(NAME engine COMMAND engine_test)

juce_add_console_app(snapshot)
target_sources(snapshot PRIVATE tests/snapshot.cpp)
target_compile_definitions(snapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(snapshot PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
