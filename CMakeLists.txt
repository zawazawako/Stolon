cmake_minimum_required(VERSION 3.22)

project(VoxChord VERSION 0.8.0)

# Link the MSVC C/C++ runtime statically (/MT, /MTd), so Stolon.exe and
# Stolon.vst3 run on PCs without the Visual C++ Redistributable. Set before any
# target (JUCE included) is created. Verified in 0.6.11 with a separate build:
# same tests, byte-identical audio, both validators pass (TESTLOG 1d4884b).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# 日本語コメントのため、MSVC でソースを UTF-8 として読む
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_subdirectory(../JUCE JUCE)

# Component inspector for Debug builds, cloned as a sibling of this project
# (see BUILDING.md). add_subdirectory (rather than a bare juce_add_module) is
# what the repo documents: it registers the JUCE module *and* sets its own
# compile definitions.
add_subdirectory(../melatonin_inspector melatonin_inspector)

# Fonts and the background image, embedded in the binary.
juce_add_binary_data(UiAssets
    NAMESPACE UiAssets
    HEADER_NAME UiAssets.h
    SOURCES
        Source/UI/Assets/IBMPlexSansJP-Light.ttf
        Source/UI/Assets/IBMPlexSansJP-Medium.ttf
        Source/UI/Assets/IBMPlexSansJP-Regular.ttf
        Source/UI/Stolon/Haze.jpg)

juce_add_plugin(VoxChord
    COMPANY_NAME "Halican DSP"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Vxcd
    PLUGIN_CODE VxC1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Stolon")

# This JUCE revision omits Info.txt from the Windows resource dependencies.
# Regenerate version/name resources when CMake updates the plugin metadata.
if(TARGET VoxChord_rc_lib)
    get_target_property(voxchord_generated_sources VoxChord JUCE_GENERATED_SOURCES_DIRECTORY)
    get_target_property(voxchord_info_file VoxChord JUCE_INFO_FILE)
    add_custom_command(OUTPUT "${voxchord_generated_sources}/VoxChord_resources.rc"
        APPEND DEPENDS "${voxchord_info_file}")
endif()

target_sources(VoxChord
    PRIVATE
        Source/LevelMeterState.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/VoxChordDebugPluginName.h
        Source/VoxChordParameters.cpp
        Source/VoxChordParameters.h
        # Audio processing: the engine and the parts the detector and shifters share.
        Source/DSP/ChoirEngine.cpp
        Source/DSP/ChoirEngine.h
        Source/DSP/DspBasics.cpp
        Source/DSP/DspBasics.h
        Source/DSP/MidiVoiceState.cpp
        Source/DSP/MidiVoiceState.h
        Source/DSP/SelfTests.cpp
        # Pitch detection.
        Source/DSP/Detector/FftHelpers.h
        Source/DSP/Detector/PitchDetector.cpp
        Source/DSP/Detector/PitchDetector.h
        Source/DSP/Detector/PitchState.h
        Source/DSP/Detector/WhitenedPeriodicity.cpp
        Source/DSP/Detector/WhitenedPeriodicity.h
        Source/DSP/Detector/YinDifference.cpp
        Source/DSP/Detector/YinDifference.h
        # Pitch shifting for the lead and the harmony.
        Source/DSP/Shifter/HarmonyVoice.cpp
        Source/DSP/Shifter/HarmonyVoice.h
        Source/DSP/Shifter/LeadTuner.cpp
        Source/DSP/Shifter/LeadTuner.h
        Source/DSP/Shifter/PsolaShifter.cpp
        Source/DSP/Shifter/PsolaShifter.h
        Source/DSP/Shifter/WindowShifter.cpp
        Source/DSP/Shifter/WindowShifter.h
        # Shared UI layer: theme, LookAndFeel and reusable parameter controls.
        # These files are byte-identical in Stolon and Spora; change both together.
        Source/UI/Theme/UiColours.h
        Source/UI/Theme/UiMetrics.h
        Source/UI/Theme/UiTypography.cpp
        Source/UI/Theme/UiTypography.h
        Source/UI/LookAndFeel/ElectronicaLookAndFeel.cpp
        Source/UI/LookAndFeel/ElectronicaLookAndFeel.h
        Source/UI/Components/Backdrop.cpp
        Source/UI/Components/Backdrop.h
        Source/UI/Components/ChoiceCells.cpp
        Source/UI/Components/ChoiceCells.h
        Source/UI/Components/Dial.cpp
        Source/UI/Components/Dial.h
        Source/UI/Components/LevelMeters.cpp
        Source/UI/Components/LevelMeters.h
        Source/UI/Components/PanicButton.h
        Source/UI/Components/ParameterComboBox.h
        Source/UI/Components/ParameterKnob.cpp
        Source/UI/Components/ParameterKnob.h
        Source/UI/Components/ParameterSlider.cpp
        Source/UI/Components/ParameterSlider.h
        Source/UI/Components/ParameterToggle.h
        Source/UI/Components/ParameterValueLabel.cpp
        Source/UI/Components/ParameterValueLabel.h
        # Stolon-specific UI.
        Source/UI/Stolon/MiniKeyboard.cpp
        Source/UI/Stolon/MiniKeyboard.h
        Source/UI/Stolon/StolonGlyph.cpp
        Source/UI/Stolon/StolonGlyph.h
        Source/UI/Stolon/StolonLayout.h
        Source/UI/Stolon/StolonPalette.cpp)

# Includes are written relative to Source/, e.g. "DSP/Detector/PitchDetector.h".
target_include_directories(VoxChord PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source)

target_compile_definitions(VoxChord
    PUBLIC
        JUCE_ASIO=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        $<$<CONFIG:Debug>:VoxChord_DEBUG_PLUGIN_NAME=1>
        $<$<CONFIG:Debug>:VoxChord_ENABLE_INSPECTOR=1>)

if(TARGET VoxChord_VST3)
    target_compile_options(VoxChord_VST3
        PRIVATE
            $<$<AND:$<CONFIG:Debug>,$<CXX_COMPILER_ID:MSVC>>:/FI${CMAKE_CURRENT_SOURCE_DIR}/Source/VoxChordDebugPluginName.h>)
endif()

if(TARGET VoxChord_vst3_helper)
    target_compile_options(VoxChord_vst3_helper
        PRIVATE
            $<$<AND:$<CONFIG:Debug>,$<CXX_COMPILER_ID:MSVC>>:/FI${CMAKE_CURRENT_SOURCE_DIR}/Source/VoxChordDebugPluginName.h>)
endif()

# Link-time optimisation for Release. Off only in a separate build folder for the refactoring
# check loop (build, tests, replay), where it made every relink take minutes.
option(STOLON_LTO "Use link-time optimisation in Release" ON)

target_link_libraries(VoxChord
    PRIVATE
        UiAssets
        juce::juce_audio_utils
        # FFT for the selectable fft YIN difference kernel (Source/DSP/Detector/YinDifference.cpp).
        juce::juce_dsp
        # Inspector is a development tool: Debug builds only.
        $<$<CONFIG:Debug>:melatonin_inspector>
    PUBLIC
        juce::juce_recommended_config_flags
        $<$<BOOL:${STOLON_LTO}>:juce::juce_recommended_lto_flags>
        juce::juce_recommended_warning_flags)

# Exercise the actual processor, including MIDI scheduling and buffer routing.
juce_add_console_app(VoxChordProcessorTests PRODUCT_NAME "VoxChordProcessorTests")
target_sources(VoxChordProcessorTests PRIVATE tests/ProcessorRegressionMain.cpp)
target_link_libraries(VoxChordProcessorTests PRIVATE VoxChord juce::juce_audio_utils)
enable_testing()
add_test(NAME processor-regression COMMAND VoxChordProcessorTests)

# Field-report diagnostics: reproduces reported VST3-session conditions offline.
# Observation only, not a pass/fail suite, so it is not registered with CTest.
juce_add_console_app(VoxChordFieldDiagnostics PRODUCT_NAME "VoxChordFieldDiagnostics")
target_sources(VoxChordFieldDiagnostics PRIVATE tests/FieldDiagnosticsMain.cpp)
target_link_libraries(VoxChordFieldDiagnostics PRIVATE VoxChord juce::juce_audio_utils)

# Replay harness: a real or synthetic voice plus interference (noise, tones, a
# backing track, or Stolon's own output fed back) through the VST3 code path.
# Observation only, not a pass/fail suite, so it is not registered with CTest.
# It also times processBlock (optionally paced like an audio callback) for the
# CPU measurement; the platform file holds the Windows timer/priority code.
juce_add_console_app(VoxChordReplay PRODUCT_NAME "VoxChordReplay")
target_sources(VoxChordReplay PRIVATE tests/ReplayHarnessMain.cpp tests/ReplayPlatform.h tests/ReplayPlatformWin.cpp)
target_link_libraries(VoxChordReplay PRIVATE VoxChord juce::juce_audio_utils)
if(WIN32)
    target_link_libraries(VoxChordReplay PRIVATE avrt winmm powrprof)
endif()

# PsolaShifter alone on synthetic vowels: metrics per window right-half factor (H_r sweep)
juce_add_console_app(VoxChordPsolaLab PRODUCT_NAME "VoxChordPsolaLab")
target_sources(VoxChordPsolaLab PRIVATE tests/PsolaLabMain.cpp)
target_link_libraries(VoxChordPsolaLab PRIVATE VoxChord juce::juce_audio_utils)

# Mapping/device/UI implementation is linked only into Standalone (and tests).
target_sources(VoxChord_Standalone PRIVATE
    Source/Standalone/StandaloneApp.cpp
    Source/Standalone/StandaloneMidi.cpp
    Source/Standalone/MidiMappingPanel.cpp)
target_compile_definitions(VoxChord_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
juce_add_console_app(VoxChordMidiMappingTests PRODUCT_NAME "VoxChordMidiMappingTests")
# The tests build a real MidiMappingPanel, so they compile its source as well.
target_sources(VoxChordMidiMappingTests PRIVATE
    tests/MidiMappingTests.cpp
    Source/Standalone/StandaloneMidi.cpp
    Source/Standalone/MidiMappingPanel.cpp)
target_link_libraries(VoxChordMidiMappingTests PRIVATE VoxChord juce::juce_audio_utils)
add_test(NAME midi-mapping COMMAND VoxChordMidiMappingTests)
