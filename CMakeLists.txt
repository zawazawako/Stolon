cmake_minimum_required(VERSION 3.22)

project(VoxChord VERSION 0.7.4)

# Link the MSVC C/C++ runtime statically (/MT, /MTd), so Stolon.exe and
# Stolon.vst3 run on PCs without the Visual C++ Redistributable. Set before any
# target (JUCE included) is created. Verified in 0.6.11 with a separate build:
# same tests, byte-identical audio, both validators pass (TESTLOG 1d4884b).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# 日本語コメントのため、MSVC でソースを UTF-8 として読む
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_subdirectory(../JUCE JUCE)

# GUI dependencies, cloned as siblings of this project (see README.md).
# add_subdirectory (rather than a bare juce_add_module) is what each repo
# documents: it registers the JUCE module *and* sets its own compile
# definitions, e.g. MELATONIN_BLUR_USE_DIRECT2D on Windows.
add_subdirectory(../melatonin_blur melatonin_blur)
add_subdirectory(../melatonin_inspector melatonin_inspector)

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
        Source/MidiVoiceState.cpp
        Source/MidiVoiceState.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PsolaShifter.cpp
        Source/PsolaShifter.h
        Source/SimpleChoirEngine.cpp
        Source/SimpleChoirDiagnostics.cpp
        Source/SimpleChoirEngine.h
        Source/VoxChordDebugPluginName.h
        Source/VoxChordParameters.cpp
        Source/VoxChordParameters.h
        Source/YinDifference.cpp
        Source/FftHelpers.h
        Source/YinDifference.h
        Source/WhitenedPeriodicity.cpp
        Source/WhitenedPeriodicity.h
        # Shared UI layer: theme, LookAndFeel and reusable parameter controls,
        # kept product-independent so sibling plugins can adopt it as-is.
        Source/UI/Theme/UiColours.h
        Source/UI/Theme/UiMetrics.h
        Source/UI/Theme/UiTypography.h
        Source/UI/LookAndFeel/ElectronicaLookAndFeel.cpp
        Source/UI/LookAndFeel/ElectronicaLookAndFeel.h
        Source/UI/Components/LevelMeter.cpp
        Source/UI/Components/LevelMeter.h
        Source/UI/Components/MiniKeyboard.cpp
        Source/UI/Components/MiniKeyboard.h
        Source/UI/Components/OrganicBackdrop.cpp
        Source/UI/Components/OrganicBackdrop.h
        Source/UI/Components/ParameterComboBox.h
        Source/UI/Components/ParameterKnob.cpp
        Source/UI/Components/ParameterKnob.h
        Source/UI/Components/ParameterSlider.cpp
        Source/UI/Components/ParameterSlider.h
        Source/UI/Components/ParameterToggle.h
        Source/UI/Components/ParameterValueLabel.cpp
        Source/UI/Components/ParameterValueLabel.h
        Source/UI/Components/SectionPanel.h
        # Stolon-specific UI.
        Source/UI/Stolon/StolonGlyph.cpp
        Source/UI/Stolon/StolonGlyph.h
        Source/UI/Stolon/StolonLayout.h)

target_compile_definitions(VoxChord
    PUBLIC
        JUCE_ASIO=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        $<$<CONFIG:Debug>:VoxChord_DEBUG_PLUGIN_NAME=1>
        $<$<CONFIG:Debug>:VoxChord_ENABLE_INSPECTOR=1>)

# Lead Tune A/B builds for listening (2026-12-06, TESTLOG). Empty (the default) builds the
# plugin as released. A: note hysteresis 20 cents (the plugin default since 0.7.3, so A now
# equals a normal build). B: the same plus the fast lead pitch.
# Use one build folder per variant, e.g. cmake -B build-ab-A -DSTOLON_LEAD_TUNE_VARIANT=A.
set(STOLON_LEAD_TUNE_VARIANT "" CACHE STRING "Lead Tune A/B listening build: empty, A or B")
if(STOLON_LEAD_TUNE_VARIANT STREQUAL "A")
    target_compile_definitions(VoxChord PUBLIC STOLON_LEAD_NOTE_HYSTERESIS_DEFAULT=20.0f)
elseif(STOLON_LEAD_TUNE_VARIANT STREQUAL "B")
    target_compile_definitions(VoxChord PUBLIC STOLON_LEAD_NOTE_HYSTERESIS_DEFAULT=20.0f
                                               STOLON_LEAD_FAST_PITCH_CENTRE_MS_DEFAULT=15.0f)
elseif(NOT STOLON_LEAD_TUNE_VARIANT STREQUAL "")
    message(FATAL_ERROR "STOLON_LEAD_TUNE_VARIANT must be empty, A or B")
endif()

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

target_link_libraries(VoxChord
    PRIVATE
        juce::juce_audio_utils
        # FFT for the selectable fft YIN difference kernel (Source/YinDifference.cpp).
        juce::juce_dsp
        melatonin_blur
        # Inspector is a development tool: Debug builds only.
        $<$<CONFIG:Debug>:melatonin_inspector>
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Offline D1 diagnostics harness (tooling only, no DSP/plugin impact).
# Drives SimpleChoirEngine::render() headlessly to print low-pitch diagnostics
# for a sine input + descending MIDI notes (see directions/0703_1.md exp #2).
# ---------------------------------------------------------------------------
juce_add_console_app(VoxChordOfflineTest
    PRODUCT_NAME "VoxChordOfflineTest")

target_sources(VoxChordOfflineTest
    PRIVATE
        tests/OfflineDiagnosticsMain.cpp
        Source/PsolaShifter.cpp
        Source/SimpleChoirEngine.cpp
        Source/SimpleChoirDiagnostics.cpp
        Source/MidiVoiceState.cpp
        Source/YinDifference.cpp
        Source/WhitenedPeriodicity.cpp)

target_compile_definitions(VoxChordOfflineTest
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1)

target_link_libraries(VoxChordOfflineTest
    PRIVATE
        juce::juce_audio_basics
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# D3 experiment (branch exp/d3-psola): windowed shifter vs TD-PSOLA offline A/B
# comparison harness (tooling only, no DSP/plugin impact).
# ---------------------------------------------------------------------------
juce_add_console_app(VoxChordShifterCompare
    PRODUCT_NAME "VoxChordShifterCompare")

target_sources(VoxChordShifterCompare
    PRIVATE
        tests/ShifterComparisonMain.cpp
        Source/PsolaShifter.cpp
        Source/SimpleChoirEngine.cpp
        Source/SimpleChoirDiagnostics.cpp
        Source/MidiVoiceState.cpp
        Source/YinDifference.cpp
        Source/WhitenedPeriodicity.cpp)

target_compile_definitions(VoxChordShifterCompare
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1)

target_link_libraries(VoxChordShifterCompare
    PRIVATE
        juce::juce_audio_basics
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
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

# Mapping/device/UI implementation is linked only into Standalone (and tests).
target_sources(VoxChord_Standalone PRIVATE Source/StandaloneApp.cpp Source/StandaloneMidi.cpp)
target_compile_definitions(VoxChord_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
juce_add_console_app(VoxChordMidiMappingTests PRODUCT_NAME "VoxChordMidiMappingTests")
target_sources(VoxChordMidiMappingTests PRIVATE tests/MidiMappingTests.cpp Source/StandaloneMidi.cpp)
target_link_libraries(VoxChordMidiMappingTests PRIVATE VoxChord juce::juce_audio_utils)
add_test(NAME midi-mapping COMMAND VoxChordMidiMappingTests)
