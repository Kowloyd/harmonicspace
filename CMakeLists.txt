cmake_minimum_required(VERSION 3.22)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # Windows: no extra runtime to install
project(HARMONIC_SPACE VERSION 1.0.0 LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(HS_BUILD_TESTS "Build the test programs" ON)
set(HS_JUCE_PATH "" CACHE PATH "Existing JUCE folder; leave empty to download JUCE")

# --- DSP core: plain C++, no JUCE
add_library(hs_dsp STATIC
    Source/Engines/HarmonicResonator/HarmonicResonator.cpp
    Source/Engines/SympatheticReverb/SympatheticReverb.cpp
    Source/Engines/SpectralCloud/SpectralCloud.cpp)
target_include_directories(hs_dsp PUBLIC Source)
set_target_properties(hs_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(hs_dsp PRIVATE /W4 /O2)
    target_compile_definitions(hs_dsp PUBLIC _USE_MATH_DEFINES NOMINMAX)
else()
    target_compile_options(hs_dsp PRIVATE -O3 -Wall -Wextra -Wshadow -Wconversion)
endif()

# --- JUCE
if(HS_JUCE_PATH)
    add_subdirectory(${HS_JUCE_PATH} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                              GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(HS_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND HS_FORMATS AU)
endif()

juce_add_plugin(HarmonicSpace
    PRODUCT_NAME "Harmonic Space"
    COMPANY_NAME "Harmonic Space"
    BUNDLE_ID com.harmonicspace.plugin
    PLUGIN_MANUFACTURER_CODE Hspc
    PLUGIN_CODE Hrm1
    FORMATS ${HS_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    AU_MAIN_TYPE kAudioUnitType_MusicEffect      # "MIDI-controlled Effect" in Logic
    VST3_CATEGORIES Fx Reverb
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Harmonic Space processes live audio input."
    COPY_PLUGIN_AFTER_BUILD ${APPLE})

target_sources(HarmonicSpace PRIVATE
    Source/Plugin/Parameters.cpp
    Source/Plugin/PluginProcessor.cpp
    Source/Presets/PresetManager.cpp
    Source/GUI/PluginEditor.cpp
    Source/GUI/PresetBrowser.cpp
    Source/GUI/StepGrid.cpp)
target_compile_definitions(HarmonicSpace PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(HarmonicSpace
    PRIVATE hs_dsp juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# --- Tests
if(HS_BUILD_TESTS)
    enable_testing()
    add_executable(hs_dsp_tests Tests/DSPTests/ResonatorTests.cpp)
    target_link_libraries(hs_dsp_tests PRIVATE hs_dsp)
    add_test(NAME dsp COMMAND hs_dsp_tests)
    add_executable(hs_reverb_tests Tests/DSPTests/ReverbTests.cpp)
    target_link_libraries(hs_reverb_tests PRIVATE hs_dsp)
    add_test(NAME reverb COMMAND hs_reverb_tests)
    add_executable(hs_cloud_tests Tests/DSPTests/CloudTests.cpp)
    target_link_libraries(hs_cloud_tests PRIVATE hs_dsp)
    add_test(NAME cloud COMMAND hs_cloud_tests)
    add_executable(hs_performance_tests Tests/DSPTests/PerformanceTests.cpp)
    target_link_libraries(hs_performance_tests PRIVATE hs_dsp)
    add_test(NAME performance_modules COMMAND hs_performance_tests)

    # Loads the finished VST3 the way a DAW does.
    juce_add_console_app(hs_host_test)
    target_sources(hs_host_test PRIVATE Tests/PluginTests/HostTest.cpp)
    target_compile_definitions(hs_host_test PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(hs_host_test PRIVATE juce::juce_audio_processors juce::juce_audio_formats)
    add_dependencies(hs_host_test HarmonicSpace_VST3)
    get_target_property(HS_VST3 HarmonicSpace_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
    add_test(NAME vst3_host COMMAND hs_host_test ${HS_VST3})

    juce_add_console_app(hs_editor_test)
    target_sources(hs_editor_test PRIVATE Tests/PluginTests/EditorTest.cpp
        Source/Plugin/Parameters.cpp Source/Plugin/PluginProcessor.cpp Source/Presets/PresetManager.cpp
        Source/GUI/PluginEditor.cpp Source/GUI/PresetBrowser.cpp Source/GUI/StepGrid.cpp)
    target_compile_definitions(hs_editor_test PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(hs_editor_test PRIVATE hs_dsp juce::juce_audio_utils)
    add_test(NAME editor COMMAND hs_editor_test)
endif()
