cmake_minimum_required(VERSION 3.22)
project(PsyGate VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

if(APPLE)
    set(PSY_FORMATS VST3 AU)
else()
    set(PSY_FORMATS VST3)
endif()

juce_add_plugin(PsyGate
    COMPANY_NAME "Erreti"
    PLUGIN_MANUFACTURER_CODE Errt
    PLUGIN_CODE Pgat
    FORMATS ${PSY_FORMATS}
    PRODUCT_NAME "PsyGate"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(PsyGate PRIVATE
    GateProcessor.cpp
    GateProcessor.h
    GateEditor.cpp
    GateEditor.h
    GateEngine.h
    PsyUI.h)
target_include_directories(PsyGate PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(PsyGate PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(PsyGate
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags
           juce::juce_recommended_warning_flags)
