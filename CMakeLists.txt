cmake_minimum_required(VERSION 3.22)
project(NuVox VERSION 1.2.0 LANGUAGES C CXX)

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
    VERSION 1.2.0
    COMPANY_NAME "Nu Legacy"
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

# v1.1.0 face-match v2: rendered image assets for the editor face
juce_add_binary_data(NuVoxAssets SOURCES
    Source/Assets/background.png
    Source/Assets/knob.png
    Source/Assets/knob_large.png)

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
    NuVoxAssets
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

# v1.1.0 RE-SPEC round harness (Victor Phase 2): module benches + processor renderer + state test
juce_add_console_app(NuVoxReSpecTest PRODUCT_NAME "NuVoxReSpecTest")
juce_generate_juce_header(NuVoxReSpecTest)
target_sources(NuVoxReSpecTest PRIVATE Tests/ReSpecTest.cpp)
target_include_directories(NuVoxReSpecTest PRIVATE Source)
target_compile_definitions(NuVoxReSpecTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NuVoxReSpecTest PRIVATE juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_dsp juce::juce_recommended_config_flags)

juce_add_console_app(NuVoxReSpecRender PRODUCT_NAME "NuVoxReSpecRender")
juce_generate_juce_header(NuVoxReSpecRender)
target_sources(NuVoxReSpecRender PRIVATE Tests/ReSpecRender.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(NuVoxReSpecRender PRIVATE Source)
target_compile_definitions(NuVoxReSpecRender PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="NuVox")
target_link_libraries(NuVoxReSpecRender PRIVATE NuVoxAssets juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics juce::juce_recommended_config_flags)

juce_add_console_app(NuVoxReSpecState PRODUCT_NAME "NuVoxReSpecState")
juce_generate_juce_header(NuVoxReSpecState)
target_sources(NuVoxReSpecState PRIVATE Tests/ReSpecState.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(NuVoxReSpecState PRIVATE Source)
target_compile_definitions(NuVoxReSpecState PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="NuVox")
target_link_libraries(NuVoxReSpecState PRIVATE NuVoxAssets juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics juce::juce_recommended_config_flags)

# v1.1.0 FIX ROUND 2 harness (Victor): compressor silence-state trace + NR instrumentation
juce_add_console_app(NuVoxFix2Test PRODUCT_NAME "NuVoxFix2Test")
juce_generate_juce_header(NuVoxFix2Test)
target_sources(NuVoxFix2Test PRIVATE Tests/Fix2Test.cpp)
target_include_directories(NuVoxFix2Test PRIVATE Source)
target_compile_definitions(NuVoxFix2Test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NuVoxFix2Test PRIVATE juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_dsp juce::juce_recommended_config_flags)

# v1.1.0 FIX ROUND 3 harness (Victor): pause-state / tonality instrumentation
juce_add_console_app(NuVoxFix3Test PRODUCT_NAME "NuVoxFix3Test")
juce_generate_juce_header(NuVoxFix3Test)
target_sources(NuVoxFix3Test PRIVATE Tests/Fix3Test.cpp)
target_include_directories(NuVoxFix3Test PRIVATE Source)
target_compile_definitions(NuVoxFix3Test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NuVoxFix3Test PRIVATE juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_dsp juce::juce_recommended_config_flags)

# v1.1.0 face-match screenshot harness (Victor): renders the real editor to PNG
juce_add_console_app(NuVoxFaceShot PRODUCT_NAME "NuVoxFaceShot")
juce_generate_juce_header(NuVoxFaceShot)
target_sources(NuVoxFaceShot PRIVATE Tests/FaceShot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(NuVoxFaceShot PRIVATE Source)
target_compile_definitions(NuVoxFaceShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="NuVox" JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(NuVoxFaceShot PRIVATE NuVoxAssets juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics juce::juce_recommended_config_flags)

# v1.1.0 upgrade harness (Duke spec §10: hum/hiss/gate/comp/EQ)
juce_add_console_app(NuVoxUpgradeTest PRODUCT_NAME "NuVoxUpgradeTest")
juce_generate_juce_header(NuVoxUpgradeTest)
target_sources(NuVoxUpgradeTest PRIVATE Tests/UpgradeTest.cpp)
target_include_directories(NuVoxUpgradeTest PRIVATE Source)
target_compile_definitions(NuVoxUpgradeTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NuVoxUpgradeTest PRIVATE juce::juce_core juce::juce_audio_basics juce::juce_dsp juce::juce_recommended_config_flags)

# Live Analyzer (Dec 8): Duke's verification harness for the spectrum
# engine + NR curve snapshot. Console app, not part of the plug-in.
juce_add_console_app(NuVoxAnalyzerTest PRODUCT_NAME "NuVoxAnalyzerTest")
juce_generate_juce_header(NuVoxAnalyzerTest)
target_sources(NuVoxAnalyzerTest PRIVATE Tests/AnalyzerTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(NuVoxAnalyzerTest PRIVATE Source)
target_compile_definitions(NuVoxAnalyzerTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="NuVox" JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(NuVoxAnalyzerTest PRIVATE NuVoxAssets juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics juce::juce_recommended_config_flags)

# Live Analyzer (Dec 8): face proof with a live signal running.
juce_add_console_app(NuVoxLiveFaceShot PRODUCT_NAME "NuVoxLiveFaceShot")
juce_generate_juce_header(NuVoxLiveFaceShot)
target_sources(NuVoxLiveFaceShot PRIVATE Tests/LiveFaceShot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(NuVoxLiveFaceShot PRIVATE Source)
target_compile_definitions(NuVoxLiveFaceShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="NuVox" JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(NuVoxLiveFaceShot PRIVATE NuVoxAssets juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics juce::juce_recommended_config_flags)

# v1.1.0 SECTION BYPASS harness (Victor): bypass param/state/latency checks
juce_add_console_app(NuVoxBypassTest PRODUCT_NAME "NuVoxBypassTest")
juce_generate_juce_header(NuVoxBypassTest)
target_sources(NuVoxBypassTest PRIVATE Tests/BypassTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(NuVoxBypassTest PRIVATE Source)
target_compile_definitions(NuVoxBypassTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="NuVox" JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(NuVoxBypassTest PRIVATE NuVoxAssets juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics juce::juce_recommended_config_flags)

# v1.2 FLAVOR SELECTOR harness (Victor): flavor params/state/latency + DSP behaviour benches
juce_add_console_app(NuVoxFlavorTest PRODUCT_NAME "NuVoxFlavorTest")
juce_generate_juce_header(NuVoxFlavorTest)
target_sources(NuVoxFlavorTest PRIVATE Tests/FlavorTest.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(NuVoxFlavorTest PRIVATE Source)
target_compile_definitions(NuVoxFlavorTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="NuVox" JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(NuVoxFlavorTest PRIVATE NuVoxAssets juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics juce::juce_recommended_config_flags)

# ---------------------------------------------------------------------------
# v1.1.0 Task 2 (Victor): standalone-only OUTPUT (virtual output) selector.
# Source/StandaloneMain.cpp is compiled ONLY into the Standalone target and
# provides a custom JUCEApplication (JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP,
# JUCE's sanctioned standalone customisation point) whose window adds an
# OUTPUT button for choosing the ASIO output channel pair (e.g. Apollo
# Virtual 1/2). The define is PRIVATE to the Standalone target; the shared
# plugin code and the VST3/AU targets never see it.
if(TARGET NuVox_Standalone)
    target_sources(NuVox_Standalone PRIVATE Source/StandaloneMain.cpp)
    target_compile_definitions(NuVox_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
endif()

# Standalone-opening reproduction harness (Dec 9 standalone fix round)
juce_add_console_app(NuVoxStandaloneShot PRODUCT_NAME "NuVoxStandaloneShot")
juce_generate_juce_header(NuVoxStandaloneShot)
target_sources(NuVoxStandaloneShot PRIVATE Tests/StandaloneShot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(NuVoxStandaloneShot PRIVATE Source)
target_compile_definitions(NuVoxStandaloneShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="NuVox" JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(NuVoxStandaloneShot PRIVATE NuVoxAssets juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics juce::juce_recommended_config_flags)
