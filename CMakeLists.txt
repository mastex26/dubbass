cmake_minimum_required(VERSION 3.22)
project(DubBass VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(DubBass
    PRODUCT_NAME "DubBass" COMPANY_NAME "mastex26"
    PLUGIN_MANUFACTURER_CODE Mstx PLUGIN_CODE Dbas
    FORMATS VST3 IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Instrument Synth)
target_sources(DubBass PRIVATE src/Plugin.cpp)
target_compile_definitions(DubBass PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(DubBass PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

enable_testing()
add_executable(engine_test tests/engine_test.cpp)
add_test(NAME engine COMMAND engine_test)
