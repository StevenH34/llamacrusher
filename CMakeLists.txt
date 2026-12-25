cmake_minimum_required(VERSION 3.22)

# macOS: Apple Silicon only; Intel Macs and hosts running under Rosetta are not supported.
# A plain variable (not a cache entry) so older build folders configured for universal builds
# switch to arm64 too. Must be set before project(). Has no effect on other platforms.
if(CMAKE_HOST_APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64")
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(LLAMA_CRUSHER VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# No fused multiply-add: keeps the DSP bit-comparable with the reference renders of the original.
# (MSVC doesn't contract across statements by default and has no such flag.)
if(NOT MSVC)
    add_compile_options(-ffp-contract=off)
endif()

# Product identity, defined once here.
set(LLAMA_PRODUCT_NAME      "LlamaCrusher")
set(LLAMA_COMPANY_NAME      "StevenH34")
set(LLAMA_BUNDLE_ID         "io.github.stevenh34.llamacrusher")
set(LLAMA_MANUFACTURER_CODE "Llma")
set(LLAMA_PLUGIN_CODE       "Llcr")

option(LLAMA_COPY_AFTER_BUILD "Install plug-ins into ~/Library/Audio/Plug-Ins after building" ON)

set(LLAMA_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../JUCE" CACHE PATH "Path to the JUCE checkout")
add_subdirectory("${LLAMA_JUCE_DIR}" JUCE)

juce_add_plugin(LlamaCrusher
    PRODUCT_NAME             "${LLAMA_PRODUCT_NAME}"
    COMPANY_NAME             "${LLAMA_COMPANY_NAME}"
    BUNDLE_ID                "${LLAMA_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE "${LLAMA_MANUFACTURER_CODE}"
    PLUGIN_CODE              "${LLAMA_PLUGIN_CODE}"
    FORMATS                  AU VST3 Standalone
    IS_SYNTH                 FALSE
    NEEDS_MIDI_INPUT         TRUE
    NEEDS_MIDI_OUTPUT        FALSE
    IS_MIDI_EFFECT           FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD  ${LLAMA_COPY_AFTER_BUILD}
    AU_MAIN_TYPE             kAudioUnitType_MusicEffect
    VST3_CATEGORIES          Fx Distortion
    NEEDS_WEB_BROWSER        FALSE
    NEEDS_CURL               FALSE)

set(LLAMA_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/engine/CrusherEngine.cpp
    Source/params/ParamSpec.cpp
    Source/presets/PresetFile.cpp
    Source/presets/FactoryPresets.cpp
    Source/gui/Knob.cpp)

target_sources(LlamaCrusher PRIVATE ${LLAMA_SOURCES})
target_include_directories(LlamaCrusher PRIVATE Source)

target_compile_definitions(LlamaCrusher
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        LLAMA_VERSION_STRING="${PROJECT_VERSION}")

target_link_libraries(LlamaCrusher
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

#===============================================================================
# Offline engine renderer (plain C++, no JUCE) for A/B and regression renders.
add_executable(LlamaCrusherRender
    tools/render_engine.cpp
    Source/engine/CrusherEngine.cpp
    Source/params/ParamSpec.cpp
    Source/presets/PresetFile.cpp
    Source/presets/FactoryPresets.cpp)

target_include_directories(LlamaCrusherRender PRIVATE Source)
target_link_libraries(LlamaCrusherRender PRIVATE juce::juce_recommended_warning_flags)

#===============================================================================
# Unit tests: a console app that compiles the same sources and runs juce::UnitTest.
option(LLAMA_BUILD_TESTS "Build the unit tests" ON)

if(LLAMA_BUILD_TESTS)
    enable_testing()

    juce_add_console_app(LlamaCrusherTests PRODUCT_NAME "LlamaCrusherTests")

    target_sources(LlamaCrusherTests
        PRIVATE
            ${LLAMA_SOURCES}
            tests/TestMain.cpp
            tests/ParamTests.cpp
            tests/DspTests.cpp
            tests/EngineTests.cpp
            tests/ProcessorTests.cpp
            tests/PresetTests.cpp
            tests/EditorTests.cpp
            tests/MidiTests.cpp
            tests/RobustnessTests.cpp)

    target_include_directories(LlamaCrusherTests PRIVATE Source)

    target_compile_definitions(LlamaCrusherTests
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_UNIT_TESTS=1
            LLAMA_VERSION_STRING="${PROJECT_VERSION}")

    target_link_libraries(LlamaCrusherTests
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)

    add_test(NAME LlamaCrusherTests COMMAND LlamaCrusherTests)

    # Renders the editor to PNG for visual review: LlamaCrusherSnapshot <out.png> [scale] [program]
    juce_add_console_app(LlamaCrusherSnapshot PRODUCT_NAME "LlamaCrusherSnapshot")
    target_sources(LlamaCrusherSnapshot PRIVATE ${LLAMA_SOURCES} tools/snapshot.cpp)
    target_include_directories(LlamaCrusherSnapshot PRIVATE Source)
    target_compile_definitions(LlamaCrusherSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
                               LLAMA_VERSION_STRING="${PROJECT_VERSION}")
    target_link_libraries(LlamaCrusherSnapshot PRIVATE juce::juce_audio_utils juce::juce_dsp
                          juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
