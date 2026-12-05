cmake_minimum_required(VERSION 3.22)

# Static MSVC runtime: the plugin runs without a VC++ redistributable installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(KeneVocalRiser VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- JUCE (downloaded automatically on first configure) --------------------
# To use a local checkout instead:  cmake -B build -DFETCHCONTENT_SOURCE_DIR_JUCE=C:/path/to/JUCE
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(JUCE)

# ---- Plugin target ---------------------------------------------------------
juce_add_plugin(KeneVocalRiser
    COMPANY_NAME               "KENE Audio"
    PLUGIN_MANUFACTURER_CODE   Kene
    PLUGIN_CODE                Kvrs
    FORMATS                    VST3 Standalone
    PRODUCT_NAME               "KENE Vocal Riser"
    VST3_CATEGORIES            Fx
    IS_SYNTH                   FALSE
    NEEDS_MIDI_INPUT           FALSE
    NEEDS_MIDI_OUTPUT          FALSE
    COPY_PLUGIN_AFTER_BUILD    FALSE)

target_sources(KeneVocalRiser PRIVATE
    Source/Common.h
    Source/Parameters.h
    Source/RiserEngine.h
    Source/RiserEngine.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/KeneUI.h
    Source/RiserDisplay.h
    Source/RiserDisplay.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp)

target_compile_definitions(KeneVocalRiser PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(KeneVocalRiser
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- Optional: headless test program (engine, capture, playback, WAV, host, thread-safety, editor) ----
#   cmake -B build -DKENE_BUILD_TESTS=ON ; cmake --build build --config Debug --target KeneTests
option(KENE_BUILD_TESTS "Build the KeneTests console program" OFF)
if(KENE_BUILD_TESTS)
    juce_add_console_app(KeneTests PRODUCT_NAME "KeneTests")
    target_sources(KeneTests PRIVATE
        Tests/KeneTests.cpp
        Source/RiserEngine.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/RiserDisplay.cpp)
    target_include_directories(KeneTests PRIVATE Source)
    target_compile_definitions(KeneTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(KeneTests
        PRIVATE juce::juce_audio_utils
        PUBLIC  juce::juce_recommended_config_flags)
endif()
