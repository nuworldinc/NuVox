cmake_minimum_required(VERSION 3.22)
project(NuVox VERSION 1.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE lives next to this project (cloned by the team). Override with -DJUCE_DIR=...
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE" CACHE PATH "Path to JUCE")
add_subdirectory(${JUCE_DIR} JUCE)

# ---------------------------------------------------------------------------
# Formats.
#   VST3 + Standalone build anywhere. AU only exists on macOS.
#   AAX (Pro Tools native) requires Avid's AAX SDK + PACE signing, which are
#   NOT open downloads. It is wired in behind an option so the day the SDK is
#   in hand, AAX is a configure flag away — see README "Pro Tools / AAX".
option(NUVOX_BUILD_AAX "Build AAX (requires the Avid AAX SDK)" OFF)
set(NUVOX_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND NUVOX_FORMATS AU)
endif()
if(NUVOX_BUILD_AAX)
    list(APPEND NUVOX_FORMATS AAX)
endif()

# When cross-compiling (e.g. building the Windows VST3 from a Linux host),
# the juce_vst3_helper is compiled for the target platform and cannot run on
# the build host, so skip the VST3 auto-manifest step in that case. Hosts
# (incl. PatchWork) scan the .vst3 binary directly; moduleinfo.json is only
# an optional scan-speed optimisation. Native builds are unchanged.
set(NUVOX_VST3_MANIFEST_ARG "")
if(NOT CMAKE_HOST_SYSTEM_NAME STREQUAL CMAKE_SYSTEM_NAME)
    set(NUVOX_VST3_MANIFEST_ARG VST3_AUTO_MANIFEST FALSE)
endif()

juce_add_plugin(NuVox
    ${NUVOX_VST3_MANIFEST_ARG}
    VERSION 1.0.1
    COMPANY_NAME "NuWorld Inc"
    COMPANY_WEBSITE ""
    PLUGIN_MANUFACTURER_CODE NuWo
    PLUGIN_CODE NuVx
    FORMATS ${NUVOX_FORMATS}
    PRODUCT_NAME "NuVox"
    DESCRIPTION "Vocal noise and ambience reduction"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES "Fx" "Restoration"
    AAX_CATEGORY "AAX_ePlugInCategory_Dynamics")

juce_generate_juce_header(NuVox)

target_sources(NuVox PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(NuVox PRIVATE Source)

# MinGW-w64 (GCC 13) header hygiene: JUCE 8.0.4's juce_RenderingHelpers.h
# uses memset without including <cstring>, which the MinGW libstdc++ does
# not pull in transitively. Force-include it for GNU-on-Windows builds only;
# native Linux/MSVC builds are unaffected.
if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(NuVox PRIVATE -include cstring)
    # Ubuntu's mingw-w64 v11 headers lack the Direct2D 1.3 headers JUCE 8
    # includes on Windows (d2d1_3.h and its d2d1_2/svg/effects companions,
    # added upstream in mingw-w64 v12). Unmodified upstream copies live in
    # ../mingw-headers-overlay; add them as an include path for this build.
    target_include_directories(NuVox PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/../mingw-headers-overlay")
endif()

target_compile_definitions(NuVox PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(NuVox PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Duke's verification harness: runs the real DSP (NoiseReducer) against the
# pass/fail criteria in Duke-Spec.md and prints a per-criterion report.
juce_add_console_app(NuVoxTest PRODUCT_NAME "NuVoxTest")
juce_generate_juce_header(NuVoxTest)
target_sources(NuVoxTest PRIVATE Tests/TestMain.cpp)
target_include_directories(NuVoxTest PRIVATE Source)
target_compile_definitions(NuVoxTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NuVoxTest PRIVATE
    juce::juce_core
    juce::juce_audio_basics
    juce::juce_dsp
    juce::juce_recommended_config_flags)

# ---------------------------------------------------------------------------
# v1.0.1 regression harness: the silent-head startup test (Duke's check 7).
juce_add_console_app(NuVoxStartupTest PRODUCT_NAME "NuVoxStartupTest")
juce_generate_juce_header(NuVoxStartupTest)
target_sources(NuVoxStartupTest PRIVATE Tests/StartupTest.cpp)
target_include_directories(NuVoxStartupTest PRIVATE Source)
target_compile_definitions(NuVoxStartupTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NuVoxStartupTest PRIVATE
    juce::juce_core
    juce::juce_audio_basics
    juce::juce_dsp
    juce::juce_recommended_config_flags)

# ---------------------------------------------------------------------------
# Offline WAV renderer used for the real-world before/after tests.
juce_add_console_app(NuVoxRender PRODUCT_NAME "NuVoxRender")
juce_generate_juce_header(NuVoxRender)
target_sources(NuVoxRender PRIVATE Tests/RenderMain.cpp)
target_include_directories(NuVoxRender PRIVATE Source)
target_compile_definitions(NuVoxRender PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NuVoxRender PRIVATE
    juce::juce_core
    juce::juce_audio_basics
    juce::juce_audio_formats
    juce::juce_dsp
    juce::juce_recommended_config_flags)
