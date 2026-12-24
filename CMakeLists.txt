cmake_minimum_required(VERSION 3.22)
project(ZapFX VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Self-contained static MSVC runtime on Windows 10+ x64 (no external VCRUNTIME DLL needed)
if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(ZAPFX_BUILD_PLUGIN "Build JUCE VST3 and Standalone targets" ON)
option(ZAPFX_BUILD_TESTS  "Build headless DSP smoke test" ON)

# ------------------------------------------------------------------------------
# Headless DSP Smoke Test (zero JUCE dependency)
# ------------------------------------------------------------------------------
if(ZAPFX_BUILD_TESTS)
    add_executable(ZapDspSmokeTest
        Tests/ZapDspSmokeTest.cpp
    )
    target_include_directories(ZapDspSmokeTest PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source
    )
    target_compile_features(ZapDspSmokeTest PRIVATE cxx_std_17)
    if(MSVC)
        target_compile_options(ZapDspSmokeTest PRIVATE /W4)
    else()
        target_compile_options(ZapDspSmokeTest PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

# ------------------------------------------------------------------------------
# JUCE 8 VST3 & Standalone Plugin
# ------------------------------------------------------------------------------
if(ZAPFX_BUILD_PLUGIN)
    if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
        message(STATUS "ZapFX: Using local JUCE at ${JUCE_DIR}")
        add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
    else()
        message(STATUS "ZapFX: Fetching JUCE 8.0.15 via FetchContent...")
        include(FetchContent)
        FetchContent_Declare(
            JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG        8.0.15
            GIT_SHALLOW    TRUE
        )
        FetchContent_MakeAvailable(JUCE)
    endif()

    juce_add_plugin(ZapFX
        COMPANY_NAME                "ZapAudio"
        PLUGIN_MANUFACTURER_CODE    ZapA
        PLUGIN_CODE                 ZpFx
        FORMATS                     VST3 Standalone
        PRODUCT_NAME                "Zap FX"
        DESCRIPTION                 "Hard-hitting ultra-short EDM pre-snare transient zap generator and processor"
        IS_SYNTH                    FALSE
        NEEDS_MIDI_INPUT            TRUE
        NEEDS_MIDI_OUTPUT           FALSE
        IS_MIDI_EFFECT              FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD     FALSE
        VST3_CATEGORIES             Fx Distortion PitchShift
    )

    target_sources(ZapFX PRIVATE
        Source/PluginProcessor.h
        Source/PluginProcessor.cpp
        Source/PluginEditor.h
        Source/PluginEditor.cpp
        Source/UI/ZapLookAndFeel.h
        Source/UI/ZapLookAndFeel.cpp
        Source/UI/ZapCurveDisplay.h
        Source/DSP/TransientDetector.h
        Source/DSP/PitchSweepProcessor.h
        Source/DSP/ZapEnvelopeGate.h
        Source/DSP/ZapDSPChain.h
    )

    target_include_directories(ZapFX PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source
    )

    target_compile_definitions(ZapFX PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
    )

    if(WIN32)
        target_compile_definitions(ZapFX PRIVATE _WIN32_WINNT=0x0A00 WINVER=0x0A00)
    endif()

    target_link_libraries(ZapFX
        PRIVATE
            juce::juce_audio_utils
            juce::juce_audio_processors
            juce::juce_gui_basics
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags
    )
endif()
