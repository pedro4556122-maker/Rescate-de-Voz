cmake_minimum_required(VERSION 3.22)

# Windows: enlaza el runtime de Visual C++ de forma estatica, para que el plugin
# funcione sin instalar nada extra. (Debe ir antes de project().)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# macOS: binario universal (Apple Silicon + Intel)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

project(RescateDeVoz VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.18-security
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(RescateDeVoz
    COMPANY_NAME                "Pedro"
    PLUGIN_MANUFACTURER_CODE    Pedr
    PLUGIN_CODE                 Rsvz
    FORMATS                     VST3
    PRODUCT_NAME                "Rescate de Voz"
    VST3_CATEGORIES             Fx
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE)

target_sources(RescateDeVoz PRIVATE
    PluginProcessor.cpp
    PluginProcessor.h
    PluginEditor.cpp
    PluginEditor.h
    VoiceRescueDSP.h)

target_include_directories(RescateDeVoz PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

target_compile_definitions(RescateDeVoz PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(RescateDeVoz
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Pruebas del motor de audio (sin JUCE):  cmake -B build -DRESCATE_BUILD_TESTS=ON
option(RESCATE_BUILD_TESTS "Compilar las pruebas del motor de audio" OFF)
if(RESCATE_BUILD_TESTS)
    add_executable(dsp_test dsp_test.cpp)
    target_include_directories(dsp_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

