cmake_minimum_required(VERSION 3.22)

project(DistortionBank VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

option(DBANK_BUILD_PLUGIN "Build the JUCE plugin" ON)
option(DBANK_BUILD_TESTS "Build the DSP tests" ON)
if(APPLE)
    set(DBANK_DEFAULT_FORMATS VST3 AU Standalone)
else()
    set(DBANK_DEFAULT_FORMATS VST3 Standalone)
endif()
set(DBANK_FORMATS "${DBANK_DEFAULT_FORMATS}" CACHE STRING "Plugin formats to build")

# JUCE-unabhängiger DSP-Kern (wird vom Plugin und von den Tests genutzt)
add_library(dbank_dsp STATIC
    Source/dsp/EffectRegistry.cpp
    Source/dsp/EffectSlot.cpp
    Source/dsp/Engine.cpp)
target_include_directories(dbank_dsp PUBLIC Source/dsp)
set_target_properties(dbank_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(dbank_dsp PRIVATE /W4 /fp:fast)
else()
    target_compile_options(dbank_dsp PRIVATE -Wall -Wextra)
endif()

if(DBANK_BUILD_TESTS)
    enable_testing()
    add_executable(dbank_tests tests/DspTests.cpp)
    target_link_libraries(dbank_tests PRIVATE dbank_dsp)
    add_test(NAME dsp_tests COMMAND dbank_tests)
endif()

if(DBANK_BUILD_PLUGIN)
    # JUCE: entweder lokaler Checkout (-DJUCE_DIR=...) oder automatischer Download
    if(DEFINED JUCE_DIR)
        add_subdirectory(${JUCE_DIR} JUCE)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG 8.0.9
            GIT_SHALLOW ON)
        FetchContent_MakeAvailable(JUCE)
    endif()

    juce_add_plugin(DistortionBank
        COMPANY_NAME "Bebe"
        PLUGIN_MANUFACTURER_CODE Bebe
        PLUGIN_CODE DsCb
        FORMATS ${DBANK_FORMATS}
        PLUGIN_NAME "Distortion & Colour Bank"
        PRODUCT_NAME "DistortionColourBank"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Distortion)

    target_sources(DistortionBank PRIVATE
        Source/Params.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)

    target_compile_definitions(DistortionBank PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(DistortionBank
        PRIVATE
            dbank_dsp
            juce::juce_audio_processors
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    # Standalone braucht Audio-Geräte (ALSA unter Linux)
    if("Standalone" IN_LIST DBANK_FORMATS)
        target_link_libraries(DistortionBank PRIVATE juce::juce_audio_utils)
    endif()

    if(DBANK_BUILD_TESTS)
        # Integrationstest: Processor + Editor ohne Host
        add_executable(dbank_plugin_tests tests/PluginTests.cpp)
        target_compile_definitions(dbank_plugin_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(dbank_plugin_tests PRIVATE DistortionBank dbank_dsp
            PUBLIC juce::juce_recommended_config_flags)
        target_include_directories(dbank_plugin_tests PRIVATE $<TARGET_PROPERTY:DistortionBank,INCLUDE_DIRECTORIES>)
        add_test(NAME plugin_tests COMMAND dbank_plugin_tests)
    endif()
endif()
