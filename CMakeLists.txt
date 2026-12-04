cmake_minimum_required(VERSION 3.22)
project(OSCIRA VERSION 0.8.2 LANGUAGES C CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Oscira requires a Windows x64 toolchain.")
endif()
if(MSVC AND NOT CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "Select the x64 compiler with -A x64.")
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 29396c22c93392d6738e021b83196283d6e4d850
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(STRATUM
    COMPANY_NAME Oscira
    BUNDLE_ID com.oscira.precision.experimental
    PLUGIN_MANUFACTURER_CODE Strm
    PLUGIN_CODE Pr01
    PRODUCT_NAME "OSCIRA Precision"
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD FALSE
)

juce_add_binary_data(StratumFonts HEADER_NAME StratumFonts.h NAMESPACE StratumFonts SOURCES
    Assets/Fonts/Inter-Regular.otf
    Assets/Fonts/Inter-SemiBold.otf
    Assets/Fonts/IBMPlexMono-Regular.ttf
    Assets/Brand/Oscira-Phase-Cut.svg
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Foundations.xml"
)
add_custom_command(TARGET STRATUM_VST3 POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:STRATUM_VST3>/../Resources/FontLicences"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Fonts/Inter-OFL.txt"
        "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Fonts/IBM-Plex-Mono-OFL.txt"
        "$<TARGET_FILE_DIR:STRATUM_VST3>/../Resources/FontLicences"
    VERBATIM
)

target_sources(STRATUM PRIVATE
    Source/PatchState.cpp
    Source/PresetBrowser.cpp
    Source/SynthesisPanel.cpp
    Source/AnalysisCapture.cpp
    Source/FinalMeter.cpp
    Source/OutputAnalysis.cpp
    Source/AnalysisPanel.cpp
    Source/PluginProcessor.cpp
    Source/SynthVoice.cpp
    Source/VoiceLayers.cpp
    Source/Envelope.cpp
    Source/Effects.cpp
    Source/EffectsTime.cpp
    Source/EffectsPanel.cpp
    Source/ParametricEq.cpp
    Source/EqPanel.cpp
    Source/Lfo.cpp
    Source/ModulationTelemetry.cpp
    Source/Modulation.cpp
    Source/ModulationPanel.cpp
    Source/VoiceFilter.cpp
    Source/Oscillator.cpp
    Source/ExpandedWave.cpp
    Source/Parameters.cpp
    Source/PluginEditor.cpp
)
target_compile_features(STRATUM PRIVATE cxx_std_17)
target_compile_definitions(STRATUM PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)
target_link_libraries(STRATUM PRIVATE
    StratumFonts
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)


include(CTest)
if(BUILD_TESTING)
    add_executable(STRATUM_EngineTests Tests/EngineTests.cpp Tests/VoiceTests.cpp Tests/ModulationTests.cpp Tests/EffectsTests.cpp Tests/EditorTests.cpp Tests/AnalysisTests.cpp Tests/AnalysisPrototype.cpp Tests/LiveEditorTests.cpp Tests/TelemetryTests.cpp Tests/AdvancedMonitorTests.cpp Tests/NativeMonitorSelection.cpp Tests/ExpandedWaveTests.cpp Tests/VoiceLayerTests.cpp Tests/DistortionQualificationTests.cpp Tests/PrecisionTests.cpp Tests/EqTests.cpp Tests/FoundationsTests.cpp)
    target_compile_features(STRATUM_EngineTests PRIVATE cxx_std_17)
    target_include_directories(STRATUM_EngineTests PRIVATE Source $<TARGET_PROPERTY:STRATUM,INCLUDE_DIRECTORIES>)
    target_compile_definitions(STRATUM_EngineTests PRIVATE $<TARGET_PROPERTY:STRATUM,COMPILE_DEFINITIONS>)
    target_link_libraries(STRATUM_EngineTests PRIVATE STRATUM StratumFonts juce::juce_recommended_warning_flags)
    target_include_directories(STRATUM_EngineTests SYSTEM PRIVATE
        "${juce_SOURCE_DIR}/modules/juce_audio_processors_headless/format_types/VST3_SDK")
    add_dependencies(STRATUM_EngineTests STRATUM_VST3)
    add_test(NAME STRATUM.Engine COMMAND STRATUM_EngineTests $<TARGET_FILE:STRATUM_VST3>)
endif()
