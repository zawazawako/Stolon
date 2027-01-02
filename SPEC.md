# VoxChord Source Specification

Last updated: 2027-01-02
Project version: 0.8.0
Status: 0.8.0 beta (second public beta), Electronica UI system

This document describes the current VoxChord 0.8.0 implementation. Public branding is Stolon; internal target, settings directory and plugin/parameter IDs retain VoxChord compatibility.

Documentation split:

- `README.md`: What users need to install and play Stolon.
- `BUILDING.md`: Dependencies, build, tests and the replay harness.
- `SPEC.md`: Developer-facing implementation details.
- `TESTLOG.md`: Version-by-version changes, self-test results, and user verification history (latest entries; older ones are in `TESTLOG-archive/`).

## Current Baseline

- VoxChord 0.2.0 was the first beta baseline; 0.7.0 is the first public beta and 0.8.0 the second.
- Target formats are VST3 and Standalone on Windows 11 via JUCE and CMake.
- The plugin is a low-latency, MIDI-controlled digital choir effect for monophonic vocal input.
- VST3 and Standalone share the same `AudioProcessor` implementation.
- Release builds identify as `Stolon`; Debug VST3 metadata identifies as `Stolon_dbg` to distinguish host scans.
- Hosts show the developer (vendor) as `Halican DSP` (`COMPANY_NAME`, also the binaries' CompanyName). It is display text only: hosts identify the plugin by the manufacturer code `Vxcd` and plugin code `VxC1`, so a vendor change does not affect saved projects.
- Plugin IDs, manufacturer IDs, APVTS parameter IDs, and current DSP behavior are treated as stable for this beta baseline.

## Build Configuration

- CMake project version: `0.8.0`
- Main target: `VoxChord`
- Replay tooling target (no plugin/DSP impact, not registered with CTest): `VoxChordReplay` (console app; sources `tests/ReplayHarnessMain.cpp` + `tests/ReplayPlatformWin.cpp`, links `VoxChord` + `juce::juce_audio_utils`, and `avrt`/`winmm`/`powrprof` on Windows).
  - Feeds a WAV or synthetic voice, plus optional noise, tones, a synthetic band, a background WAV or closed-loop bleed of its own output, through `processBlock` on the VST3 code path (ch0, mono input on L and R).
  - MIDI comes from a `.mid` file or a held chord.
  - Writes output and input WAVs, a per-block pitch-state CSV and `summary.csv` with instability metrics.
  - `--matrix` runs the standard condition set.
  - CPU measurement: `--timing` times each `processBlock` call and classifies the block by what the pitch detector did (YIN ran / frame below the -45 dBFS gate / no analysis). `--pace realtime` sleeps to each block deadline at audio-thread priority (MMCSS "Pro Audio") so CPU clock scaling is included. `--cpu-matrix` runs 13 timing-only conditions. Timing does not change the audio or the trace.
  - `--yin-kernel <reference|simd|fft>` selects the pitch detector's difference kernel for the run; `--bench-yin` times the three kernels on one frame.
  - `--compare <dirA> <dirB>` compares two output folders (trace CSVs and WAVs, byte-identical or not, decision mismatches, pitch and output differences).
- Plugin formats: `VST3`, `Standalone`
- JUCE path: `../JUCE`
- Linked JUCE modules: `juce::juce_audio_utils`, and `juce::juce_dsp` for the FFT of the `fft` YIN kernel.
- MIDI input: enabled via `NEEDS_MIDI_INPUT TRUE`
- MIDI output: disabled
- One compatibility program is advertised with the non-empty name `Default`; no preset browser is implemented.
- VST3 replacement: `JUCE_VST3_CAN_REPLACE_VST2=0`
- ASIO support: `JUCE_ASIO=1`
- Windows resource generation explicitly depends on JUCE Info.txt so incremental builds refresh the product name and file version.
- Web browser and curl: disabled
- Reported processing latency: `0 samples`
- MSVC runtime: linked statically (`CMAKE_MSVC_RUNTIME_LIBRARY = MultiThreaded$<$<CONFIG:Debug>:Debug>`, since 0.6.12).
  - The binaries import only Windows system DLLs, including the UCRT `api-ms-win-crt-*` set.
  - They need no Visual C++ Redistributable.

## Source File Structure

- `Source/`: the plugin entry points (processor, editor, parameters) and the level meter state they share.
- `Source/DSP/`: all audio processing. `ChoirEngine` at the top runs the parts below; `DspBasics` and `MidiVoiceState` are shared by them.
- `Source/DSP/Detector/`: pitch detection (`PitchDetector` and its YIN kernels, whitening and FFT helpers, `PitchState`).
- `Source/DSP/Shifter/`: pitch shifting for the lead (`LeadTuner`, `WindowShifter`) and the harmony (`HarmonyVoice`, `PsolaShifter`).
- `Source/Standalone/`: Standalone-only app, MIDI mapping and its panel.
- `Source/UI/`: theme, LookAndFeel, reusable controls and Stolon-specific UI.
- Includes are written relative to `Source/` (CMake adds it to the include path), e.g. `"DSP/Detector/PitchDetector.h"`.

`Source/LevelMeterState.h`

- Stores input and output peak/clip state with atomics.
- Audio thread publishes block peaks with `publish()`.
- GUI thread reads snapshots through getters.
- Clip threshold is `0.999f`.

`Source/DSP/MidiVoiceState.h`, `Source/DSP/MidiVoiceState.cpp`

- Owns MIDI note allocation and active-note snapshots.
- Maximum active voices: `8`.
- Active note snapshot uses fixed-size storage and `-1` for inactive slots.
- Note On updates an existing matching note, otherwise uses an empty slot, otherwise steals a voice.
- Voice stealing favors the active voice whose current MIDI note is nearest to the incoming note; oldest age is used as a tie breaker.
- Note Off releases matching voices; when `voiceLimit == 1` and slot 0 becomes inactive, the most recently held MIDI note (if any, tracked in a fixed-size 32-note history) is restored to slot 0 (last-note priority).
- All Notes Off, All Sound Off, Reset All Controllers, and Panic reset active voices and clear the held-note history.
- `enforceVoiceLimit()` releases slots above the current Voice Count parameter.

`Source/PluginProcessor.h`, `Source/PluginProcessor.cpp`

- Implements `VoxChordAudioProcessor`.
- Owns APVTS, MIDI state, choir DSP, dry/wet buffers, pitch/debug snapshots, and level meters.
- Accepts MIDI, does not produce MIDI, and is not a MIDI effect.
- Handles Panic through an atomic request consumed at the start of `processBlock()`. Panic calls `reset()` (since 0.7.4): held notes, DSP history (detector, tracker, shifters, Lead Tune state), scratch buffers, meters and GUI snapshots are cleared without freeing buffers. Diagnostic counters are kept.
- Selects mono vocal input, applies input gain, renders wet harmony and optional tuned lead, mixes dry/wet, applies output gain, then publishes meters.
- VST3 uses channel 0/L as the vocal input; only Standalone uses (and shows) the `inputSource` selector. `usesInputSourceSelection()` (true only for `wrapperType_Standalone`) is the single predicate both the DSP and the editor use.
- Diagnostics are for development only. The processor publishes them for the Debug UI and the test tools: `getPitchState()` returns the engine's `PitchState` copied once per callback under a `SpinLock` (the audio thread only try-locks and skips the copy when the UI is reading), and `getMidiDiagnostics()` returns atomic MIDI counters. No processing reads them. Panic and host `reset()` do not clear diagnostic counters.
- Debug startup self tests are disabled by default. They can be re-enabled in code for pitch detector or pitch shifter diagnostics.

`Source/UI/Theme/UiColours.h`, `UiTypography.h`, `UiMetrics.h`

- Shared, product-independent theme in namespace `electronica`.
- `Palette` holds every colour role; `makePalette()` builds it from the product's accent colours, and `palette()`, defined once per product (`StolonPalette.cpp`), returns it. The accessor is deliberately not named `colours()`, which would be hidden by `juce::LookAndFeel::colours` inside a LookAndFeel subclass.
- `type::` provides the embedded IBM Plex Sans JP weights, `type::draw()` (text placed by its baseline) and `type::widthOf()`; `Metrics` holds the sizes both products share. Window and band sizes are product-specific and live in `StolonLayout`, not here.

`Source/UI/LookAndFeel/ElectronicaLookAndFeel.h/.cpp`

- Draws what JUCE's own components need: combo box, buttons, popup menu, alert, scroll bar, title bar and keyboard focus frame. The Standalone installs it as the application default, so its dialogs match.
- Square corners, 1 px lines, one accent that only marks value or state. No bevel, shadow or glow.

`Source/UI/Components/`

- `ParameterValueLabel`: editable readout bound to one APVTS parameter; owns dB/percent/integer formatting, parsing and the host gesture.
- `ParameterKnob`, `ParameterSlider`, `ParameterComboBox`, `ParameterToggle`: caption + control + readout units that own their attachment. On state is carried by fill *and* dot, so it survives a low-contrast display.
- `ChoiceCells`: one-click selection among a few values, bound to a parameter. Arrow keys move the selection.
- `Dial`: the knob drawing.
- `LevelMeters`: input and output meters with a common scale, peak hold and Clip; ballistics on the GUI timer, repaints only when the drawn state changes.
- `PanicButton`.
- `Backdrop`: the haze image with the lines and titles that do not move, rendered once per size and scale. Not a Component.

`Source/UI/Stolon/StolonPalette.cpp`, `StolonGlyph.h/.cpp`, `StolonLayout.h`, `MiniKeyboard.h/.cpp`

- `StolonGlyph`: the product mark - one voice entering from the left and separating into four phase-shifted lines. Drawn into the background image. Not animated.
- `MiniKeyboard`: display-only keyboard; repaints only when the held-note set changes.
- `StolonLayout`: the window size and every band, column and box width the editor positions, in one place.

`Source/PluginEditor.h`, `Source/PluginEditor.cpp`

- Implements the live-oriented single-window GUI. It only decides where controls sit and how they are fed from the processor; how they look belongs to the shared UI layer.
- Main areas: Header, Harmony, MIDI and the meters, separated by 1 px lines on one background.
- Header contains logo/version, Input, Source (Standalone only), Output, Auto Tune, Mono Out and Panic.
- Harmony contains Mode (`Single` / `Poly`), Glide and Character as cells, and Character Amount, Spread and Dry/Wet as knobs. `Mode` maps to `voiceCount` (`Single` = `1`, `Poly` = `8`; values `2-8` from saved projects display as `Poly` without writing back).
- MIDI area shows active notes, a display-only mini keyboard, and current MIDI delivery counters in Debug builds.
- The meters show input and stereo output; with Mono Out on, one output meter.
- GUI refresh timer runs at `30 Hz`.

`Source/DSP/ChoirEngine.h`, `Source/DSP/ChoirEngine.cpp`

- `ChoirEngine` renders one block: it runs the pitch detector, the Lead Tune and the harmony voices, mixes the voices into the stereo wet output and publishes the block's diagnostics to `PitchState`.
- Per block it decides each voice's pan from Spread (active voices spaced evenly left to right) and the ratio-smoothing speed from Glide.
- `EngineTestSettings` (with `DetectorSettings` inside) holds every test-only setting. The processor passes it to `prepare()`; the plugin always uses the defaults. See Pitch Detector for the settings themselves.

`Source/DSP/Detector/PitchDetector.h`, `Source/DSP/Detector/PitchDetector.cpp`, `Source/DSP/Detector/PitchState.h`

- `PitchDetector`: YIN per analysis frame, harmonic correction and the tracker, summarised in `PitchState` (see Pitch Detector).
- `PitchState` also carries the engine's per-block diagnostics for the UI and the tests.

`Source/DSP/Shifter/HarmonyVoice.h`, `Source/DSP/Shifter/HarmonyVoice.cpp`

- One harmony voice per MIDI slot: TD-PSOLA shifter, tracking highpass, envelope, pan gains and Character. The engine processes the voices one at a time through a two-channel scratch buffer.
- Character processing uses per-voice lightweight biquad EQ, soft saturation, and per-slot detune offsets; mode identities (0.3.8): **Warm** = dark/thick (high shelf 3.5 kHz -9 dB, low-mid 300 Hz +4.5 dB, stronger saturation, light slot detune x0.4), **Bright** = hard/airy (high shelf 6 kHz +7 dB, presence 3.2 kHz +4.5 dB, low cut 280 Hz -4 dB, no detune), **Vowel** = moving-mouth choir (per-slot formant peaks, gain x2.2, Q 2.5, centers swept +/-18% by slow per-slot LFOs 0.08-0.22 Hz, full slot detune), **Digital** = robotic/lo-fi (sample-hold decimator up to 10 samples, hard saturation, high shelf 4.5 kHz +6 dB, presence 2.4 kHz +3 dB, zero detune).

`Source/DSP/Shifter/LeadTuner.h`, `Source/DSP/Shifter/LeadTuner.cpp`, `Source/DSP/Shifter/WindowShifter.h`, `Source/DSP/Shifter/WindowShifter.cpp`

- `LeadTuner`: the tuned lead (see the `leadTuneEnabled` parameter). It owns the note hysteresis, the lead envelope and a `WindowShifter`.
- `WindowShifter`: the input-synced window shifter, a mono delay line read by two crossfaded windows.

`Source/DSP/DspBasics.h`, `Source/DSP/DspBasics.cpp`

- Small shared DSP types: `Biquad` (float, transposed direct form II) with RBJ peaking, high-shelf and high-pass setters, `Envelope` (one-pole attack/release), the one-pole coefficient and log-frequency smoothing.

`Source/DSP/SelfTests.cpp`

- Offline self tests of `PitchDetector` and `WindowShifter` and their spectral-analysis helpers. Run only from the Debug startup switch, never during realtime processing.


`Source/DSP/Detector/YinDifference.h`, `Source/DSP/Detector/YinDifference.cpp`

- YIN difference-function kernels used by the pitch detector: `reference` (scalar), `simd` (SSE2) and `fft` (JUCE `dsp::FFT`, default). See Pitch Detector.
- The kernel is chosen by the test setting `DetectorSettings::yinKernel`, which the detector reads in `prepare()`. Plugin code never changes it; test tools set it through `EngineTestSettings` before preparing a processor.

`Source/DSP/Detector/WhitenedPeriodicity.h`, `Source/DSP/Detector/WhitenedPeriodicity.cpp`

- Whitened d' for the detector's frame log, used only when the test setting `DetectorSettings::whitening` is on (see Pitch Detector). Allocates in `prepare()`; `compute()` does not allocate or lock. The plugin never turns it on.

`Source/VoxChordParameters.h`, `Source/VoxChordParameters.cpp`

- Defines the APVTS parameter layout.
- Parameter IDs are compatibility-sensitive and should not be renamed without an explicit migration plan.
- Current parameter IDs: `voiceCount`, `tune`, `glide`, `character`, `characterMode`, `spread`, `dryWet`, `outputLevel`, `inputGainDb`, `inputSource`, `leadTuneEnabled`, `monoOutputEnabled`, `psolaEnabled`.

`Source/VoxChordDebugPluginName.h`

- Debug-only helper for VST3 wrapper and manifest-helper compilation.
- Undefines JUCE's default `JucePlugin_Name` and `JucePlugin_Desc` macros and redefines them as `Stolon_dbg`.
- Keeps Release metadata as `Stolon` while allowing Debug VST3 builds to appear separately in hosts.

## Audio Processor Flow

Input/output:

- Audio input: mono or stereo layouts are allowed.
- Audio output: stereo is primary; mono and stereo output layouts are allowed.
- MIDI input is required.
- MIDI output is disabled.
- Standalone input source choices: Auto, Input 1, Input 2, Mix 1+2.
- VST3 ignores `inputSource`, does not show it, and uses ch0/L from the host-provided audio input. Choosing the physical input is the host's job: a host track set to the microphone's mono input delivers the voice on ch0 (Ableton Live copies a mono input to both L and R).

Per-block flow:

1. Apply pending Panic request (a full `reset()`).
2. Split processing at supported MIDI event sample positions and at scratch-buffer capacity. Apply each MIDI event after rendering the preceding samples; events at the block end affect subsequent audio.
3. Select mono vocal input for the current processing interval.
4. Apply smoothed Input Gain and replace non-finite input samples with zero before they reach DSP history.
5. Copy the selected input into the mono dry buffer. The dry and tuned-lead buffers are one channel; the wet buffer is stereo, because each voice is panned. The detector, Lead Tune and the harmony voices read the dry buffer directly.
6. Render wet choir and optional tuned lead with `ChoirEngine`.
7. Retain the last interval pitch/debug state; publish it once at callback end.
8. Mix dry/wet. The dry side is always the Lead Tune output buffer: it is the dry input itself while Lead Tune is off, and the Lead Tune envelope fades between them.
9. Apply smoothed Output gain.
10. Apply Mono Out if enabled.
11. Publish input peak accumulated across intervals and output peaks across the full host block.

Buffer and lifecycle handling:

- Supported host sample rates: 8 kHz to 768 kHz. Detector and shifter constants are tuned and checked at 44.1 to 192 kHz; 8 to 44.1 kHz runs (the detector checks pass at 8, 11.025, 16, 22.05 and 32 kHz) but is not tuned. `prepareToPlay` with a rate outside the range, or NaN, asserts in Debug and leaves the processor in the released state: no buffers, silent output. Inside the DSP the rate is used as given, without further clamps.
- Scratch buffers are allocated only in `prepareToPlay`; a zero block-size hint provisions one sample.
- `processAudioRange` uses non-owning mono/stereo `AudioBuffer` views of the actual interval length. Oversized callbacks are processed in capacity-sized chunks; short callbacks do not advance DSP through unused capacity.
- Zero-sample callbacks can apply MIDI/Panic but do not advance audio history or smoothers.
- MIDI handling accepts validated three-byte Note On/Off and CC 120/121/123 messages. SysEx and unrelated events are skipped before constructing an owning `MidiMessage`, avoiding heap operations in the callback.
- Host `reset()` clears voices, DSP history, meters and GUI snapshots without freeing buffers; `releaseResources()` additionally releases processor scratch buffers.
- Pitch-detector timeout/confirmation counters saturate at their decision thresholds. MIDI allocation ages use unsigned 64-bit counters.
- MIDI note allocation is channel-agnostic and notes release through their envelopes. Panic does not wait for the envelopes: it resets the engine (since 0.7.4).

Smoothing:

- Input Gain: approximately `20 ms`.
- Dry/Wet: approximately `20 ms`.
- Output: approximately `20 ms`.
- Lead Tune on/off: no processor smoother. The Lead Tune envelope fades the tuned lead in (attack about `6 ms`) and out (release about `10 ms`).
- Mono Out switching: approximately `12 ms`.

## Parameters

`voiceCount`

- Type: integer
- Range: `1-8`
- Default: `8` (`MidiVoiceState::maxVoices`)
- Controls active MIDI voice slot limit. Shown on screen as `Mode` (`Single` = `1`, `Poly` = `8`; saved values `2-8` display as `Poly` without overwriting).

`tune`

- Type: float percent
- Range: `0.0-1.0`
- Default: `1.00` (instant hard-tune snap)
- Retune Speed (display name `Retune`): sets the Lead Tune ratio snap time — 90% settle from ~200 ms (0%) to ~1 ms (100%), `settleMs = 1 + 199*(1 - tune)^2`. Independent of Glide.
- The parameter ID stays `tune`; only the display name changed.
- Intentionally has no on-screen knob (one-screen UI principle). The default is the intended live behaviour; the value remains host-automatable for anyone who wants a gentler correction.
- The practical retune-to-a-new-note time is floored by the pitch detector's own latency (~27 ms at the current YIN frame), so tune values above ~0.6 mainly affect the smoothing character rather than the total settle time.

`glide`

- Type: float percent
- Range: `0.0-1.0`
- Default: `0.15`
- Exposed in the GUI as three cells (`None` 0.0, `Weak` 0.15, `Strong` 0.50). The parameter itself stays continuous, so automation may set any value; the cells show the nearest one.
- Controls MIDI target pitch glide.

`character`

- Type: float percent
- Range: `0.0-1.0`
- Default: `0.0`
- GUI label: `Character Amount`
- Amount `0%` is clean-equivalent.
- Amount `100%` applies the selected Character Type at full strength.
- Scales Character pitch detune, gain variation, delay offset, and tone shaping.

`characterMode`

- Type: choice
- GUI choices: `Warm`, `Bright`, `Vowel`, `Digital`
- GUI indexes: `0=Warm`, `1=Bright`, `2=Vowel`, `3=Digital`
- DSP internal modes: `1=Warm`, `2=Bright`, `3=Vowel`, `4=Digital`
- Conversion function: `voxchord::characterModeGuiIndexToInternalMode()`
- Default: `Warm`

`spread`

- Type: float percent
- Range: `0.0-1.0`
- Default: `0.55`
- Controls stereo pan spread across active wet voices.

`dryWet`

- Type: float percent
- Range: `0.0-1.0`
- Default: `0.50`
- Mixes dry input or tuned lead with wet choir output.

`outputLevel`

- Type: float dB
- Range: `-24.0-6.0 dB`
- Default: `-3.0 dB`
- Smoothed final output gain.

`inputGainDb`

- Type: float dB
- Range: `-24.0-24.0 dB`
- Default: `0.0 dB`
- Smoothed input gain after input source selection.
- Affects pitch detection, harmony input, dry path, and input meter consistently.

`inputSource`

- Type: choice
- Choices: `Auto`, `Input 1`, `Input 2`, `Mix 1+2`
- Default: `Auto`
- Not automatable (`withAutomatable (false)`).
- Used by Standalone input selection.
- Ignored by VST3 DSP routing and not shown in the VST3 editor.

`leadTuneEnabled`

- Type: bool
- GUI label: `Auto Tune`
- Default: `false`
- Replaces the dry side with a chromatically tuned lead when enabled.
- Target note: the semitone (A440, chromatic) nearest the Lead Tune pitch, with note hysteresis of `20 cents` (since 0.7.3). The lead keeps its current semitone until the pitch is more than `70 cents` (50 + 20) from it, so a voice hovering near the half-semitone does not flip between two notes. The note is forgotten when the tracker returns to idle and on reset, so each phrase starts at its nearest semitone. Cost by design: while the voice is 50-70 cents from the held note, the output stays on it (TESTLOG 2026-12-06: up to about 180 ms on an off-pitch take).
- The Lead Tune pitch is `tunePitchHz`. A faster re-measured pitch was tried as a test setting and removed (TESTLOG 2026-12-06 blind A/B: not heard as better).

`monoOutputEnabled`

- Type: bool
- GUI label: `Mono Out`
- Default: `false`
- Replaces stereo output with `0.5 * (left + right)` on both channels after Dry/Wet and Output gain.

`psolaEnabled`

- Type: bool
- Name: `High Quality` (no GUI control since 0.6.13)
- Default: `true`
- Ignored since 0.6.13 (`directions/2026-12-01-remove-engine-switch.md`): the harmony always uses the TD-PSOLA bank. The parameter stays registered with its ID, type and default so saved states and sessions load, and is not automatable (`withAutomatable (false)`). Before 0.6.13 it selected between High Quality (PSOLA) and the Classic windowed shifter. The Classic harmony path was removed from the code in the post-beta refactor.

## Engine Modes

Since 0.6.13 the wet harmony always uses the High Quality (PSOLA) bank. There is no engine selector; `psolaEnabled` is ignored (see Parameters). The Classic windowed harmony path has been removed. Pitch detection, MIDI voice management, envelopes, Character tone/gain/pitch offsets and Spread are unchanged. The per-voice Character delay offsets (Vowel and Digital) only ever applied to the Classic path and were removed with it. The tuned **Lead** uses the window shifter (it replaces the dry monitor signal, where the window shifter's lower, pitch-synced latency and snappier retune feel more natural).

- **High Quality / PSOLA** (the only harmony engine since 0.6.13): per-voice TD-PSOLA bank (up to 8 harmony voices), configuration plan B50 (fixed in `Source/DSP/Shifter/PsolaShifter.h`: `minInputF0Hz = 90`, `defaultRightHalfWidthFactor = 0.5`, grain cap 1 period). Wet-path delay is a constant ~23.7 ms @44.1 kHz; the dry path is unaffected and no latency is reported to the host (live-first design; the wet choir layer does not require phase alignment with the dry signal). Pitch ratio clamp is wider (`1/16..8`), so deep downshifts below ratio 0.25 reach pitch instead of clamping. The PSOLA path additionally uses: analysis marks chosen by period correlation (below), a +/-8%-per-block period slew limit, fractional-sample grain placement, per-grain loudness compensation (duty/ratio based, cap +6.8 dB) plus a slow (~250 ms) input-RMS-parity loudness normalization (clamp 0.5..2.8, open loop) that keeps wet RMS within ~1 dB of unison across ratios and vocal timbres, and a per-voice tracking highpass at 0.6 * target f0 (sub-fundamental output is artifact energy by construction).
  - Since 0.6.11 (`directions/2026-11-30-pitch-ratio-clamp.md`), `getPitchRatioForNote` returns the unclamped ratio, and the PSOLA range is applied once.
  - Until 0.6.10 that helper clamped to the Classic range first, so High Quality also stopped two octaves below the voice.
  - Below ratio about 0.67 the PSOLA grains no longer fill the output period: a grain spans 1 input period on the left and 0.5 on the right (1.5 periods, for latency), and the output period is the input period divided by the ratio. Deep downshifts are therefore pulse-like in timbre, while their pitch follows the key.
- **PSOLA analysis marks** (since 0.6.9, `directions/2026-11-30-psola-mark-correlation.md`):
  - Each mark is searched within +/-0.25 period of (previous mark + P).
  - Candidates: the tallest 4 local maxima of a ~700 Hz one-pole lowpassed guide inside that window.
  - The chosen candidate is the one whose preceding period of input (`L = round(P)` samples, raw input, not the guide) has the highest normalised correlation with the period preceding the previous mark.
  - If the tallest candidate is at least 1.25x taller than that one, the tallest is taken instead. Without this, consistency alone kept 7.9% of steady marks on a minor peak for whole notes; with it, 2.4% (near-equal peaks only). 1.5x left 3.6%. Once moved, the tallest peak is also the most consistent, so the choice does not flip back.
  - Without a previous mark or a candidate, or when the best correlation is below 0.5, the strongest guide value in the window is taken: the rule before 0.6.9, which still covers onsets and unvoiced stretches.
  - Only past samples are compared, so a mark becomes final as early as before; latency and content age are unchanged.
  - After `reset()` no marks are placed until the first voiced pitch, while the write position keeps advancing. The first mark is then searched near the newest sample (`writePos - (searchHalfMax + 2)`, or `maxGrainHalfWidth + searchHalfMax + 2` right after start-up), so a long silence does not leave a backlog of marks to finalize at once (0.7.5).
  - Why:
    - With the strongest-peak rule, an open "a" at about E2-F#2 (first formant 700-900 Hz, which the guide barely attenuates) has a second peak of almost equal height about 0.2 period after the glottal peak. The marks hopped between the two, which was audible as distortion.
    - On the 2026-11-30 recordings (106 take x note cells), 14 cells had more than 2% of marks off the prediction by more than 0.1 period; with correlation, none had.
    - Restricting the choice to guide peaks keeps marks anchored to the waveform: a free correlation search drifted by up to 0.15 period within a note.
  - Cost per mark and voice: at most 4 x L x 2 multiply-adds (about 3,900 at 44.1 kHz and 90 Hz).
  - Test setting (not a user parameter): `EngineTestSettings::psolaMarkRule` (`correlation` default, `highestPeak` for comparisons; `VoxChordReplay --psola-marks`), passed to `PsolaShifter::prepare()`.
  - Test setting (not a user parameter): `EngineTestSettings::psolaRightHalfWidthFactor` (window right half / left half, 0.25..1, default 0.5; `VoxChordReplay --psola-right`), passed to `PsolaShifter::prepare()`. The latency follows it (1.0 gives about 29.2 ms). Wider values were not heard as better (TESTLOG 0.7.8).
  - Diagnostics:
    - Each shifter counts its marks, the fallbacks to the strongest-peak rule, and slips (more than 0.1 period from the prediction).
    - Voice slot 0's counts are published in `PitchState` (`psolaMarkCount`, `psolaMarkFallbackCount`, `psolaMarkSlipCount`) and in the harness trace and summary. They count since `prepare()`; `reset()` and Panic keep them.
    - Nothing in the audio path reads them.
- The PSOLA bank runs every block (total CPU cost ~0.7% of one core). Character per-slot delay offsets are not applied on the PSOLA path; all other Character components apply.
- **Voiced/unvoiced split (PSOLA path only)**: unvoiced input (consonants, breath) is not pitch-shifted — the shifters crossfade (~15 ms) to a latency-matched dry copy, so consonants stay natural in the harmony. The gate follows the detector's `voiced` directly (the periodic state and a confirmed pitch, see Pitch Detector); the engine adds no hysteresis of its own. The loudness normalization freezes while unvoiced.

## Standalone MIDI Mapping

The custom application and mapping adapter are compiled only into the Standalone
target; VST3 keeps host MIDI/automation and contains no mapping/device UI code.

| Display name | Stable APVTS ID | Range | Step |
| --- | --- | --- | --- |
| Input Gain | inputGainDb | -24 to +24 dB | 0.1 dB |
| Output | outputLevel | -24 to +6 dB | 0.1 dB |
| Character Amount | character | 0 to 1 | 0.01 |
| Spread | spread | 0 to 1 | 0.01 |
| Dry/Wet | dryWet | 0 to 1 | 0.01 |

These five targets support channel 1-16 and CC0-119, absolute values 0-127.
Conversion uses the existing parameter's normalised range and snapping. All
other parameters, Glide, toggles, choices, Input Source and Panic are excluded.
There is no Note mapping, 14-bit, NRPN, SysEx or feedback support. Relative mode supports only signed two's-complement increments (1-63 positive, 65-127 negative; 0/64 neutral).
Existing Note On/Off (including zero velocity) and CC120/121/123 remain on the
performance path. Mapping does not add support for other performance messages.

Options -> MIDI Mapping has an edit/Learn port selection, Refresh, five fixed rows
(target/channel/CC/mode/status/Learn/Clear) and a connection/save status line.
Initial assignments are empty. Mode defaults to Absolute (with Pickup) and can explicitly be changed to Relative.
The names omit protocol numbers; mode tooltips explain positional vs incremental
controllers without naming a particular device. Mode tooltips also warn that a mismatch with the controller's configured mode
may cause incorrect operation. No received-CC diagnosis, per-row state text,
normal connection banner or specification footer is displayed. One input
activation/Learn instruction remains below the selector; unavailable-input and
save-error notices replace it when needed. The mode dropdown is centred in each
row alongside Learn/Clear; the panel is 780x380 with a 780x410 JUCE document window. Learn retains the first eligible CC without
changing parameters, suppresses controls from that port while pending (other ports remain active), and asks
before replacing an existing source on the same port. Closing cancels Learn. Cancel/clear/learn
completion re-arm that port's controls; other ports retain Pickup and fractional
motion. Pending motion from the edited port is discarded against actual APVTS
values. Preset changes and input-set changes rearm all ports.

`mapping::Core` owns up to 16 fixed device slots with five bindings and per-binding
Pickup states, five shared normalised target accumulators and five atomic
latest-value mailboxes. Device/channel/CC identifies a source; the same target
can be assigned on different devices without conflict. Relative steps from all
inputs accumulate in accepted dispatch order, before coalescing. A value change
from another controller rearms all other bindings for that target. Pickup observes every incoming event before coalescing,
so a rapid crossing and return is retained. It acquires within half a 7-bit step
or when the physical value crosses the current value. External APVTS changes
invalidate pending commands and crossing history immediately; successful state
restore increments a generic processor state revision so even same-value presets
re-arm on the message thread before any queued control is applied.

In Relative mode the input callback accumulates every decoded increment into a
normalised target at 1/127 per step, clamps each increment to [0,1], and publishes
that target as float bits in the existing epoch-tagged mailbox. Aggregation does
not discard rotation steps, and reversing at an endpoint has no accumulated
overshoot. Fractional positions are retained across APVTS snapping. External
parameter/state changes invalidate pending targets and restart accumulation at
the new value; relative encoders have no physical position to pick up. Mode
changes detach/reconfigure and do not apply queued events under a new mode.
XML version 1 retains `pickup` compatibility and adds `relativeTwosComplement`.
Learn preserves the selected mode; no device-name/value-based autodetection or
migration of existing assignments is performed. A single observed encoder
format is supported, not a general relative-format framework.

`StandaloneMidi` owns stable receiver slots, the APVTS listener, Learn and bounded
XML persistence. `MidiDevices` is a read/subscribe boundary for the existing
AudioDeviceManager and fake-device tests; it has no device enable/disable API.
Active MIDI Inputs in Audio/MIDI Settings exclusively controls activation.
Mapping selection only chooses the profile to edit/Learn. All enabled saved
profiles operate simultaneously, including when no profile is displayed or the
window is closed. Selecting an input or destroying Mapping never disables a
port, opens a port, resets audio or invokes Panic. Unavailable profiles remain
saved; re-enable/reconnect through Audio/MIDI Settings. Refresh only observes
availability. There is no Mapping Retry or automatic physical reconnection.
Changes to the enabled/available set detach receivers and clear pending control
values before reattachment, preventing application of stale queued controls.
Actual loss/disable of a subscribed input retains the existing global Panic
recovery for potentially held notes. It may release notes on another keyboard;
selection changes do not request Panic. Physical reconnect handle recovery is
owned by Audio/MIDI Settings, not by Mapping.

All control receivers run under the same existing JUCE MIDI dispatcher lock,
which serialises callbacks across devices. Dispatch is bounded by five bindings
for the known device and at most 16 Pickup state resets when a value changes.
It has no GUI, APVTS setter, heap allocation, file I/O or additional lock. The
performance filter forwards only supported notes/reset CC to the existing JUCE
player/collector; ordinary control CC do not enter that collector. Existing
collector/dispatcher locks remain; the MIDI system is not claimed lock-free.
All registered receivers are removed synchronously before route/state changes
or destruction. Stable receiver addresses survive profile vector growth.

A 5ms message-thread timer consumes at most five latest values per tick and calls
the usual APVTS parameter notification/gesture path. APVTS listeners take locks,
so setters are never called from the control/audio callbacks. Own mapping writes
are distinguished with a thread-local writer scope. GUI labels update at 10Hz;
there is no CC-driven repaint loop. Device availability is checked at most once
per second, outside audio processing. No audio buffering/lookahead is added;
reported latency stays zero and existing smoothing remains. Control timer delay
is additional to device/driver delay, audio-block scheduling and smoothing.

Persistence uses `%APPDATA%/VoxChord/midi-mapping.xml` (internal storage identity),
not the executable/cwd or APVTS preset tree. Version 1 XML stores selected stable
device identifier and up to 16 device profiles of five stable parameter bindings.
Input is capped at 64KiB, DTDs are rejected, IDs are capped at 1024 characters,
and channel/CC/mode/target/duplicate entries are validated at load. Invalid
entries are ignored, corrupt files reported, and devices unavailable at startup
retain their bindings. Writes use a temporary file replacement. Save failure is
visible and does not roll back working in-memory assignments. Concurrent app
instances do not merge mapping file edits; the last successful save wins.

`StandaloneApp` preserves JUCE audio settings and state Save/Load. Reset stops
playback while resetting the existing processor instead of replacing its
identity, keeping mapping/dialog references valid. The mapping dialog and
callbacks are destroyed before the processor/device manager. Debug-only
`--midi-mapping-preview` displays the panel, and `--ui-preview` displays the main editor, without acquiring audio/MIDI hardware.
`VoxChordMidiMappingTests` covers conversion, Pickup/Learn, bounded flood,
external changes, file persistence, fake failure/hotplug and teardown; existing
processor regression covers DSP, performance MIDI and state compatibility.
Actual USB/driver/Spora/DAW coexistence remains a hardware verification item.
## MIDI Voice Behavior

- Maximum voices: `8`.
- Voice Count can restrict the number of active slots below the maximum.
- Repeated Note On for the same MIDI note updates the existing voice.
- Note Off releases matching active voices; in Single mode (`voiceLimit == 1`), releasing the sounding note restores the latest still-held MIDI note (last-note priority).
- All Notes Off, All Sound Off, Reset All Controllers, and Panic reset MIDI voices and held-note history.
- MIDI handling is independent of audio input level and voiced/unvoiced detection.
- Standalone and VST3 use the same MIDI processing path.

## Pitch State

Primary fields:

- `inputRmsDb`: frame RMS in dBFS.
- `rawPitchHz`: direct pitch detector result.
- `correctedPitchHz`: the candidate of the current valid frame (harmonic-corrected when correction applies); `0` on frames that are not valid observations.
- `correctionInputPitchHz`: the confirmed pitch from the tracker, used for the harmony ratio, the PSOLA period and the Lead Tune window length. Set directly on the first valid frame of a run, then log-smoothed `0.7` per valid frame. There is no median.
- `tunePitchHz`: the candidate of the current valid frame with no smoothing, used only by the Lead Tune (Retune) path so the tuner snaps directly; `0` otherwise.
- `confidence`: `1 - min d'` over the search range.
- `voiced`: the periodic state (axis A) and a confirmed pitch (tracker not idle). The PSOLA gate and Lead Tune read it.
- `periodic`, `trackState`: the axis A state and the tracker state (`TrackState` in PitchState.h; the replay log writes `0` idle, `1` tracking, `2` holding).
- `selectedDipValue`, `dPrimeAtHalf`, `dPrimeAtDouble`, `dPrimeAtTriple`, `dPrimeAtPrevious`: diagnostics only. `d'` at the chosen lag, and the lowest `d'` within ±3% of half, twice and three times that lag and of the confirmed pitch's lag (`-1` outside the computed range).

Representative-voice diagnostics (observation only, does not affect DSP behavior):

- `representativePitchRatioRaw` / `representativePitchRatioClamped`: for the lowest-note active voice (`0` when none), the target-to-input pitch ratio before the clamp, and the ratio the PSOLA bank actually uses (`1/16-8.0`).
- `ratioClampHitCount`: cumulative count of active-voice pitch ratios that fall outside the PSOLA range `1/16-8.0` before clamping. Counts since `prepareToPlay()`; Panic and host `reset()` keep it.

Character diagnostics:

- `characterAmountRaw`: APVTS Character Amount value.
- `characterAmountSmoothed`: processor-smoothed Character Amount value.

## Pitch Detector

- Algorithm: YIN-style difference function with CMNDF.
- Analysis rate: at host rates of 88.2 kHz and above the detector decimates its input copy by the smallest power of two that brings the rate below 80 kHz. The factor is 1 at 44.1/48/64 kHz, 2 at 88.2/96, 4 at 176.4/192 and 8 at 352.8/384. Before decimation an anti-alias low-pass is applied: 4th-order Butterworth at 0.25 x the analysis rate (12 kHz at 96 kHz), double-precision state. The frame, hop, lag range and every detector constant count analysis-rate samples, so they behave as at 44.1/48 kHz; at 96 kHz the frame lasts 42.7 ms and analyses come every 10.7 ms. The 100 ms hold counts host samples. At 44.1/48 kHz nothing is decimated.
- Detector input: the mono input passes through a detector-only high-pass before the YIN ring buffer: 4th-order Butterworth at `120 Hz` (two biquads, Q `0.5411961` and `1.3065630`, double-precision state). The PSOLA, dry, Lead Tune and output paths never see this filter. It thins a bass fundamental (E2-G#2 lies at -6 to -14 dB), which otherwise makes the mixture periodic at twice the voice period.
- RMS gate: `-45 dBFS`, computed on an unfiltered copy of the same 2048 samples, so the high-pass does not gate low voices.
- Decision rule (CMNDF `d'`, search lags `floor(fa/900) .. ceil(fa/80)` at the analysis rate `fa`):
  - Voiced/confidence: `confidence = 1 - min d'` over the search range; voiced needs `confidence >= 0.75` (deepest dip below `0.25`).
  - Period (the continuity rule, since 0.7.1), in two steps:
    1. First-dip step: the first dip below `candidateThreshold = 0.30`, descended to its local minimum. Without one, the fallback is the global minimum, preferring the shorter lag within `0.02`. Step 2 runs on fallback frames too, as in K0 and K1: with no dip below 0.30 the leave check cannot fire, and k is kept only through the `continuityStayThreshold` branch. This keeps a weak frame inside a note on the voice instead of on the deepest dip, which is often 2T.
    2. Continuity step: the detector keeps L, the lag it took on the last valid frame. L is cleared when the tracker returns to idle (`clearTracking`, `reset`), not on every invalid frame.
       - It finds k, the deepest local minimum of d' within +-80 cents of L (`repeatedRawCents`).
       - It takes k if d'(k) < 0.30, or if d'(k) < `continuityStayThreshold = 0.45` and d'(k) <= 20 x (deepest + 0.003).
       - But if a minimum shorter than k (by more than 80 cents) has d' < 0.30 and d' <= `continuityLeaveRatio = 4` x (d'(k) + 0.003), it keeps step 1's choice.
       - With no L, no k, or neither condition met, it also keeps step 1's choice.
    - Parabolic interpolation refines the chosen lag.
    - What step 2 fixes: once a note has started at the right period, a fundamental that weakens (singing off-axis or away from the mic, a pressed low voice) no longer sends the choice to 1/2 or 1/3 of the period. Band bleed errors also fell (K1 match check: 4.28% -> 2.75% of band frames in error).
    - Known weakness: a sound periodic at 2x or 3x the voice period, nearly as loud as the voice and locked to its pitch, can hold the choice on that longer lag for up to about 0.4 s. This happens after step 1 slips onto it once. Examples: a bass or a voice an octave or a twelfth below that follows the singer.
      - K1: 2.3% of frames under a follow-bass an octave below at snr 6.
      - 2 single frames over 8 live-band backgrounds.
    - Errors at a note's start remain: if the first valid frames are wrong, L holds the wrong lag.
  - The two thresholds are separate since 0.6.5. `0.30` is the largest value that kept synthetic low male vowels (E2-E3) free of too-high errors.
- Difference function `d(tau) = sum_{j=0}^{2047-tau} (x[j] - x[j+tau])^2` for `tau = 1 .. maxLag + 1` (553 at 44.1 kHz) is computed by a kernel (`Source/DSP/Detector/YinDifference.cpp`). All three compute the same formula and differ only in rounding:
  - `simd`: SSE2, four lanes and four accumulators in a fixed order, so results are deterministic. About 7x faster than `reference`.
  - `reference`: the scalar loop of 0.6.2 and earlier, kept bit-identical; it is the test oracle and the fallback without SSE2.
  - `fft` (default since 0.6.4, chosen by blind listening against `simd`): autocorrelation by a zero-padded 4096-point real FFT, combined with double-precision prefix sums of the squared samples; negative results from cancellation are clamped to 0. It allocates in `prepare()` only.
  - `reference` and `simd` are selectable from test tools only (`VoxChordReplay --yin-kernel`). The `fft` YIN analysis block costs about 1.1x the `simd` one (0.43 against 0.40 ms paced at 44.1 kHz / 128).
- Everything after the difference function (CMNDF, decision rule, parabolic interpolation, post-processing) is the same for every kernel.
- Frame length: `2048 samples` at the analysis rate (46.4 ms at 44.1 kHz, 42.7 ms at 48/96 kHz).
- Hop size: `512 samples` at the analysis rate.
- Detection range: `80-900 Hz` (`minFrequencyHz` / `maxFrequencyHz`). Voices below E2 are outside it; synthetic vowels at C2-D2 were reported unvoiced in the 0.6.5 tests (harmony passes the latency-matched dry voice), but a voice with a dominant second harmonic could be reported an octave high.
- Supported low range (since 0.6.10, user decision 2026-11-30): voices from A1 (110 Hz, Live naming) up.
  - Known limitation below that: a voice at G1 (about 98 Hz) can be detected an octave up when its odd harmonics weaken. The harmony then sounds an octave below the keys. Example: the end of a pressed "u" when its 3rd harmonic fades.
    - Since 0.7.1, the continuity rule keeps the period when the note started at it; K1's pressed "u" stays at 100 Hz to its end. A note whose first valid frames are already an octave up stays wrong.
  - Mechanism: d' at half the period is about 2 x the odd harmonics' share of the detector input's power, so the octave-up candidate passes the 0.30 threshold when that share falls below about 15%. The 120 Hz detector high-pass lowers the fundamental (an odd harmonic) by 7.8 dB at 98 Hz, 4.8 dB at 110 Hz and 1.7 dB at 131 Hz.
  - Measured margin on the 2026-11-30 recordings, worst take per note, 1st percentile of d'(T/2) with the 120 Hz high-pass: G1 0.22, A1 0.44, C2 0.63, D2-G2 0.68 or more (no high-pass: 0.68 or more everywhere).
  - Rule for the boundary: the lowest supported note keeps a margin of at least 0.40 (threshold 0.30 + 0.10). A1 meets it with 120 Hz; G1 would need a 100 Hz high-pass, which raised octave-down errors with band bleed (falsetto 9.9 -> 15.6%, 0040 snr6). The low male voice and the bass both sit around 80-130 Hz, so a fixed high-pass cannot serve both.
  - The 0.6.8 dip-evidence correction in harmonic correction compensated this side effect after the fact and was removed in 0.6.10.
  - Harmonic correction cannot catch this error mid-note: confidence comes from the deepest dip, at the true period, so the jump counts as a new note.
- Post-processing (since 0.6.7, `directions/2026-11-29-tracker-two-axes.md`) has two independent axes. There is no jump guard and no median.
  - Valid observation: RMS >= `-45 dBFS`, `confidence >= 0.75` and a raw pitch inside `80-900 Hz`.
  - Axis A, periodic state (drives the gate): `hysteresis` (default since 0.7.2) turns it on with a valid observation and off when the RMS gate trips or confidence falls below `0.55`, and keeps it in between. `single` (the default up to 0.7.1) makes it equal to "valid observation" on every frame.
    - Why hysteresis: with a band about 6 dB below the voice, band peaks pull sung frames into 0.55-0.75 and the single gate drops the harmony to the dry voice mid-note. In the H1 blind listening (TESTLOG 2026-12-05), hysteresis was heard better in both 6 dB pairs; at 10 dB, off-axis singing and a low voice the two gates were not told apart.
    - Cost (measured, not heard): more held-pitch time while open (0128 10 dB: wrong-pitch harmony 0.61% -> 1.87% of sung blocks) and more rests open (22% -> 38%). Clean voice: no wrong pitch, about 29 ms more open per 10 s.
    - Known limitation (glides): a fall or scoop faster than about 4000 cents/s (an octave in 0.3 s) changes the period by more than about 170 cents within the 2048-sample frame. Confidence then drops below 0.75 although the voice is voiced, and the harmony returns to the dry voice for a moment, usually 30-80 ms at the fastest part of the glide (falls/scoops 2026-12-06: 3.9% of sung blocks; 0.7.1 lost about twice as much). Left as is by user decision (2026-12-06): ordinary singing rarely glides this fast, and the simple fix (a lower off threshold) raises wrong-pitch time under the band.
  - Axis B, tracker (drives the pitch): states idle, tracking and holding. A valid observation from idle or holding sets the confirmed pitch directly to the candidate; while tracking it is log-smoothed `0.7`. A frame that is not a valid observation moves tracking to holding: the confirmed pitch is kept and the continuity history (harmonic-correction reference and counters) is cleared. 100 ms (host samples) after the last valid observation the tracker returns to idle and clears the confirmed pitch, the display pitch and all history.
  - `voiced` = periodic and not idle. Frames between `0.55` and `0.75` under `hysteresis` keep the gate open on the held pitch; they never update it.
  - Harmonic correction (default on): candidates raw, raw/2, raw/3, raw*2, raw*3 inside the range; the one nearest to the reference in cents is used if it is not raw, lies within 120 cents of the reference, and the same choice repeats on 2 frames. Not applied when raw is more than 350 cents from the reference at confidence >= 0.9 (a new note), or after 3 frames of raw within 80 cents at confidence >= 0.9. The reference is the raw pitch of the latest frame that agreed within 80 cents with the previous frame, both with no correction proposed, in the current unbroken run of valid frames. Frames with a correction proposed (confirmed or waiting) never update it, so a correction never supports itself and a single wrong frame at the start of a run cannot become the reference; the first two frames of a run are never corrected.
  - Gate rule and harmonic correction are test settings for comparisons (`DetectorSettings::gateMode`, `DetectorSettings::harmonicCorrection`; `VoxChordReplay --gate`, `--harmonic-correction`). They are not user parameters.
  - Test-only settings in `EngineTestSettings`, set only by `VoxChordReplay` (never by the plugin; they do not change any choice the detector makes):
    - `DetectorSettings::frameLogging` (`--log-frames`), read in `prepare()`: each analysis frame records its RMS, gate, both lags and values (selected, deepest), whether the fallback was used, and the first 24 local minima of d' below 0.6 (parabolic lag and value) with their total count. Read on the processing thread through `getDetectorFrameDiagnostics()` (no atomics). The harness writes `<run>_frames.csv`.
    - `dipProbeHz` (`--probe-track`, `--probe-hz`, `--probe-from-clean`): a reference pitch per host block; logged frames also record the lowest d' near 1/3, 1/2, 2/3, 1, 3/2, 2 and 3 times its period.
    - `pitchOverrideHz` (`--pitch-track`): one pitch (and optionally a voiced flag) per host block replaces the detected pitch after `processBlock()`, to test the rest of the chain with a known pitch. The detector still runs.
    - `DetectorSettings::whitening` (`--whitening off|flat|cut`), read in `prepare()`. When it is not `off`, every analysis frame also computes a whitened d' (d'w) in `WhitenedPeriodicity`; the frame log records the lowest d'w within +-3% of each logged dip and of the 7 probe positions (31 extra `frames.csv` columns, written only when whitening is on). No detector decision reads d'w.
      - Computation: Hann window, 4096-point FFT (2x zero padding), Klapuri 2006's 30 triangular bands (c_b = 229 (10^((b+1)/21.4) - 1) Hz), a gain per band on the power spectrum (interpolated between band centres), IFFT, division by the window's autocorrelation, then the detector's CMNDF formula.
      - `cut`: a band holding more than 10% of the total band power is attenuated so that its excess over 10% shrinks to the power 0.33 in dB; no band is raised. `flat`: every gain is 1 (a scale check).
  - `DetectorSettings::periodRule` (`VoxChordReplay --period-rule first|ratio|continuity`), read in `prepare()`, is the one test setting that changes the detector's choice. The plugin never sets it and always uses the default, `continuity` (see Period above).
    - `first` is step 1 alone, the plugin's rule up to 0.7.0. The harness also accepts its old name `current`.
    - `ratio` takes the first d' dip below 0.30 that is also at most 20 x (deepest + 0.003).
- Debug self-test (`runPitchDetectorSelfTest`) runs two passes: the original 12-frequency pass (100-880 Hz) with harmonic correction OFF, and a low-frequency pass (`50/60/65/70/80/90/100/110/130 Hz`) with harmonic correction ON to observe correction activation near the detection floor.

## Harmony DSP

Input source selection:

- The selected mono input is used consistently for dry path, wet choir render input, pitch detector input, and input meter.
- Input Gain is applied before these shared downstream paths.
- Standalone Auto compares current block peaks of ch0 and ch1 and uses the louder channel when both exist.
- Standalone Mix 1+2 uses `0.5 * (ch0 + ch1)` when both channels exist.
- VST3 always uses ch0/L.
- The Standalone/host-format split is decided by `usesInputSourceSelection()`.

Wet rendering:

- Delay buffer input is mono.
- Wet output is stereo.
- Active MIDI notes determine target notes.
- `pitchRatio = targetMidiHz / correctionInputPitchHz`.
- If no valid correction input pitch is available, pitch ratio falls back to `1.0`.
- The harmony pitch ratio is clamped once, to the PSOLA range `1/16-8.0` (see Engine Modes). The tuned lead's window shifter clamps its ratio to `0.25-8.0`.

Pitch shifter:

- Current implementation is a lightweight delay-window pitch shifter.
- Each voice uses two crossfaded phase windows.
- Window function is Hann-like.
- Fixed fallback window is approximately `18 ms`.
- Input-synced window is used when a valid smoothed `windowPitchHz` is available.
- Input-synced target window is approximately `6` input pitch cycles, clamped to `256-4096 samples`.
- `correctionInputPitchHz` is used for pitch ratio; `windowPitchHz` is used only for grain/window length calculation.
- Active grain window lengths are not changed mid-grain.
- New window lengths are adopted at grain boundaries.
- Per-grain window-length changes are clamped to reduce clicks.
- Minimum delay is approximately `4 ms`, clamped to `32-1024 samples`.
- No empirical high-frequency or ratio correction coefficient is applied.

Ratio smoothing and de-clicking:

- MIDI target ratio transitions use log-domain smoothing.
- Minimum transition time is approximately `8 ms` when Glide is effectively off.
- Glide can extend transition time up to approximately `500 ms`.
- Existing phase/window state is preserved on note changes where possible.

Voice envelope:

- Wet voices use lightweight attack/release envelopes.
- Attack time: approximately `8 ms`.
- Release time: approximately `12 ms`.
- Released voices continue rendering until the envelope falls below the internal cutoff.

Voice gain:

- Base wet voice gain is `0.45`.
- Gain is not divided by active voice count.
- Total wet level can rise with voice count and is controlled by Output.

Character:

- Character Amount `0%` is clean-equivalent for all Character Types.
- Warm: high shelf cut around `4200 Hz`, low-mid boost around `350 Hz`, and very light soft saturation.
- Bright: high shelf boost around `5500 Hz`, presence boost around `3200 Hz`, and low-mid cleanup around `350 Hz`.
- Vowel: slot-dependent formant-like peaking EQ centers around `750`, `950`, `1050`, `1350`, `1500`, `1700`, `2100`, and `2500 Hz`.
- Digital: high shelf boost around `4500 Hz`, presence boost around `2400 Hz`, and light soft saturation.
- Per-slot pitch detune, gain variation, and delay variation are Amount-scaled.
- Character applies to harmony voices only; it does not process the original dry path or tuned lead path.

Spread:

- Multiple active voices are distributed linearly from left to right and scaled by Spread.
- A single active voice is centered.

## GUI

Window:

- Size: `960 x 588`, fixed. Each band is only as tall as its content needs; `StolonLayout` owns every band, column and box width.
- Single-screen, live-oriented layout on four section panels: Header, Harmony, MIDI, Level.
- Timer refresh rate: `30 Hz`.
- Drawing is layered: theme (`Source/UI/Theme`) -> LookAndFeel (`Source/UI/LookAndFeel`) -> reusable controls (`Source/UI/Components`) -> Stolon-specific layout and mark (`Source/UI/Stolon`, `Source/PluginEditor.cpp`). No colour or radius is written inside a component.

Visual system (0.6.1, "Electronica"):

- Reference: `ui_ref/STOLON_UI_DESIGN_SPEC.md` and `ui_ref/stolon_ref_0906.png`. The intent is a quiet, electronic, minimal ground - not a dark neon UI, not hardware skeuomorphism, not a web dashboard.
- Very pale blue-gray ground #F0F4F4 with panels #F6F9F9 (88% opaque), tint #E8EFEF, hairline borders #C3D0D3 / #93A8AD, ink #17303F and muted text #5D7180.
- Muted teal #6CA4AB (strong #548B93, soft #C9DCDD) is the only accent, reserved for values, active states, held notes and section ticks. PANIC uses a muted red-brown #8A4B42 on a soft #E4D0CB field - the one warm colour in the UI.
- Panels are separators, not cards: 1px border, 6px radius, no shadow, no gradient, no glass or blur.
- Spread and Dry/Wet are both primary performance controls and are drawn at the same size; Character Amount is the only smaller dial, constrained by its own group.
- `StolonGlyph` sits beside the product name: one voice entering and separating into four phase-shifted lines. Static geometry, rebuilt on resize only.
- `OrganicBackdrop` adds faint curves and two soft fields behind the panels, rebuilt on resize only, painted at low alpha and never interactive.
- The reference image contains decorative marketing copy; it is deliberately not implemented (design spec section 2.2). Those positions carry a thin rule instead.
- Mapping and Standalone window chrome share the same LookAndFeel and palette.
- LookAndFeel owners detach from their components before destruction. No device access was added to the UI.

Rendering cost:

- `paint()` on the editor only fills the ground and strokes pre-built decoration paths; panels paint a fill, a border and a title.
- The meter repaints only when its slot count, peak-hold slot, clip state or readout text changes; the keyboard repaints only when the held-note set changes. Nothing else repaints continuously.
- No audio-thread GUI call, no per-frame path construction, no runtime blur or image generation.

Development tooling:

- `melatonin_inspector` is linked into Debug builds only (`VoxChord_ENABLE_INSPECTOR`), and toggled with `F12`. It is absent from Release binaries.

Header:

- Logo/version area.
- Input Gain and Output sliders with editable dB value labels.
- Auto Tune toggle.
- Input Source dropdown (Standalone only; hidden in VST3, where its slot is left empty).
- Mono Out toggle.
- High Quality toggle (engine selector). Its label text ends exactly at the left edge of the `Input` label text.
- PANIC button. The Input Source box and PANIC form a right-hand column and share the same size. In VST3 the Input Source box is hidden and PANIC keeps the same position and size.
- The gain sliders and the three toggles sit left of that column as one block.

Harmony:

- Voices and Glide are stacked dropdowns in a single column (Voices `1`-`8`; Glide `None` = 0%, `Weak` = 15%, `Strong` = 50%). `glide` remains a continuous `0.0-1.0` parameter, so host automation can set intermediate values; the dropdown then displays the nearest entry without writing back.
- Character Type and Amount.
- Spread.
- Dry/Wet.
- Character Amount, Spread, and Dry/Wet support direct numeric entry.
- All knobs and the header sliders reset to their parameter default on double-click.
- There are no hover tooltips (tried in 0.4.2, removed in 0.4.3: they did not appear for the Harmony controls).
- There is no Tune/Retune knob by design; the `tune` (Retune) parameter is host-automatable only and defaults to full hard-tune.

MIDI:

- Active MIDI note names.
- Display-only mini keyboard covering MIDI notes 36-84, labelled C1 to C5 in the UI (JUCE naming with middle C as C3). In Release builds the keyboard fills the remaining height of the MIDI card.
- Debug builds only: MIDI delivery counters below the keyboard (VST3 routing diagnostics) and the pitch readout above it. Release builds show neither.

Level:

- Vertical input meter and connected stereo Output L/R meters. Output meters show post-output-gain values; with Mono Out enabled both show the mono result after smoothing.
- Meter ballistics (message thread, driven by the 30 Hz editor timer): instant attack, ~250 ms release, plus a peak-hold marker held for 1.5 s and then decaying.
- The meter is drawn as 14 slots over the `-60..0 dB` range. Slot colour is fixed by height, not by the current level: the top slot is the danger colour, the next two are the warning colour, the rest are the accent. The peak-hold marker is drawn as a single dimmed slot.
- Clipping latches: the dB readout is replaced by `CLIP` in the danger colour. Clicking any meter clears the latched clip flags (PANIC also clears them).

Debug display:

- Debug subtitle uses `Stolon v<version> | Build: <diagnostic-build-id>` when a diagnostic build identifier is set (currently `lead-retune-001`).
- Release subtitle uses `Stolon v<version>`.
- Pitch self-test summary and detailed pitch runtime fields are hidden by default.
- Character and pitch diagnostic code remains available for future debugging.
- The pitch readout (`pitchDebugLabel`, Debug-only) is shown in the band above the mini keyboard in the MIDI area: the Lead Tune state. In Release builds this band is empty.

## Real-Time Safety Rules

- Do not allocate memory inside `processBlock()` for normal audio work.
- Do not perform file I/O inside `processBlock()`.
- Do not lock from the audio thread.
- GUI must read audio-thread data through atomics or state snapshots.
- Heavy/debug self tests must not run inside the normal audio callback.
- The `fft` YIN kernel makes no heap allocation while processing; JUCE's fallback FFT uses about 32 KB of stack (`alloca`) per 4096-point transform.
- Any future DSP feature that adds latency must explicitly update this spec and the processor latency reporting.

## Known Current Limitations

- Pitch detection quality remains experimental for real vocal material.
- `Retune` (`tune` parameter) is functional (Lead Tune snap speed) and defaults to `1.00`; by design it has no on-screen knob and is reachable via host automation only.
- Debug MIDI counters and the pitch readout are Debug-only; Release builds show neither.
- Pitch shifter is lightweight and low-latency oriented, not high-quality offline pitch shifting.
- Standalone device settings persistence has not been implemented as a VoxChord-specific feature.
- No internal reverb, delay, preset browser, scale/chord detection, or AI voice conversion is implemented.

## Maintenance Rule

When editing source code:

1. Update the relevant implementation in `Source/`.
2. Update this `SPEC.md` if file structure, class responsibility, parameter behavior, DSP behavior, GUI behavior, or known limitations changed.
3. Update `TESTLOG.md` when user-confirmed behavior or test status changes.
4. Commit code and matching spec/log updates together unless the user explicitly says not to commit.
5. Push only when requested or when following the established project workflow.

## Processor Regression Tests

`VoxChordProcessorTests` links the actual shared plugin processor. Run through CTest (`ctest --test-dir build -C Debug --output-on-failure`, and likewise Release).

Coverage includes short/oversized/zero callbacks, in-block Note On/Off timing, Panic/controller/velocity-zero handling, voice limits, reset/reprepare, out-of-range sample rates (0, NaN, 4 kHz, 1 MHz stay silent and recover on a valid prepare), NaN/Inf audio rejection, APVTS state round trips, and mono/stereo at 44.1/48/96/192 kHz with both engines and extreme MIDI notes. Input routing is checked per format: with a signal on ch1 only, a VST3-type processor stays silent for Input 2 and Auto, a Standalone-type processor passes it for Input 2 and Auto, and `inputSource` is the only non-automatable parameter. MSVC Debug additionally watches the current thread's CRT heap during an audio callback containing long SysEx and timed MIDI. The YIN kernels are checked against `reference` on six frames (noise, harmonic tones at 96/220/880 Hz, a quiet tone, silence) and three lag ranges: each kernel must match within 1e-4 of the mean difference and write nothing above `maxTau`. The default must be `fft`, and in MSVC Debug the `fft` kernel's audio callback must make no CRT heap operations.

PSOLA analysis marks are checked on synthetic voices, at 44.1 and 48 kHz:

- Signal: a glottal pulse train with vibrato, jitter, shimmer and breath noise through three formant resonators.
- Material:
  - 5 standard vowels a/i/u/e/o at G1-G4, every 3 semitones.
  - 48 "hard a" variants at G1-G3: first formant 750/850 Hz, bandwidth 40/60/90 Hz, two pulse shapes, both polarities.
- Pass conditions:
  - With the default (correlation) rule, every signal keeps marks more than 0.1 period off the prediction at 2% or less.
  - With the strongest-peak rule, at least 10 signals exceed 2%, so the test sees the fault.
- After 60 s of silence, and after `reset()` and 5 s of silence, the first voiced block (512 samples of 220 Hz at 48 kHz) finalizes at most 4 marks.

These checks do not replace DAW integration tests or listening with a real microphone.
## 0.6.0 input-loss recovery

The message-thread device poll tracks every enabled, available MIDI input, including keyboards without mapping profiles. A lost or disabled input requests the existing atomic global Panic once on the observed transition (up to the existing one-second poll interval). Other inputs stay enabled. Adding/reconnecting an input, editing selection and unchanged polls do not request Panic. Global Panic releases all held voices; per-device voice ownership is not introduced. DSP, parameter IDs and reported latency are unchanged.
