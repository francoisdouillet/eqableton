cmake_minimum_required(VERSION 3.22)

# macOS: one "Universal" binary for Apple Silicon (M1-M4) and Intel Macs
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

project(PrismEQ VERSION 1.1.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use a local JUCE checkout if present, otherwise download it
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(PrismEQ
    COMPANY_NAME "Prism Audio"
    PLUGIN_MANUFACTURER_CODE Prsm
    PLUGIN_CODE Peq1
    FORMATS VST3 AU Standalone
    BUNDLE_ID com.prismaudio.prismeq
    AU_MAIN_TYPE kAudioUnitType_Effect
    PRODUCT_NAME "PrismEQ"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx EQ)

# The user guide shown by the "?" button
juce_add_binary_data(PrismEQData SOURCES docs/mode-emploi.md)
set_target_properties(PrismEQData PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

set(PRISMEQ_SOURCES
    Source/PluginProcessor.cpp
    Source/DynamicHelper.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/PresetManager.cpp
    Source/dsp/EQBand.cpp
    Source/dsp/PhaseFIR.cpp
    Source/dsp/EQSketch.cpp
    Source/dsp/SpectrumMatch.cpp
    Source/dsp/SpectralDynamics.cpp
    Source/dsp/Character.cpp
    Source/gui/PrismLookAndFeel.cpp
    Source/dsp/SpectrumAnalyzer.cpp
    Source/gui/EQDisplay.cpp
    Source/gui/EQDisplayTracks.cpp
    Source/gui/InstancePanel.cpp
    Source/gui/BandPanel.cpp
    Source/gui/LevelMeter.cpp
    Source/gui/HelpPanel.cpp
    Source/gui/MatchPanel.cpp)
target_sources(PrismEQ PRIVATE ${PRISMEQ_SOURCES})

target_compile_definitions(PrismEQ PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

if (MSVC)
    target_compile_options(PrismEQ PRIVATE /utf-8)
endif()

target_link_libraries(PrismEQ
    PRIVATE
        PrismEQData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Test bench: a small host that loads the compiled PrismEQ.vst3 and measures it.
option(PRISMEQ_BUILD_TESTS "Build the PrismEQTests acceptance test host" ON)
if (PRISMEQ_BUILD_TESTS)
    juce_add_console_app(PrismEQTests PRODUCT_NAME "PrismEQTests")
    target_sources(PrismEQTests PRIVATE Tests/PluginTests.cpp Source/dsp/SpectrumAnalyzer.cpp Source/PresetManager.cpp Source/dsp/PhaseFIR.cpp Source/dsp/EQSketch.cpp Source/dsp/SpectrumMatch.cpp Source/dsp/SpectralDynamics.cpp Source/dsp/Character.cpp)
    target_compile_definitions(PrismEQTests PRIVATE
        JUCE_PLUGINHOST_VST3=1
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    if (MSVC)
        target_compile_options(PrismEQTests PRIVATE /utf-8)
    endif()
    target_link_libraries(PrismEQTests
        PRIVATE
            juce::juce_audio_processors
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_dependencies(PrismEQTests PrismEQ_VST3)

    # Developer tool: renders the plugin window to a PNG entirely off-screen (no window
    # is ever shown, so it never steals focus). Usage: PrismEQSnapshot out.png [phaseMode]
    juce_add_console_app(PrismEQSnapshot PRODUCT_NAME "PrismEQSnapshot")
    target_sources(PrismEQSnapshot PRIVATE Tests/Snapshot.cpp ${PRISMEQ_SOURCES})
    target_compile_definitions(PrismEQSnapshot PRIVATE
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JucePlugin_Name="PrismEQ")
    if (MSVC)
        target_compile_options(PrismEQSnapshot PRIVATE /utf-8)
    endif()
    target_link_libraries(PrismEQSnapshot
        PRIVATE
            PrismEQData
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags)
endif()
