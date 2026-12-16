cmake_minimum_required(VERSION 3.22)

project(Duress VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

# JUCE: use a local checkout if present, otherwise fetch 8.0.10 from GitHub.
set(JUCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../Slice Lab/external/JUCE" CACHE PATH "Path to a JUCE checkout")
if(EXISTS "${JUCE_PATH}/CMakeLists.txt")
    add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# KobDSP: shared header-only DSP (the oversampler). ../KobDSP if present, else fetched from GitHub.
set(KOBDSP_DIR "" CACHE PATH "Local KobDSP checkout (optional)")
if(NOT KOBDSP_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../KobDSP/CMakeLists.txt")
    set(KOBDSP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../KobDSP")
endif()
if(KOBDSP_DIR)
    add_subdirectory(${KOBDSP_DIR} KobDSP)
else()
    include(FetchContent)
    FetchContent_Declare(KobDSP GIT_REPOSITORY https://github.com/kevinoneill571-ux/KobDSP.git GIT_TAG main GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(KobDSP)
endif()

option(DURESS_COPY_AFTER_BUILD "Copy the plug-in into ~/Library/Audio/Plug-Ins after building" ON)

juce_add_plugin(Duress
    COMPANY_NAME "Duress Audio"
    BUNDLE_ID "com.duressaudio.duress"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${DURESS_COPY_AFTER_BUILD}
    PLUGIN_MANUFACTURER_CODE Drss
    PLUGIN_CODE Drs1
    AU_MAIN_TYPE kAudioUnitType_Effect
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "Duress")

target_sources(Duress PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)

target_compile_definitions(Duress PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Duress
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        kobdsp::kobdsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Headless DSP tests (no JUCE needed: the engine is plain C++)
add_executable(DuressTests Tests/DspTests.cpp)
target_include_directories(DuressTests PRIVATE Source)
target_link_libraries(DuressTests PRIVATE kobdsp::kobdsp)
