cmake_minimum_required(VERSION 3.22)
project(CristianVocalSuite VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(CristianVocalSuite
    COMPANY_NAME "CristianPlugins"
    PLUGIN_MANUFACTURER_CODE Crpl
    PLUGIN_CODE Cvs1
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "CristianVocalSuite"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(CristianVocalSuite PRIVATE
    CP_DSP.h
    CP_Processor.h
    CP_Processor.cpp
    CP_Editor.h
    CP_Editor.cpp)

target_compile_definitions(CristianVocalSuite PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(CristianVocalSuite
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
