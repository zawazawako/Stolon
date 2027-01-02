# VoxChord Test Log

## 0.8.0 Published as a beta

Date: 2027-01-02

- `README.md`: the demo video link was removed. The old video predates 0.7.0; a new one is being planned and will be linked when it is published (user decision).
- Tag `v0.8.0` on `31074b9`. ZIPs made with `scripts/package-beta.ps1 -Version 0.8.0` from the Release build checked in the previous entry (FileVersion 0.8.0).
- GitHub pre-release "Stolon 0.8.0 beta": https://github.com/zawazawako/Stolon/releases/tag/v0.8.0. Body: the 0.8.0 section of `RELEASE_NOTES.md` with its line wrapping joined.
- SHA-256:
  - `Stolon-v0.8.0-beta-Windows-Standalone.zip`: `78b74d8790f6ae76037fbb26c16198014f0751ce09e8ff54643639e15f99a7cc`
  - `Stolon-v0.8.0-beta-Windows-VST3.zip`: `7aecf324ad54b2d2ee1511b2ebbee8f4c47081debf0c593e80d2b776c6ee2cf7`
- Both download URLs in the download page's pattern (`releases/download/v{version}/Stolon-v{version}-beta-Windows-{VST3,Standalone}.zip`) return 200.

Pending: the download page (handed to the site session), the demo video.

## 0.8.0 Second public beta: version, release notes and documents

Date: 2027-01-02

Branch `main`. No change to the code, parameter IDs, plugin codes or saved states. The user confirmed that they already use the new UI and Mode, and asked for 0.8.0 (still a beta).

- Version 0.8.0 (`CMakeLists.txt`); `scripts/package-beta.ps1` defaults to 0.8.0.
- `RELEASE_NOTES.md`: the Unreleased section became "Stolon 0.8.0 beta", written for players and reviewed with the user:
  - Highlights: the new UI; Mode (Single / Poly); pitch detection with a weak fundamental (0.7.1 continuity rule); fewer mid-note dropouts with background noise (0.7.2 hysteresis gate).
  - Other changes: Auto Tune note hysteresis (0.7.3), Panic resets the whole plug-in (0.7.4), the first note after start-up or Panic (0.7.5).
  - Compatibility: saved Voices `2-7` open as Poly but keep their voice limit until Poly is clicked (user decision: documented, not changed).
  - Known issues: range, loud background, fast slides (SPEC glide limitation), a lower line locked to the melody (SPEC continuity weakness), unsigned binaries.
  - Left out on purpose: the refactor, diagnostics and test tooling.
- Note names stay A1-A4 (110-880 Hz): the UI names notes with middle C as C3 (`getMidiNoteName (..., 3)`), so A3 is 440 Hz.
- `README.md`: version 0.8.0. The demo video link still points to the 0.7.0 video; it changes when the new video is published, before packaging.
- `SPEC.md`: version lines (they still said 0.7.4) and date.

Checks (agent):

- Release builds of every target: 0 warnings. Binaries report FileVersion 0.8.0.
- `ctest -C Release --output-on-failure`: 2/2 passed (`processor-regression` 34.76 s, `midi-mapping` 3.20 s).
- pluginval 0.8.0 build of the VST3, strictness 5: SUCCESS.
- Release Standalone starts, responds, and exits with code 0 when closed.

Pending: the demo video, packaging, the GitHub Release and the download page (halican-dsp).

## Unreleased (after 0.7.8) Mode (Single / Poly) and last-note priority

Date: 2026-12-30

Branch `feat/voice-mono-poly`, cut from `main` (`fab1dab`). Parameter ID `voiceCount` and range (`1-8`) stay compatible with saved projects.

- `VoxChordParameters.cpp`: replaced the literal `8` upper bound and default `4` with `MidiVoiceState::maxVoices` (`8`, Poly default).
- `MidiVoiceState.h/.cpp`: added a fixed-size 32-note held-note history (`std::array`, no heap allocation) and last-note priority on Note Off when `voiceLimit == 1`; Poly (`voiceLimit >= 2`) behaviour is unchanged.
- `PluginEditor.h/.cpp`: replaced the 8-cell `Voices` row with 2-cell `Mode` (`Single` / `Poly`), mapping `1` to `Single` and `2-8` (including saved projects) to `Poly` via `ParameterAttachment` without modifying the shared `ChoiceCells` component.
- `tests/ProcessorRegressionMain.cpp`: updated the default voice-limit check to `MidiVoiceState::maxVoices` and added 4 Single-mode last-note priority regression checks (latest note switch, return to previous held note on release, ignore release of non-sounding held note, silent when all released).
- Updated `README.md`, `SPEC.md` and `RELEASE_NOTES.md`.

Checks:

- Release builds of every target (VST3, Standalone, all test and diagnostic executables): 0 compiler warnings.
- `ctest -C Release --output-on-failure`: 2/2 passed (`processor-regression` 33.63 s, `midi-mapping` 3.57 s).
- `scripts/check-shared-ui.ps1`: 27 shared UI files identical with Spora.

## Unreleased (after 0.7.8) New user interface shared with Spora: sound unchanged

Date: 2026-12-27

Branch `ui/redesign`, cut from `94b2a58`. No change to the DSP, the processor, parameter IDs, plugin codes or saved states. The version stays 0.7.8 until the user has checked the window.

- One background image with the lines and titles that do not move; the bordered panels and the background curves are gone. Embedded IBM Plex Sans JP (Light, Regular, Medium).
- Voices, Glide and Character are cells instead of menus. A Glide value set by automation between the three choices lights the nearest cell and is not written back.
- Meters with a dB scale; one output meter while Mono Out is on.
- `Tab` order follows the window; a row of cells is one stop and the arrow keys move within it.
- The Standalone installs the plug-in's LookAndFeel as the default, so the MIDI Mapping window, audio settings, alerts and title bar match.
- The files under `Source/UI/{Theme,LookAndFeel,Components,Assets}` are the same in Spora; `scripts/check-shared-ui.ps1` compares them.
- Found while checking: JUCE's `Button::setToggleState` does nothing while the button is disabled, so a value changed meanwhile was not shown. `ChoiceCells` draws from its own selection instead.

Checks (agent):

- Release builds of every target and a Debug Standalone: 0 warnings. `ctest` (Release): 2/2 passed.
- Editor driven in process in the Debug preview: cells, toggles, typed values, bad text, dragging, double-click reset and Panic behave as intended. Window captures match the design: main window with and without Source, keyboard focus, value editing, Clip, MIDI Mapping, title bar, audio settings, alert.
- CPU with the editor open minus closed, Release VST3 in a small test host, audio and notes running, pinned to performance cores, two runs, percent of one core: 0.7.7 build 9.1 and 8.7, this build 7.3 and 4.9.

Colours, same day, after the user found the first version hard to read: lighter background (L* 84-96 to 90-98.5), accent `#1c5b66` to `#0c798c`, darker names, slightly stronger lines and value arcs. Release builds of every target: 0 warnings; `ctest` 2/2; the in-process checks passed again.

Code review fixes, same day. The shared UI changes are the same in Spora:

- `Dial`: "value arc not built yet" is marked with NaN instead of -1. With JUCE's default rotary angles (1.2 pi to 2.8 pi) no value gave -1, so nothing visible changes.
- `LevelMeters`: with Mono Out on, the output readout no longer takes the right bar's old peak for about 1.5 s after switching, and it is repainted at the position where it is drawn.
- `Backdrop` renders again when its size changes, not only its scale. `ChoiceCells` ignores a row count or a choice it cannot show in release builds too.
- `melatonin_blur` is no longer built or linked; nothing used it. `melatonin_inspector` stays for Debug builds (`F12`).
- Tidying with no change in behaviour: the MIDI Mapping panel is split into `MidiMappingPanel.h` and `.cpp` with one statement per line, and stops its timer in the destructor; fixed-size fonts are kept as members; the Debug diagnostic text is repainted only when it changes; the vertical divider has its exact height.
- Checks: Debug and Release builds of every target, 0 warnings. The VST3 and the Standalone link without `melatonin_blur`, and no generated project refers to it. `ctest` (Release): 2/2 passed; `midi-mapping` also passed in Debug. In-process editor checks in the Debug preview: 16 passed, among them the dial, mono readout, backdrop size and row count on the components alone. The Source menu did not open in that run because the preview was not the foreground process, so the menu was not checked in Stolon this time; its drawing is shared code, shown in Spora's capture of the preset menu. An earlier run also failed the typed-value checks while another capture had taken the foreground; they passed when the check ran alone. The 30 window captures are identical to the previous ones outside the meters and the Debug diagnostic text, which change with the audio. `scripts/check-shared-ui.ps1`: 27 files identical.

User verification: pending. To check in a DAW and the Standalone: knob and slider feel, the menus, text size on the display used live.

## 0.7.8 Refactor checkpoint: PSOLA reading and early returns, other-session cleanups, H_r experiment closed, heard by the user

Date: 2026-12-15

Branch: `refactor/readability`. Commits bff1b19 to 6eedb17, after 0.7.7. Mechanical refactors and diagnostics delegated to the agent, plus the cleanups of another session (8b40aa6 to bbe6fed) and the right-half-width experiment of `directions/2026-12-14-hr-experiment-handoff.md`. The version is raised once here, after the user listened.

Changes with no intended effect on output:

- PsolaShifter refactor and its partial revert (bff1b19 to 87f6a32): an unused latency getter removed, the gain and source fraction computed once per grain, the search half-width's dead clamp dropped. A first split into helper types (Ring, MarkHistory, level-matching structs, a named per-sample step) was judged too nested after the user's audit and returned to plain members and inline code with comments; the four rings use a `ringIndex()` helper.
- Other session (8b40aa6 to bbe6fed): PSOLA rounding helpers, early return when no grain is due, `updateAgc`, `setVoiced(bool)`, `setPitchRatio` with the ratio bounds in `PsolaShifter`; `PitchDiagnostics` split out of `PitchState`, the unused display smoothing removed; LeadTuner skips idle work; one performance-MIDI filter for plugin and Standalone (the Standalone now also rejects malformed data bytes); HarmonyVoice and ChoirEngine duplication removed; a stale ring assert corrected. Each risky diff was read for equivalence (mix gain, LeadTuner stop, MIDI filter, confidence path, glide coefficient).
- `tests/FieldDiagnosticsMain.cpp`: its sample-rate constant renamed so it no longer shadows JUCE's (C4459) (908d5da).
- Test setting `EngineTestSettings::psolaRightHalfWidthFactor` and `VoxChordReplay --psola-right` (3589c4a). New test tool `VoxChordPsolaLab`: PsolaShifter alone on synthetic vowels with the exact f0, metrics per right-half factor, and listening WAVs with an exact octave-down reference (6dea945, b4b4704, 6eedb17).

Right-half-width experiment (axis A), closed without adoption:

- Lab means: right half 0.5 / 0.75 / 1.0 give latency 23.7 / 26.5 / 29.2 ms; near-silent 1 ms frames at -12 semitones 49 / 42 / 31 %; deviation from the input's harmonic envelope at -12 semitones 2.7 / 3.2 / 3.5 dB; HNR, level modulation and low-frequency noise about equal; CPU of the shifter +15-20 % (worst case 8 voices at +12 semitones: 7.3 % to 9.0 % of one core).
- Blind A/B (9 pairs, 3 scenes): no audible gain from a wider window. The user heard the same crushing in all three; 0.5 stays and axis B (zero-latency sequential grains) is not needed.
- Cause of the crushing found: an octave-down vowel's harmonic magnitudes match a vowel synthesized directly at the lower f0 within about 1 dB on average, but its time envelope does not. Near-silent 1 ms frames: real male voice at 110 Hz 0 %, PSOLA 42 % (right half 0.5) and 21 % (1.0). The energy sits in short bursts once per output period, which is the limit of plain TD-PSOLA at large downshifts. A widening of the window cannot close it without letting the input pitch through.
- Tried offline only: phase dispersion (60 first-order allpasses) fills the gaps on synthetic vowels; on the user's voice it was not convincing, and it delays the low end by up to 12 ms.
- Deferred: LP-PSOLA (LPC inverse filter, PSOLA on the residual, synthesis filter; formant lowering possible). Estimated 300-450 lines of plugin code and one to two weeks with the risk of LPC bias on high voices. Order decided by the user: UI work first, then LP-PSOLA research and a broad experiment on a singing-voice corpus once the other portfolio work settles.
- Side finding for later: at right half 0.5 the window sum dips to about 0.44 within each period even at ratio 1, below the 0.5 floor in `processBlock`, which gives a dip of about 1 dB.

Build status:

- Each commit: `build-dev` (Release, no LTO) built by the agent; both test programs Failures: 0; replay outputs (109 files) byte-identical to 87f6a32.
- At bbe6fed: `ctest` 2/2 passed; Debug and Release Stolon.exe and Stolon.vst3 built by the agent; plugin targets 0 warnings at /W4 (the only warning, C4459 in a test tool, fixed in 908d5da). The later commits change test tools and a test setting whose default keeps the output byte-identical.

User verification (2026-12-15, Release Standalone built from bbe6fed, still labelled 0.7.7): the usual song (harmony unchanged), Lead Tune on/off (fade), and Panic (sound and key display recover) were all fine.

## 0.7.7 Refactor checkpoint: detector reading, guard-code cleanup, Lead Tune fade, heard by the user

Date: 2026-12-09

Branch: `refactor/readability`. Commits f32cbee to 5426d9b, after 0.7.6. Mechanical refactors delegated to the agent, plus four changes the user decided (S2, S12 range, S10 continuity wording, H13). The version is raised once here, after the user listened.

Changes with an effect on output:

- H13 (1067327): the per-voice Character gain offsets (at most +-2.5%) are gone. Replay: 15 files with Character differ, 41-54 dB below the signal.
- S2 (ee42c4e): the processor's 12 ms Lead Tune smoother is gone; the mix always reads the Lead Tune buffer, which is the dry input while Lead Tune is off. Only the on/off fade changes: it is now the Lead Tune envelope alone (6 ms attack, 10 ms release). Replay byte-identical (no replay toggles Lead Tune).
- S12 (5bac528): `prepareToPlay` accepts 8 kHz to 768 kHz; outside the range, or NaN, it asserts and leaves the processor released and silent. New regression checks: 0, NaN, 4 kHz and 1 MHz stay silent and recover on a valid prepare.
- Parabolic interpolation at the lag floor reads the real neighbours (3d3f030). New check: an 895 Hz sine stays voiced within 20 cents. Replay byte-identical.

Changes with no intended effect on output:

- Detector reading: first-dip condition split into two bools (f32cbee), `clearDipResult` (e69f0bb), `chooseContinuityTau` as find / leave / stay (6eee4a3), `TrackState` enum (8da9af7), one harmonic correction flag (6598b77), renamed `dipRatioFactor` / `dipRatioEpsilon` (c700250), lag range computed once in `prepare` (f3883b9).
- Dry and the tuned lead are one-channel buffers (b881cd6); startup self-tests compile in Debug only (0fa35e3).
- Guard code sorted into four classes (internal contract, broken host value, normal bad input, spec range). Clamps that cannot trigger were removed or replaced by asserts (b407c6b, e285834, 5fb5780, cefb4db, e41fb70); `PsolaShifter` uses the standard `assert` because it does not use JUCE.
- SPEC matched to the code: Digital's 2.4 kHz presence peak, grain gaps below a ratio of about 0.67 (50b1ce2), the continuity step also runs on fallback frames (7b40d28, user decision: the behaviour heard in K1 and 0.7.1 is the spec).
- Processor members grouped by role (5426d9b).

Build status:

- Each commit: `build-dev` (Release, no LTO) built by the agent; both test programs Failures: 0; replay outputs (109 files) byte-identical to the previous commit, except H13 above. Debug `VoxChord` library built after the guard-code commits.
- Clean rebuild of `build-dev` (93 files, /W4 from `juce_recommended_warning_flags`): 0 warnings.

User verification (2026-12-09): the user listened to a build of this branch and heard no problem.

## 0.7.6 Refactor checkpoint: engine split into files and folders, heard by the user

Date: 2026-12-08

Branch: `refactor/readability`. Commits 7b84df1 to 14958fc, after 0.7.5. Mechanical refactors delegated to the agent; the version is raised once here, when the user ran the result.

Changes (no intended change in behaviour):

- `render()`: the voice limit is read once, `lastMidiNote` dropped (7b84df1); diagnostics and test hooks moved into three functions (07bf7f4).
- Removed: the D1 representative-voice diagnostics and their offline tool (e20f483), the Lead Tune fast pitch test setting (5821076), the unreachable Classic harmony path and the per-voice Character delay, which had no effect under PSOLA (c625817). The `psolaEnabled` parameter ID stays and is ignored.
- Split: `PitchDetector` (58b0f8e), shared `Biquad` and `Envelope` in `DspBasics` (ec4a00c), `WindowShifter` and `LeadTuner` (d30a819), `HarmonyVoice` (590cb0f). The process-wide test settings became `EngineTestSettings` (d9b9255). `SimpleChoirEngine` was renamed `ChoirEngine` (f1b40ef).
- Source/ grouped into `DSP/`, `DSP/Detector/`, `DSP/Shifter/` and `Standalone/`; includes are written relative to Source/ (b9216e4, 14958fc).
- `STOLON_LTO` option (default ON) so a separate `build-dev` folder can check refactors without link-time optimisation (0ac8cd7).
- Unchanged: parameter IDs, plugin codes, saved-state identifiers, latency.

Build status:

- Each commit: `build-dev` (Release, no LTO) built by the agent; `VoxChordProcessorTests` and `VoxChordMidiMappingTests` Failures: 0; replay outputs (109 files) byte-identical to the previous commit.
- After b9216e4: full Debug build of Stolon.exe and Stolon.vst3 by the agent. 14958fc changes whitespace only.

User verification (2026-12-08, Debug Standalone built from b9216e4):

- ASIO device and MIDI keyboard connect.
- Knobs move; no clicks when moved while singing.
- Panic stops the harmony and singing again works.
- MIDI mappings are kept after closing and reopening.
- Not checked: the Debug VST3 in a host (`VoxChord_dbg` name), because no Debug VST3 was installed.
- Found, probably not from the refactor: with an APC Key 25 mk2, MIDI Learn works only when the device's second port "MIDIIN2 (APC Key 25 mk2)" is selected, not "APC Key 25 mk2". Learn accepts CC only, so the knobs' CCs probably arrive on the second port. Not investigated yet.

## 0.7.5 PSOLA: the first mark after reset is searched near the newest sample

Date: 2026-12-07

Branch: `refactor/readability`.

The fault (user experiment, 2026-12-07): after start-up or Panic, the first sung note dropped out, and the longer the silence before it, the longer the dropout.

Cause:

- `reset()` sets the period to 0, and `onSampleWritten()` returns early until the first voiced pitch arrives. `writePos` keeps advancing through the silence.
- On the first voiced pitch, `nextMarkGuess` was set to `maxGrainHalfWidth + searchHalfMax + 2` (670 at 48 kHz), counted from reset, not from `writePos`.
- `finalizeAnalysisMarksUpTo()` then caught up with every mark from there to `writePos` inside one sample, in all 8 voices. Each mark runs the correlation search and shifts `storedMarks`, so that block missed its deadline.
- Silence has no guide peaks, so the marks sit at the left edge of the search window, about 0.75 period apart: 17,559 marks after 60 s of silence at 220 Hz, 48 kHz.
- Silence in the middle of a phrase does not trigger it: `setInputPitchHz()` keeps the previous period on 0 Hz, so marks keep advancing. Only `reset()` (start-up, Panic) clears the period.

Change:

- `PsolaShifter::onSampleWritten()`: the first guess is `max (maxGrainHalfWidth + searchHalfMax + 2, writePos - (searchHalfMax + 2))`. The finalize loop then runs once on that sample (its condition `writePos > guess + searchHalf + 1` holds because `searchHalf <= searchHalfMax`), and the whole search window is already written. Right after start-up the old position still applies.
- New regression check `psolaLongSilenceOnset` (ProcessorRegressionMain): 60 s of silence, then 512 samples of a 220 Hz sine, and the same after `reset()` and 5 s of silence. Before the fix it failed with 17,559 and 1,459 marks in the first voiced block; after it, 3 and 3.

Replay (101 files) against the previous baseline:

- Detector metrics: identical in every file.
- PSOLA mark counts: the burst in the first voiced block is gone (36-78 marks in the replays, whose leading silence is only 0.1-0.5 s; now 1-2). Totals drop by about the size of that burst; marks per voiced block are otherwise the same.
- Output waveforms differ to the end of every file with leading silence. The first mark lands a few samples elsewhere, and each later mark is searched from the previous one, so the whole mark train keeps a different phase within the period. Output RMS is within 0.3 dB; out_peak moves by up to about 2 dB (vib/clean 0.191 -> 0.234). The same dependence on the first mark already existed: it changes with when the singer starts.
- The post-fix outputs are the new baseline.

Earlier commits on this branch (5382df1 to 7fa6583, version unchanged): `RenderSettings` for `render()`, the copy and mix steps take buffer views, unused code and impossible guards removed, duplicated helpers merged.

- Release built by the agent; tests Failures: 0; replay outputs identical to the baseline except the sign of zero in 18 samples of `matrix/bleed_m20db_15ms` and `bleed_m30db_15ms` (+0.0 became -0.0, equal under ==). 5382df1 mixes the lead as `dry * (1 - a) + lead * a` instead of `dry + (lead - dry) * a`; with dry and lead both -0 the new form gives -0. Only the bleed runs feed -0 back into the input. The baseline took the new files.

Build status:

- Release and Debug built by the agent with the fix (Debug: two projects at a time). `VoxChordProcessorTests` and `VoxChordMidiMappingTests` Failures: 0 in both. Warnings: Debug only JUCE's C4459 in `juce_SmoothedValue.h`; Release none in the files the incremental build recompiled.

User verification:

- Release Standalone, voice after about 300 s of silence from start-up: no dropout (user, 2026-12-07).
- Not separately checked: the same after Panic (the same `reset()` path, covered by the regression check).

## 0.7.4 (version unchanged) Mechanical refactor and Japanese comments across Source/

Date: 2026-12-07 (overnight, delegated by the user)

Branch: `refactor/readability`. The user decided that mechanical refactors (comments, blank lines, unused and forwarding functions, nested ternaries, explicit `int`, guards for states that cannot occur, getters, template `#if`s, header order) and the diagnostics cleanup are left to the agent, with one commit per change and no version bump per commit. Structural changes are proposed only.

Implementation status:

- fbf48e0, 8517b42, bdf9128, aecd45e: `processAudioRange()` split into headed blocks; integer-literal `auto` written as `int` (97 places); unused processor accessors removed; parameter getters on one line (range `jlimit` kept); guards for states that cannot occur removed from the processor; peaks read with `getMagnitude`.
- 125a509 diagnostics: one `MidiDiagnostics` struct; the engine's `PitchState` is handed to the UI whole under a `SpinLock` (try-lock on the audio thread) instead of 41 atomics; the ratio clamp count and the PSOLA mark counts are cleared only in `prepare()`, so Panic keeps them. User decisions: diagnostics are for development only (not shown in the Release UI), and Panic does not clear them. SPEC updated.
- 601c427 to 7d7022a: Japanese comments in every file under Source/ (function heads, block headings, reasons not visible in the code). References to the design notes in directions/ and development codes were removed. Old comments that did not match the code were corrected (detector floor 80 Hz, PSOLA mark counts since `prepare()`, PSOLA voiced state, the keyboard's lowest note). SPEC: the first detector self-test pass covers 100-880 Hz.
- Comment-only commits were checked by comparing each file with its previous version once comments and whitespace are removed (identical tokens and preprocessor lines).
- Unchanged: parameter IDs, plugin codes, DSP results, MIDI handling, latency, saved-state format.

Build status:

- fbf48e0 to aecd45e: Release built by the agent; `VoxChordProcessorTests` and `VoxChordMidiMappingTests` Failures: 0; replay outputs (101 files) byte-identical to 522c31f.
- 125a509: Release built by the agent, tests Failures: 0, replay outputs byte-identical. The Debug build ran out of memory and the system stopped it; the Debug tests were not run.
- ba5bf5e (2026-12-07 morning, at the user's request): Debug built by the agent with at most two projects at a time. Two zero-byte objects left by the stopped build were deleted first. `VoxChordProcessorTests` and `VoxChordMidiMappingTests` Failures: 0.
- 90c4403 (same morning): Release built by the agent. Tests Failures: 0; replay outputs (101 files) byte-identical to 522c31f. Warnings: the known C4189/C4100 in SimpleChoirDiagnostics.cpp only.

## 0.7.4 Panic resets the whole processor; readability pass on PluginProcessor.cpp

Date: 2026-12-07

Branch: `refactor/readability` (from main at bc75849).

Implementation status:

- Panic: the pending request in `processBlock()` now calls `reset()` instead of `midiVoices.reset()` and `choirEngine.resetRatioClampHitCount()`. Held notes, engine history (detector, tracker, shifters, Lead Tune state, clamp count), the three scratch buffers, meters and GUI snapshots are cleared. Buffers are not freed. User decision: Panic is pressed when input or output has gone wrong, so it should restore the whole state.
- `prepareToPlay()`: statements regrouped into blocks with headings (allocation, smoothers, state reset, notifications). `midiVoices.reset()` and `meters.reset()` moved after allocation. No other order change.
- `processBlock()`: nested ternary for the MIDI activity rewritten as if / else. Each `processAudioRange()` call moved out of `jmax` onto its own line. The combined byte filter split into three `if` checks with the same conditions. `type` is an explicit `int`.
- `isBusesLayoutSupported()`: three returns folded into one expression with the same result.
- Japanese comments: function heads, block headings, and reasons that are not visible in the code. Some English comments were replaced by them.
- CMake: `/utf-8` for MSVC, so BOM-less UTF-8 sources with Japanese comments compile without C4819. This triggers one full rebuild.
- Unchanged: parameter IDs, plugin codes, DSP, MIDI handling, latency, saved-state format.

Build status:

- Release build by user. Agent ran the Release test executables: `VoxChordProcessorTests` (Failures: 0) and `VoxChordMidiMappingTests` (Failures: 0).
- The version bump to 0.7.4 was made after that build; rebuild to embed it.

User check (2026-12-07): Release Standalone, PANIC while playing: no problem heard.

## 0.7.3 Lead Tune note hysteresis 20 cents by default

Date: 2026-12-06

User check of the A/B builds: in the Standalone builds B (H 20 + fast pitch) seemed better, but the user suspected their own expectation. Blind A/B page (10 trials, random order and random 1/2 assignment per trial; same ranges at one shared gain per pair; neutral file names):

| result | trials |
|---|---:|
| A chosen (H 20) | 6 |
| B chosen (H 20 + fast pitch) | 3 |
| no difference heard | 1 |

- Two-sided binomial test, ties excluded: p = 0.51. The listener did not hear B as better; the lean towards A is within chance.
- By material: songs (2) and leaps (2) all A; reference take B, A, A; falls and scoop B, B, none. Where B lost, the metrics showed more quick flips for B (songs, a leap).
- 6 of the 9 non-tie answers were "2", so some position bias may be mixed in.

User decision (2026-12-06): A. Note hysteresis 20 cents becomes the plugin's default. The fast pitch stays a test setting, off.

Change:

- `leadNoteHysteresisSetting` defaults to 20 (`STOLON_LEAD_NOTE_HYSTERESIS_DEFAULT`). The CMake A/B variant A now equals a normal build.
- Diagnostics: `PitchState::leadTargetHz`, the semitone the Lead Tune aims at (0 when it does not tune), published by the processor.
- Harness: `--lead-note-hysteresis` defaults to the plugin's 20; `--lead-note-hysteresis 0` gives the 0.7.2 behaviour.
- Version 0.7.3. SPEC: the `leadTuneEnabled` section states the target-note rule and its cost.
- A default harness render of the reference take is byte-identical to the earlier H 20 render.
- No CPU or latency change. Harmony and detector untouched.

New regression checks (`leadTuneChecks`, 48 kHz, Lead Tune on):

- The default note hysteresis is 20 cents.
- Premise: a vowel at G3 + 45 c +- 15 c (5 Hz) flips the target without hysteresis (18 target changes in 677 tuned blocks).
- With 20 cents the target keeps one note through the wobble (0 changes).
- A clean step G3 -> A3 (both 10 c sharp) reaches A3 no later than without hysteresis, within one hop, and stays (40 ms in both).

Checks: Release build, ctest 2 of 2 passed (Release).

User check: Waveform with the installed 0.7.3 VST3. Lead Tune should hold its note in uncertain places as in the A build.

## 0.7.2 Lead Tune fast pitch as a test setting, and A/B builds for listening (investigation only)

Date: 2026-12-06

User listening on `listen-hyst/`:

- H 20 removes most of the flicker; 3 (H 20, detector pitch) already satisfies them on this take.
- 4 (oracle pitch + H 20) is close to the reference.
- The song pairs could not be judged: the songs already sound acceptable, and the off-pitch take is off-pitch.

The user asked to build both, H 20 alone (A) and H 20 with a fresh lead pitch (B), and to use them in practice before deciding.

Why the tune pitch is old: the detector reads a 43 ms frame, so its pitch describes about the frame's centre. The lead shifts audio that is much newer, and the pitch changes once per 512-sample hop. Matching them by delaying the audio would add latency to the singer's own voice, which is excluded.

Change (test setting; plugin behaviour unchanged):

- `setLeadFastPitchCentreMs`, harness flag `--lead-fast-pitch <ms>` (0-30, default 0 = off), read in `prepare()`.
- `SimpleChoirEngine::LeadPitchRefiner`, run on every block while the lead tunes:
  - keeps the recent mono input, after a one-pole 60 Hz high-pass;
  - takes a segment of one period (at least 3 ms) plus the largest lag, centred the given time before the newest sample, or later when the segment would need future samples;
  - finds the lag with the smallest normalised squared difference, `sum (x[j] - x[j+lag])^2 / sum (x[j]^2 + x[j+lag]^2)`, only within +-150 cents of the detector's period, with parabolic interpolation;
  - falls back to the detector's pitch when the deepest point is at the edge of the range or above 0.35.
- The range excludes the octaves, so a window this short cannot choose the wrong one. The detector still decides voicing and the octave. Harmony untouched.
- The fast pitch feeds both the note choice (hysteresis) and the ratio.
- Diagnostics: `PitchState::leadPitchHz` and `leadPitchFast`, published by the processor; the harness trace gains the columns `lead_hz` and `lead_fast`.
- Build-time defaults for listening builds only: CMake `STOLON_LEAD_TUNE_VARIANT` (empty by default; A = H 20; B = H 20 + fast pitch 15 ms). A normal build has neither define.

Checks:

- With the flag off, the H 20 render of the reference take is byte-identical to the earlier one.
- B's audio is unchanged by the diagnostics wiring (re-rendered, identical).

Centre sweep, H 20 (`tools/run-tune-fast.sh`, `tune-metrics.js`; outputs `replay/20261206-tune/fast/`):

| centre | reference take: snapped | reference take: deviation SD | vibrato centred on G3: snapped | vibrato: deviation SD |
|---|---:|---:|---:|---:|
| off | 71.2% | 14.8 c | 60.6% | 8.8 c |
| 5 ms | 67.9% | 14.8 c | 87.0% | 7.2 c |
| 8 ms | 72.5% | 14.0 c | 99.8% | 5.1 c |
| 10 ms | 79.6% | 12.4 c | 99.8% | 3.5 c |
| 12 ms | 84.2% | 11.4 c | 99.8% | 1.9 c |
| 15 ms | 85.5% | 11.4 c | 99.8% | 1.2 c |
| 20 ms | 84.0% | 12.1 c | 99.7% | 5.0 c |

15 ms is best on both, the same age as the best oracle (L 15 ms). B uses 15 ms.

A against B on all materials (`tools/run-tune-ab.sh`, `tune-ab-metrics.js`; outputs `replay/20261206-tune/ab/`):

| material | snapped A / B | deviation SD A / B | quick flips/s A / B | on the reference's semitone A / B |
|---|---:|---:|---:|---:|
| reference take | 71.2 / 85.5% | 14.8 / 11.4 c | 1.19 / 0.90 | 89.6 / 92.9% |
| song, normal take | 79.3 / 90.0% | 12.4 / 9.5 c | 0.17 / 0.33 | - |
| song, off-pitch take | 79.1 / 83.2% | 12.8 / 11.7 c | 0.90 / 1.21 | - |
| falls and scoops (4) | 46-58 / 60-75% | 17.5-20.5 / 14.3-18.4 c | 0-1.05 / 0-0.71 | - |
| leap a G3-D5 | 80.4 / 79.3% | 11.9 / 12.6 c | 0.55 / 0.97 | - |
| leap i G3-G4 | 76.1 / 85.8% | 13.5 / 11.2 c | 0.66 / 0.53 | - |
| synthetic glide over 0.6 s | 65.9 / 86.5% | 14.5 / 11.0 c | 0.63 / 0.00 | - |
| synthetic vibrato, centred / off-centre | 60.6 / 99.8%, 67.6 / 100% | 8.8 / 1.2 c, 9.6 / 2.3 c | 0 / 0 | - |
| synthetic offset, slow glide | unchanged (99.5%, 95.1%) | | | - |

- B measures the pitch on 95-96.5% of tuned blocks; the rest fall back to the detector's pitch.
- B is better on nearly every material. The exception is the a G3-D5 leap (about equal).
- B has more quick flips on the two songs and the a leap (0.17 -> 0.33, 0.90 -> 1.21, 0.55 -> 0.97 per second). A fresher pitch follows the voice more closely near the hysteresis edge.

CPU (Release, reference take, 4 voices + Lead Tune, 20 s x 3, two runs each): mean per 128-sample block 84.3 -> 86.0 us, load 3.17% -> 3.23%. No latency change.

Listening:

- Files: `replay/20261206-tune/listen-ab/` (reference; A; B; song A/B; vibrato A/B; fall A/B).
- Builds for use in practice: `StolonFieldData/ab-20261206/` (Standalone `Stolon_A.exe` / `Stolon_B.exe`, and a VST3 of each). The VST3s share the plugin ID, so only one can be installed at a time.

Checks: Release build (main, A, B), ctest 2 of 2 passed (Release).

User decision pending: A or B after use in practice. The chosen one becomes the default in 0.7.3.

## 0.7.2 Lead Tune note hysteresis as a test setting (investigation only)

Date: 2026-12-06

On the fresh-pitch render the user heard the pitch flicker in uncertain places (0:03, 0:08, 0:19 of their take). There, the input sits near the half-semitone, and the nearest-semitone choice flips between two notes. The reference keeps the current note.

Change (test setting; plugin behaviour unchanged):

- `setLeadNoteHysteresisCents`, harness flag `--lead-note-hysteresis <cents>` (0-50, default 0), read in `prepare()`.
- With H > 0, the tuned lead keeps its semitone until the pitch is more than 50 + H cents from it. The note is forgotten when the tracker returns to idle, and on reset.
- With H = 0 the old stateless nearest-semitone function runs, so default renders are byte-identical to the earlier ones (checked on the reference take, with and without the oracle).
- Harmony and detector untouched; no CPU or latency change.

Offline check first (`tools/tune-hyst-sim.js`, the take's offline pitch, frames on the reference's semitone):

| H | frames on the reference's semitone | note changes | quick flips |
|---:|---:|---:|---:|
| 0 | 89.8% | 198 | 31 |
| 20 | 92.5% | 142 | 7 |
| 40 | 82.8% | 129 | 4 |

The reference makes 127 changes. H 20 is the best match.

Renders (`tools/run-tune-hyst.sh`, `tune-hyst-metrics.js`, `tune-spots2.js`; outputs `replay/20261206-tune/hyst/`). Columns: quick flips (output semitone changes undone within 60 ms) per second, the share of frames whose output is not on the input's nearest semitone, and the longest such run.

| material | H | quick flips/s | output not on the input's nearest semitone (longest) | on the reference's semitone |
|---|---:|---:|---:|---:|
| reference take, detector pitch | 0 | 1.67 | 5.8% (25 ms) | 90.9% |
| reference take, detector pitch | 20 | 1.19 | 10.9% (155 ms) | 89.6% |
| reference take, oracle pitch (L 15 ms) | 0 | 1.67 | 3.1% (20 ms) | 89.9% |
| reference take, oracle pitch (L 15 ms) | 20 | 0.84 | 6.3% (80 ms) | 93.4% |
| song, normal take | 0 / 20 | 1.97 / 0.17 | 7.5% (25 ms) / 13.2% (195 ms) | - |
| song, off-pitch take | 0 / 20 | 2.25 / 0.90 | 6.4% (20 ms) / 20.6% (180 ms) | - |
| falls and scoops (4) | 0 / 20 | 0-2.12 / 0-1.05 | 12-17% / 17-22% (up to 70 ms) | - |
| leaps a G3-D5, i G3-G4 | 0 / 20 | 1.18-1.64 / 0.55-0.66 | 7-9% / 13-17% (up to 100 ms) | - |

- At the user's three spots, H 20 keeps the note with the detector pitch: 8.28-8.30 s stays at -1006 c, 8.45-8.48 s near -100 c, 19.47-19.49 s near -900 c.
- With the oracle pitch and H 20 the output matches the reference there within a few cents.
- The cost is by design: the output stays on the old note while the input is 50-70 c away. On the off-pitch song take this is 20.6% of frames, in runs of up to 180 ms.
- With the detector pitch the share on the reference's semitone does not rise (90.9% -> 89.6%): the late pitch and the hold add up at note changes. With a fresh pitch it rises (89.9% -> 93.4%).

Listening files: `replay/20261206-tune/listen-hyst/` (reference; now; H 20; fresh pitch + H 20; two songs, now vs H 20).

Checks: Release build, ctest 2 of 2 passed (Release).

User decision pending: the listening result, and whether to pursue the fresh tune pitch together with the hysteresis.

## 0.7.2 Lead Tune against the user's hard-tune reference (investigation only)

Date: 2026-12-06

The user did not hear a difference on the synthetic vibrato pair. They heard a difference on the song and leap pairs, but neither side was the sound they want.

Decisions:

- Target: when the voice moves, it jumps along the semitone grid in steps.
- Stay chromatic for now; no scale or key input.

The user supplied a take with offline hard-tuned versions (2026-12-06, outside the repository): the raw take, a chromatic hard tune and a major-scale hard tune, 25 s each. They are satisfied with the chromatic one; it is the target for speed of movement and snapping. No code change.

Measurement:

- Offline YIN at a 5 ms hop. Scripts: `tools/tune-ref.js`, `tune-ref-why.js`.
- "In-note SD": deviation SD inside steady notes, runs of at least 40 ms within +-15 c.
- "Step time": time outside +-15 c between two steady notes. The tracker's 21 ms window limits its resolution.

| output | snapped (+-10 c) | in-note SD | step time median / 90% |
|---|---:|---:|---:|
| raw take | 33.1% | 7.5 c | - |
| reference, chromatic | 89.4% | 2.8 c | 15 / 60 ms |
| Stolon 0.7.2 lead | 71.5% | 5.3 c | 35 / 110 ms |
| Stolon lead, zero-lag oracle pitch, L 10 ms | 78.7% | 4.4 c | 35 / 115 ms |
| Stolon lead, zero-lag oracle pitch, L 15 ms | 83.0% | 2.9 c | 35 / 130 ms |
| Stolon lead, zero-lag oracle pitch, L 20 ms | 80.6% | 3.7 c | 15 / 105 ms |

Where the reference is snapped and Stolon's lead is not (24.4% of the reference's snapped frames):

| reason | share of the reference's snapped frames |
|---|---:|
| input moving faster than 1500 c/s while voiced | 10.7% |
| steady, right semitone, more than 10 c off | 9.4% |
| steady, a different semitone | 2.9% |
| detector unvoiced (dry passed) | 1.1% |
| output unpitched | 0.3% |

Reading:

- On this take the misses are the pitch age again. During moves the late ratio lets the output follow the input's slide instead of jumping; inside notes it leaves wobble.
- A pitch of the right age (L 15 ms) brings the in-note SD to the reference's level and the snapped share to 83%. Voicing loss matters little here.
- The oracle uses an offline window, so it is a ceiling, not a design.

Listening files: `replay/20261206-tune/listen-ref/` (raw, reference, Stolon now, Stolon with the fresh pitch).

User decision pending: whether the fresh-pitch render is close enough to the reference to pursue a low-latency tune pitch for the lead.

## 0.7.2 Lead Tune diagnosis: no hard-tune sound because the tune pitch is about 10 ms too old (investigation only)

Date: 2026-12-06

The user and a friend hear no hard-tune ("kero") character in Auto Tune. This loop finds the cause without changing the plugin. Tooling change only: the replay oracle (`setPitchOverrideTrack`) now also drives `tunePitchHz`, the pitch the Lead Tune reads. Lead Tune is off in every earlier oracle run, so they are unchanged; the plugin never sets the oracle.

Method:

- Lead-only renders: `--lead-tune 1 --dry-wet 0`, plugin defaults otherwise (Retune 1.00, the fastest).
- Pitch of input and output from an offline, non-causal YIN, independent of the plugin's detector: 1024-sample window at 48 kHz, 5 ms hop.
  - Output is aligned to input by the best lag.
  - "Snapped": output within +-10 cents of a semitone.
  - Deviation SD: the spread of the output around its nearest semitone. A hard tune drives it towards 0.
- Synthetic voices (`tools/make-tune-synth.js`, `inbox/20261206-synth/`): a 30-cent offset, vibrato (5.5 Hz) centred on G3 and off-centre, and glides G3 -> G4 over 3 s and over 0.6 s.
- Real takes: falls, sustained leaps, low voice, falsetto, and two song takes.
- Scripts: `run-tune.sh`, `pitch-track.js`, `tune-metrics.js`, `tune-lagfit.js`, `tune-oracle.js`, `tune-oracle-exact.js`, `run-tune-oracle.sh`. Outputs: `replay/20261206-tune/`.

Results:

- The mechanics work:
  - A steady offset is corrected exactly (99.5% snapped, SD 2.2 cents).
  - A slow glide becomes a clean staircase of semitone steps (95% snapped).
- Natural pitch movement is only half removed:

  | material | output snapped | output deviation SD | input deviation SD |
  |---|---:|---:|---:|
  | vibrato centred on G3 (+-35 c) | 60.6% | 8.8 c | 24.3 c |
  | song takes (2) | 74.4-74.7% | 13.9-14.8 c | 26.5-30.7 c |
  | sustained leaps, low voice, falsetto | 66.5-91.7% | 7.3-15.0 c | 22.2-28.6 c |

  Passing the dry voice where the gate is closed accounts for only 0.8-3.1% of frames.
- Cause: the age of the tune pitch.
  - Fitting the off-centre vibrato output: the pitch used for the ratio is about 10.5 ms older than the audio it shifts (residual 7.1 c).
  - It is also updated only once per 512-sample hop.
  - Exact oracle on the centred vibrato (the known pitch, shifted by L to match the shifter's audio delay):

    | L | output snapped | output deviation SD |
    |---:|---:|---:|
    | 5 ms | 97.3% | 6.6 c |
    | 10 ms | 99.8% | 2.6 c |
    | 15 ms | 99.8% | 1.9 c |
    | 20 ms | 99.5% | 5.9 c |

  - With a pitch of the right age, the same window shifter flattens the vibrato completely. The shifter is not the limit; the detector's pitch reaches it too late. That pitch is the centre of a 2048-sample frame plus up to one hop, while the shifter's own audio delay is shorter.
  - On the song take, an offline oracle (L 20 ms) improves the deviation SD from 14.8 to 12.4 c only. Note changes, half-semitone crossings and the offline tracker's own 21 ms window limit this check, so the synthetic result is the clean evidence.
- The first off-centre vibrato test crossed the half-semitone, so its target switched between G3 and G#3. It is kept in the outputs but not used as evidence.

Checks: Release build, ctest 2 of 2 passed (Release). The installed Waveform copy (0.7.2, placed earlier the same night) predates this tooling change; the plugin behaviour is identical.

User decision pending: listening check (current vs oracle) and the fix direction.

## 0.7.2 Is the glide loss worth fixing: occurrence in ordinary singing, and the off threshold simulated (investigation only)

Date: 2026-12-06

The user doubts that the glide loss is worth fixing: real singing, especially with a digital choir or vocoder, rarely glides this fast. They asked for a neutral look. A simple fix is welcome only if it costs no CPU or latency and does not change other behaviour. No code change.

How often ordinary singing is that fast (0.7.2 block traces, slope from the raw pitch 8 blocks either side; `tools/glide-in-songs.js`, `glide-runs.js`):

| material | sung s | time above 4000 c/s | dry while sung | dry while sung and gliding > 1500 c/s |
|---|---:|---:|---:|---:|
| one song, 4 takes (2026-11-28) | 27 | 5.2% | 3.21% | 1.46% |
| near (2026-12-02) | 36 | 11.3% | 7.01% | 3.83% |
| sung leaps (2026-11-29, 2026-12-04) | 119 | 5.4% | 1.04% | 0.76% |
| falls and scoops (2026-12-06) | 33 | 29.2% | 3.84% | 2.20% |

- The songs have lyrics. A dry block at a note change can be a consonant, which is correct, or a glide loss. These traces cannot tell them apart. So the song rows are an upper bound, not a count of errors.
- The fast stretches in the songs are mostly note changes, not slides.
- The user heard 0.7.1 on real singing as very good (TESTLOG c20af57), and 0.7.2 halves the glide loss.
- Dry runs touching a fast glide:
  - falls and scoops: median 32 ms, 90th percentile 76 ms, longest 184 ms;
  - songs: median 58 ms, longest 81 ms.

The simplest fix, a lower hysteresis off threshold, simulated offline on the same traces (`tools/offthr-sim.js`). The simulation matches the harness gate on 99.67% of blocks. Valid frames, and so the pitch path, are unchanged; only the open state changes.

| off threshold | falls and scoops: sung blocks dry | band 0128 6 dB: open while singing | band 0128 6 dB: open on a wrong pitch > 100 c | band 0128 6 dB: rests open |
|---|---:|---:|---:|---:|
| 0.55 (0.7.2) | 3.90% | 90.68% | 3.07% | 40.1% |
| 0.45 | 3.07% | 92.99% | 4.21% | 44.7% |
| 0.35 | 2.53% | 94.44% | 5.26% | 50.5% |

- Band 0040 and 10 dB move the same way, by smaller amounts.
- Consonant and falsetto takes are unchanged. far and near stay open 54-227 ms longer.
- Reading: the threshold would remove about a fifth (0.45) to a third (0.35) of the glide loss. It costs no CPU or latency, but it raises the wrong-pitch time under the band. That is the side effect 0.6.7 rejected, so it is not a fix that leaves other behaviour alone.
- No other fix without CPU or latency cost was found. A shorter analysis frame reduces the period change within a frame, but it changes the low range (A1 needs the current frame) and every other decision.

User decision pending: whether to leave the glide loss as a known limitation.

## 0.7.2 Scoops re-recorded: the same glide loss (investigation only)

Date: 2026-12-06

The user re-recorded the a, e, i and u scoops that were silent in the previous entry. All five scoops now have sound; the whole set was re-run with the same scripts. No code change.

- In these takes each note is held for about 0.4 s and then rises fast at its end, more than an octave in about 0.15 s (for example 160 -> 430 Hz). The loss sits in that rise.
- Sung blocks with the harmony gate closed, wet-only renders:

  | take | sung blocks | dry in 0.7.1 | dry in 0.7.2 | dry with oracle voicing |
  |---|---:|---:|---:|---:|
  | a scoop | 1204 | 200 | 90 | 0 |
  | e scoop | 1196 | 100 | 28 | 0 |
  | i scoop | 1096 | 36 | 20 | 0 |
  | o scoop | 1204 | 100 | 48 | 0 |
  | u scoop | 1196 | 12 | 12 | 0 |

  The falls are unchanged from the previous entry. No ratio clamp hits.
- All ten takes, sung frames turned unvoiced:
  - 0.7.0: 263 of 3048 (8.6%).
  - 0.7.1: 263 (8.6%), the same frames.
  - 0.7.2: 119 (3.9%).
  - Of 0.7.2's 119: 48 below confidence 0.55, 70 between 0.55 and 0.75 after the gate had closed, and 1 pitch out of range. 112 lie where the pitch moves faster than 1500 cents/s.
- Confidence against slope, all ten takes, 0.7.2:
  - below 4000 cents/s: under 0.5% of frames below 0.75;
  - 4000-6000 cents/s: 10.1%;
  - above 6000 cents/s: 30.3%, with 5.8% below 0.55.
- Conclusions unchanged:
  - It is the voiced decision on fast glides, rising or falling.
  - It was present in 0.7.0 and 0.7.1, and 0.7.2 roughly halves it.

User decision pending: whether and how to address the glide loss.

## 0.7.2 Falls that turn dry at the end: a voicing loss on fast glides, present since before 0.7.2 (investigation only)

Date: 2026-12-06

The user, testing 0.7.2 standalone on the development machine, heard the end of falling notes turn dry. They recorded falls and scoops on every vowel (2026-12-06; falls from about A2-E2, scoops from about D2-G2, Live naming) and asked two questions: is it really the voiced decision, and did it start in 0.7.2? No code change.

Material:

- Five falls (a, e, i, o, u) and one scoop (o) are usable. The a, e, i and u scoop files are digital silence on both channels.
- The files are stereo with the voice on one channel; the louder channel was copied to mono (`inbox/20261206-mono/`, outside the repository).
- Versions compared with the same harness build:
  - 0.7.2: defaults.
  - 0.7.1: `--gate single`.
  - 0.7.0: `--gate single --period-rule first`.
- Scripts: `tools/run-fall.sh`, `fall-analyse.js`, `fall-slope.js`, `run-fall-listen.sh`, `fall-gate.js`. Outputs: `replay/20261206-fall/`.

Is it the voiced decision?

- In the wet-only renders (8 voices, character 0, glide 0.15, spread 0), sung blocks with the harmony gate closed:

  | take | sung blocks | dry in 0.7.1 | dry in 0.7.2 | dry with oracle voicing |
  |---|---:|---:|---:|---:|
  | a fall | 1364 | 300 | 176 | 0 |
  | e fall | 1244 | 76 | 40 | 0 |
  | i fall | 1172 | 4 | 0 | 0 |
  | o fall | 1240 | 184 | 46 | 0 |
  | o scoop | 1204 | 100 | 48 | 0 |
  | u fall | 1276 | 40 | 20 | 0 |

  - Oracle voicing: voiced on every block whose frame is above the RMS gate, with the pitch interpolated in log between confident frames.
  - No ratio clamp hits in any run.
  - So the dry endings come from the voiced decision alone.
- Frame level (0.7.2): every unvoiced sung frame has a raw pitch inside 80-900 Hz and an RMS above the gate. None is an out-of-range pitch or a level-gate drop.
  - 35 of the 82 frames are below confidence 0.55.
  - 47 are between 0.55 and 0.75, after the gate had already closed.
  - 77 of the 82 lie where the pitch moves faster than 1500 cents/s.
- Confidence against the pitch slope, all sung frames of 0.7.2:

  | slope (cents/s) | frames | median confidence | below 0.75 | below 0.55 |
  |---|---:|---:|---:|---:|
  | 0-3000 | 1004 | 0.955-0.997 | 0.0-0.5% | 0% |
  | 3000-4000 | 178 | 0.928 | 0.6% | 0% |
  | 4000-6000 | 269 | 0.903 | 11.9% | 0.4% |
  | > 6000 | 304 | 0.837 | 31.3% | 6.6% |

- Reading:
  - A fall faster than about 4000 cents/s (an octave in 0.3 s) changes the period within the 2048-sample frame (43 ms at 48 kHz) by more than about 170 cents.
  - The frame is then not periodic at any single lag, d' rises and confidence falls below 0.75. The voice is still voiced.
  - Falls speed up toward their end, so the loss sits at the end of the note: 42 of 0.7.2's 82 frames are in the last 40% of the note.

Did it start in 0.7.2?

- No. 0.7.0 and 0.7.1 lose the same 176 of 1875 sung frames (9.4%). 0.7.2 loses 82 (4.4%), and its dry blocks are about half of 0.7.1's in every take.
- The period rule does not change the voicing (0.7.0 = 0.7.1 frame for frame here). It did fix 0.7.0's octave-up errors in the a fall's third note.

User decision pending: whether and how to address the remaining glide loss.

## 0.7.2 The hysteresis gate becomes the plugin's default

Date: 2026-12-05

The user chose to make hysteresis the default gate after the H1 blind listening (previous entry): it was heard better with the band 6 dB below the voice and not told apart elsewhere. Fix 3 (the consonant decision separated from periodicity) is not started.

Changes:

- `DetectorGateMode` default: `single` -> `hysteresis`. Changed in the process-wide setting and in the detector's member default. The thresholds are unchanged: on at 0.75, off below 0.55 or at the RMS gate, and the 100 ms hold still ends a run. `single` stays as a test setting (`VoxChordReplay --gate single`).
- Regression tests (`tests/ProcessorRegressionMain.cpp`):
  - The default check now expects hysteresis.
  - New check: a vowel a at 220 Hz with 40 ms white-noise bursts every 120 ms (noise RMS 0.09 against 0.1; fixed seed).
    - Premise: every burst block sits at confidence 0.55-0.75, and the single gate drops 76 blocks.
    - The hysteresis gate drops none and plays no wrong pitch.
    - Noise alone after the vowel closes the gate after 25 ms (limit 60 ms).
    - Level margin: 0.06 puts no block in the zone; 0.11 puts some below 0.55.
- Harness usage text and comments updated. SPEC: Axis A in Pitch Detector, version 0.7.2.
- Version 0.7.1 -> 0.7.2.

Checks:

- Build status: Debug and Release built by agent, no errors. Warnings are the existing ones (unused variables in `SimpleChoirDiagnostics.cpp`, JUCE code-page C4819); none are new.
- ctest: 2 of 2 passed, in Debug and in Release.
- Harness with no `--gate`: byte-identical to the H1 hysteresis runs for band 0128 at 6 dB (onchi take) and far (CSVs and WAVs). Output: `replay/20261205-072check/` (outside the repository).
- Not checked by the agent: the plugin in a host, and the sound on the stage. The user checks those.

## 0.7.1 H1 blind listening result: hysteresis is heard only at 6 dB (investigation only)

Date: 2026-12-05

The user listened to the 14 presentations of the previous entry's page (key: `replay/20261205-h1-listen/listen/key/`). No code change.

| pair | material | round 1 | round 2 | verdict |
|---|---|---|---|---|
| P04 | band 0040, 6 dB | hysteresis | hysteresis | hysteresis |
| P05 | band 0128, 6 dB | hysteresis | hysteresis | hysteresis |
| P02 | band 0040, 10 dB | can't tell | can't tell | can't tell |
| P03 | band 0128, 10 dB | can't tell | can't tell | can't tell |
| P01 | far | can't tell | can't tell | can't tell |
| P06 | low voice (low_i_pressed) | can't tell | can't tell | can't tell |
| P07 | control, same audio | can't tell | can't tell | correct |

Reading:

- Hysteresis was picked in both rounds of both 6 dB pairs, with A/B swapped. These are the windows with the most differing blocks (214 and 269).
- At 10 dB the two gates are not told apart, although their windows differ in 131 and 233 blocks. The added wrong-pitch time measured at 10 dB (0128: 0.61% -> 1.87%) is not heard either.
- Far and the low voice are not told apart. The control was answered correctly.
- So the voiced-decision loss is an audible problem only when the band is about 6 dB below the voice. This matches the user's development-machine check (much distortion at the far position, almost none at the near one). Whether a real stage reaches 6 dB is still unknown; a dry vocal-track recording at a rehearsal or show would settle it.

User decision pending: whether hysteresis becomes the plugin's default (a 0.7.2 change), and whether fix 3 (the consonant decision separated from periodicity) is pursued now or after the stage ratio is known.

## 0.7.1 H1: the hysteresis gate measured block by block, and the blind listening setup (investigation only)

Date: 2026-12-05

The user chose to start with the hysteresis gate (fix 1 of the previous entry). If it shows the problem is worth fixing, the next step is to separate the consonant decision from periodicity (fix 3). No code change: `--gate hysteresis` is an existing test setting.

Measurement:

- Settings: plugin defaults, `--gate single` and `--gate hysteresis`.
  - Scripts: `tools/run-h1.sh` and `tools/h1-analyse.js`.
  - Outputs: `replay/20261205-h1/` (outside the repository).
- Reference: each material's single-gate run without the band. Per host block it gives:
  - "sung": the voice is active and the clean gate is open;
  - "wrong": the driven pitch differs from the clean one by more than 100 cents;
  - "held": the tracker is holding, so the gate is open without a fresh observation.
- Band materials: the four takes with the live-band backgrounds 0040/0128, pooled per row.

  | background | ratio | gate | open while singing | open on a wrong pitch > 100 c (> 350 c) | wrong blocks that are held | open where the clean run is dry | rests open | toggles/s |
  |---|---:|---|---:|---:|---:|---:|---:|---:|
  | 0040 | 20 dB | single | 99.68% | 0.00% (0.00%) | - | 1.10% | 2.52% | 1.57 |
  | 0040 | 20 dB | hysteresis | 99.91% | 0.14% (0.00%) | 12 of 12 | 2.85% | 2.61% | 1.48 |
  | 0040 | 10 dB | single | 96.62% | 0.80% (0.14%) | - | 11.42% | 56.32% | 3.41 |
  | 0040 | 10 dB | hysteresis | 98.27% | 1.02% (0.18%) | 20 of 91 | 22.19% | 62.84% | 1.93 |
  | 0040 | 6 dB | single | 88.38% | 1.47% (0.50%) | - | 18.42% | 56.47% | 4.35 |
  | 0040 | 6 dB | hysteresis | 95.72% | 2.61% (0.59%) | 101 of 232 | 24.31% | 63.17% | 1.93 |
  | 0128 | 20 dB | single | 99.19% | 0.00% (0.00%) | - | 0.74% | 2.45% | 1.66 |
  | 0128 | 20 dB | hysteresis | 99.55% | 0.14% (0.00%) | 12 of 12 | 4.42% | 2.82% | 1.48 |
  | 0128 | 10 dB | single | 93.63% | 0.61% (0.23%) | - | 9.02% | 21.93% | 4.89 |
  | 0128 | 10 dB | hysteresis | 96.83% | 1.87% (0.56%) | 112 of 166 | 20.99% | 38.01% | 2.92 |
  | 0128 | 6 dB | single | 82.54% | 1.26% (0.68%) | - | 11.60% | 23.43% | 6.15 |
  | 0128 | 6 dB | hysteresis | 90.75% | 3.16% (1.79%) | 169 of 281 | 21.36% | 39.50% | 3.41 |

- Clean materials (27, no band): far, near, the 2026-11-29 voice set and the 2026-12-04 sung leaps.
  - Hysteresis plays no wrong pitch on any of them.
  - It keeps the gate open for 29 ms more per 10 s of voice, in runs of at most 54 ms, at note ends and leaps. Most are on the sung leaps (127-204 ms per 10 s on the a takes).
  - Toggles fall slightly or stay the same.
  - The consonant takes (cv_ha, cv_sa, cv_ta) and the falsetto takes are identical with both gates.
  - low_i_far and low_u_far stay below the -45 dBFS gate with both gates, as before.
- Reading:
  - With the band, hysteresis opens the harmony on 1.7-8.2 points more of the singing and roughly halves the toggles.
  - In exchange, wrong-pitch harmony with the gate open rises, most on 0128 (10 dB: 0.61% -> 1.87%), and most of the added wrong blocks are held frames. The likely mechanism: at a note change under the band, confidence stays between 0.55 and 0.75, so the old pitch is held. This is not checked frame by frame.
  - Rests are open more often (0128 10 dB: 22% -> 38%).
  - At 20 dB both gates are practically the same.

Blind listening setup:

- Renders use K1's listening settings (8 voices, character 0, wet only, glide 0.15, spread 0, -3 dB).
  - Band materials re-use the single run's mixed input, so both gates hear the same mix.
  - Script: `tools/run-h1-listen.sh`. Renders: `replay/20261205-h1-listen/renders/`.
- Excerpts: `tools/h1-excerpts.js`, copied from `k1-excerpts.js`. Seed 20261205.
  - The 5 s window with the most blocks whose gate differs is chosen mechanically.
  - Each pair is presented twice, A/B swapped, never adjacent.
- Pairs:
  - band 0040 10 dB, band 0128 10 dB, band 0040 6 dB, band 0128 6 dB (expected better);
  - far and the low-voice set (unknown; 36 and 24 differing blocks);
  - a control with the same audio on both sides.
  - The consonant pair was dropped: no block differs.
- 14 presentations. Files and key in `replay/20261205-h1-listen/listen/`.
- Listening page: https://claude.ai/artifact/UJmFzj6S7etB4KwG4XoQb5. Private; answers are stored in the page's database.

User decision pending: the blind listening result.

## 0.7.1 Which sung frames turn unvoiced with the band, and the hysteresis gate re-measured (investigation only)

Date: 2026-12-05

The user asked to sort out when the voiced decision fails, and for fixes from quick to fundamental. No code change.

Frame analysis:

- Material: the four takes with the 0040 background at 10 and 15 dB, with `--log-frames`.
  - Outputs: `replay/20261205-snr/frames/`.
  - Scripts: `tools/snr-voicing-frames.js` and `tools/snr-voicing-edges.js` (outside the repository).
- A sung frame is one that is periodic in the clean run. It is lost when it is not periodic in the run with the band.
- At 10 dB, 88 of 2,255 sung frames are lost (3.9%). At 15 dB, 29 are lost (1.3%).
  - Every loss comes from the deepest d' reaching 0.25. None comes from the RMS gate or the pitch range.
- The loss rate rises with the voice's own d' in the clean run:

  | clean d' | sung frames | lost at 10 dB | lost at 15 dB |
  |---|---:|---:|---:|
  | 0-0.05 | 2047 | 0.9% | 0.0% |
  | 0.05-0.10 | 117 | 18.8% | 1.7% |
  | 0.10-0.15 | 44 | 43.2% | 22.7% |
  | 0.15-0.20 | 31 | 54.8% | 32.3% |
  | 0.20-0.25 | 16 | 75.0% | 37.5% |

- Where the losses sit:
  - At 10 dB, 71 of 88 lie within 3 frames of a frame that is unvoiced in the clean run, at onsets, ends and consonants; 45 of them are adjacent to one. 26 lie where the clean pitch moves by more than 50 cents across the frame. Only 12 are 7 or more frames inside a voiced run.
  - At 15 dB, all 29 lie within 3 frames of such an edge.
- Pitch:
  - Below 165 Hz, 9.0% of sung frames are lost at 10 dB. From 165 to 330 Hz, 2.9%.
  - These takes have no frames at 330 Hz or above.
- Runs of lost frames are short.
  - At 10 dB there are 54 runs: 32 of 1 frame, 13 of 2 and 9 of 3 or more. The longest is 5 frames.
  - At 15 dB there are 25 runs; 23 are single frames.
- Reading: d' at the period is roughly the aperiodic share of the input. The voice's own irregularity and the band's share add up against the 0.25 threshold. So the band pushes over the frames where the voice is already least periodic: edges, pitch moves and low notes.

The `hysteresis` gate on 0.7.1:

- Same four takes, both backgrounds, at 10 and 20 dB, with `--gate hysteresis`.
  - The gate turns on at 0.75 and turns off below 0.55.
  - Outputs: `replay/20261205-snr/hyst/`.

  | condition | voiced %, single → hysteresis | gate toggles/s, single → hysteresis | rests voiced, single → hysteresis |
  |---|---|---|---|
  | clean | 84.4-93.9 → 84.6-94.2 | 1.82-2.40 → 1.62-2.40 | 1.7-2.9 → 1.7-2.9 |
  | 0040, 10 dB | 84.1-92.4 → 86.7-94.3 | 2.43-3.47 → 1.08-2.03 | 51.8-60.9 → 56.6-70.4% |
  | 0128, 10 dB | 81.9-88.1 → 85.1-91.9 | 3.19-3.65 → 1.49-1.88 | 18.4-25.0 → 36.4-39.7% |
  | 0040, 20 dB | 84.4-93.9 → 84.6-94.3 | 1.62-2.40 → 1.35-2.03 | 1.4-3.2 → 1.7-3.2% |
  | 0128, 20 dB | 84.4-93.6 → 84.7-94.2 | 1.82-2.67 → 1.35-2.03 | 1.4-2.9 → 2.2-3.5% |

- At 10 dB the voiced share returns to about the clean level; the largest shortfall is onchi with 0128, at -2.3 points. Toggles fall below the clean single-gate level.
- The cost is during rests: the band stays voiced longer.
- Not measured: harmony played with the gate open on a held wrong pitch. That was the reason `single` stayed the default in 0.6.7. The harness summary's pitch columns do not show it.

## 0.7.1 User check on the development machine, and the live-band backgrounds at four voice-to-band ratios (investigation only)## 0.7.1 User check on the development machine, and the live-band backgrounds at four voice-to-band ratios (investigation only)

Date: 2026-12-05

User check (Standalone 0.7.1, development machine):

- Singing alone: the rare distortion from detection errors no longer occurs at all.
- No band was available. Instead, band audio played from a speaker behind the singer. On the input meter, which shows the peak, the band alone read about -30 dB.
  - Band and voice at about -20 dB: clear distortion. The user's guess: from the voiced/unvoiced decision rather than from the pitch. For this level the user sang well away from the mic.
  - Band and voice at about -10 dB: almost no problem.
  - The user's view: in real use, with the mic at the mouth, this should rarely matter. Open point: the band's level in a vocal mic on a real stage is not known.
- If the peaks of voice and band scale alike, the two cases are roughly 10 dB and 20 dB of voice over band (an estimate from peak readings).

Harness check of the same question (0.7.1 default, no code change):

- Material: the four real takes with the live-band backgrounds 0040/0128, at voice-to-band ratios of 6, 10, 15 and 20 dB.
  - Ratio = voice active RMS over background RMS.
  - Script: `tools/run-snr-0.7.1.sh`.
  - Outputs: `replay/20261205-snr/<take>/bg<seg>-snr<dB>` (outside the repository).
- Results. Each cell gives the range over the four takes.
  - "Voiced" is the drop in voiced share during singing, against each take's clean run.
  - "Gate" is gate toggles per second (clean: 1.82-2.40).
  - "> 900 c" is the share of blocks more than 900 cents off.
  - "Rests voiced" is the share of blocks without voice in which the band is taken as voice (clean: 1.4-3.2%).

  | background | ratio | voiced, points lost | gate/s | > 900 c | rests voiced |
  |---|---:|---:|---:|---:|---:|
  | 0040 | 20 dB | 0-0.6 | 1.62-2.40 | 0% | 1.4-3.2% |
  | 0040 | 15 dB | 0.3-1.4 | 1.68-2.53 | 0% | 2.7-53.4% |
  | 0040 | 10 dB | 0.3-3.1 | 2.43-3.47 | 0-0.2% | 51.8-60.9% |
  | 0040 | 6 dB | 5.6-10.1 | 4.20-5.00 | 0-1.0% | 52.9-59.9% |
  | 0128 | 20 dB | 0-1.6 | 1.82-2.67 | 0% | 1.4-2.9% |
  | 0128 | 15 dB | 0.9-1.7 | 1.68-2.80 | 0-0.3% | 1.8-22.0% |
  | 0128 | 10 dB | 2.5-7.1 | 3.19-3.65 | 0-0.5% | 18.4-25.0% |
  | 0128 | 6 dB | 10.7-18.2 | 3.78-6.38 | 0-1.8% | 21.4-25.6% |

- While singing:
  - At 20 dB the results match the clean runs.
  - At 10 dB, pitch errors stay rare (> 900 c at most 0.5%; > 50 c at most 3.0%). The voiced share drops instead, and the gate toggles 1.3-1.9x as often. The harmony passes the dry copy for short stretches mid-phrase.
  - This fits the user's guess that the voiced/unvoiced decision, not the pitch, causes the distortion.
  - The 0.7.1 change does not touch the voiced decision.
- During rests:
  - Whether the band alone is taken as voice depends on the band's absolute level against the -45 dBFS RMS gate, not on the ratio.
  - At 15 dB the band sits at -42.3 (loud), -44.9 (onchi), -47.3 (normal) and -47.7 dBFS (quiet). The 0040 rests are voiced 53.4%, 15.5%, 2.7% and 2.9% of the time.
  - With keys held, the harmony then follows the band. Known since the 0.6.3-era test (2026-11-28 entry).
- For scale: in the 0.6.3-era test, 0040 at 12 dB gave 5.9-7.8 gate toggles/s and 2-7% > 900 cents.

Not settled:

- The voice-to-band ratio in a vocal mic on a real stage. The show recording was made from the audience position, so it cannot tell.
- A recording of the dry vocal track at a rehearsal or show would measure it. The harness can then replay that track directly.

## 0.7.1 The continuity rule becomes the plugin's period rule

Date: 2026-12-04

The user adopted the continuity rule after K1 (previous entry) and asked for the version bump, build and tests. Direction: directions/2026-12-04-k2-continuity-adoption.md (written and implemented in this session).

Change:

- The default period rule is now `continuity`: the process-wide setting and the detector's own initial value. The plugin never sets the rule, so it now uses K1's continuity rule (0.45, 4). The rule's code and constants are unchanged from K1.
- `firstBelowThreshold` is now named `first`, the plugin's rule up to 0.7.0.
  - The harness takes `--period-rule first|ratio|continuity`. `current` is still accepted as an alias of `first`, for older scripts.
  - Without the option, the harness uses the plugin's rule.
- Comments in `SimpleChoirEngine` no longer call the continuity rule a test setting.
- SPEC: the Pitch Detector's Period item describes the two steps, what the second fixes, the known weakness and the remaining onset errors. Also updated: the G1 limitation, the test settings, and the version lines.
- Version 0.7.1 (CMakeLists.txt). README and RELEASE_NOTES still describe the published 0.7.0 beta. They change when 0.7.1 is packaged.
- Regression test (`tests/ProcessorRegressionMain.cpp`): the existing detector checks are unchanged. Added:
  - the default period rule is `continuity`;
  - a harmonic tone at 196 and 262 Hz whose fundamental fades after a clean start. From 0.35 s, over a 50 ms crossfade, H1 drops to 0.05 and H3 becomes the strongest.
    - Premise: the first-dip rule must read it 3x up. It does, at 589 and 787 Hz in the harness.
    - The default rule must keep the pitch.
    - Both are checked at 44.1, 88.2, 96 and 192 kHz.

Build and tests (agent):

- Release build succeeded: VST3, Standalone, tests and tools. In the changed files the only warning is the existing C4819 at `SimpleChoirEngine.cpp:1451`.
- Debug build succeeded: VST3 (`VoxChord_dbg`), Standalone, tests and tools. The same single warning in the changed files.
- ctest Release: 2 of 2 passed (processor-regression: 113 checks, 0 failed). ctest Debug: 2 of 2 passed (processor-regression: 115 checks with the Debug-only ones, 0 failed).
- Harness, 6 materials (`run-k2-identity.sh`): far, near, low_u_pressed, sung a D4-D5, a live-band background and a follow-bass.
  - The default run is byte-identical to `--period-rule continuity`.
  - `first` and `current` are byte-identical to each other and to the 0.7.0 harness's default.
  - So only the default changed.
- Latency is unchanged. CPU: no measurable difference (K1 item 7.5: far 2.08 s vs 2.03 s).

For the user to check (sound and use, not verified by the agent):

- Standalone and VST3: off-axis or quiet singing and a low pressed voice. The harmony should no longer turn rough where the fundamental weakens mid-note.
- With a band.
- The known weakness: a lower sound locked to the voice's pitch, such as your own harmony an octave or a twelfth below returning through monitors, singing in octaves with someone, reverb after an upward octave leap, or vocal fry.
- Errors at a note's start are unchanged from 0.7.0.

## 0.7.0 K1: blind listening result, the continuity rule is adopted (investigation only)

Date: 2026-12-04

The plugin's behaviour is unchanged in this entry, and the version stays 0.7.0. The adoption is the next entry. The setup is in the entry after this one.

User answers: 24 presentations, with A/B revealed after all were in. "Frames" counts the frames in the 5 s window where the two rules choose different lags.

| pair | group | material | window (s) | frames | 1st: A / B -> answer | 2nd: A / B -> answer | result |
|---|---|---|---|---|---|---|---|
| P01 | better expected | 12-02 far | 18.0-23.0 | 81 | 04: current / continuity -> continuity | 18: continuity / current -> continuity | continuity |
| P02 | better expected | 12-02 far | 6.0-11.0 | 54 | 07: continuity / current -> continuity | 12: current / continuity -> continuity | continuity |
| P03 | better expected | 12-02 far | 31.0-36.0 | 51 | 05: continuity / current -> continuity | 21: current / continuity -> continuity | continuity |
| P04 | better expected | sung a D4-D5 (x3 after the breath) | 2.0-7.0 | 65 | 02: current / continuity -> continuity | 13: continuity / current -> continuity | continuity |
| P05 | better expected | 11-29 low_u_pressed | 0.0-5.0 | 24 | 01: continuity / current -> continuity | 11: current / continuity -> continuity | continuity |
| P06 | better expected | live-band background 0040, snr 6, `loud` take | 5.0-10.0 | 32 | 08: current / continuity -> continuity | 14: continuity / current -> continuity | continuity |
| P07 | better expected | live-band background 0128, snr 6, `loud` take | 5.5-10.5 | 23 | 09: current / continuity -> can't tell | 17: continuity / current -> continuity | split |
| P08 | may be worse | 12-02 near + follow-bass an octave below, snr 6 | 1.0-6.0 | 79 | 20: continuity / current -> current | 24: current / continuity -> current | current |
| P09 | may be worse | 12-02 near + follow-bass an octave below, snr 12 | 0.0-5.0 | 71 | 15: current / continuity -> can't tell | 19: continuity / current -> can't tell | can't tell |
| P10 | unknown | 12-02 near + follow-bass a twelfth below, snr 6 | 16.5-21.5 | 127 | 10: continuity / current -> continuity | 23: current / continuity -> continuity | continuity |
| P11 | no difference expected | 12-02 near (formant side dip) | 15.0-20.0 | 126 | 06: continuity / current -> can't tell | 16: current / continuity -> can't tell | can't tell |
| P12 | identical control | sung a G3-D5 | 1.5-6.5 | 0 | 03: can't tell | 22: can't tell | correct |

The user's notes:

- P05, 1st: the current rule's side "drops an octave at the end". In the frame log the current rule reads 201 Hz there (2.53-2.76 s), and the continuity rule stays on the voice at 100 Hz.
- P08: "a slight difference" (both presentations). P10, 2nd: "slight?".
- After the reveal: "This is very good; I was moved."

Tallies by group (a pair counts for a rule only when both presentations picked it):

| group | continuity | current | can't tell or split |
|---|---|---|---|
| far (3) | 3 | 0 | 0 |
| sung a D4-D5 (1) | 1 | 0 | 0 |
| low voice (1) | 1 | 0 | 0 |
| live-band background (2) | 1 | 0 | 1 |
| follow-bass an octave below (2) | 0 | 1 | 1 |
| follow-bass a twelfth below (1) | 1 | 0 | 0 |
| near (1) | 0 | 0 | 1 |
| identical control (1) | both presentations "can't tell" | | |

Reading (direction item 8, fixed before listening):

- The control was judged identical both times. No pair picked one rule in one presentation and the other rule in the next, so these answers are reliable.
- In the "better expected" groups, the continuity rule was picked consistently in 6 of 7 pairs. The seventh is split.
- Under the follow-bass an octave below at snr 6, the current rule was picked consistently, with a slight difference. This is the "worse under the bass, better elsewhere" case, so the user decides which weighs more.

Follow-up: why the continuity rule loses in P08 (tools `k1-stick.js` and `k1-stick-excerpts.js`, outside the repository):

- In P08's window, the continuity rule keeps the voice on 70 frames where the current rule reads the bass (most of them at 1.1-1.8 s).
- It also stays on the bass on 10 frames where the current rule has the voice:
  - 2.23-2.25 s, 3 frames at 3x the period;
  - 2.70-2.76 s, 7 frames at 2x.
- Mechanism ("staying on the bass"):
  1. The current rule itself takes the bass's period for about 3 frames. That lag becomes L.
  2. The bass's dip is the deepest (d′ 0.02-0.03). The voice's dip (0.19-0.28) is above the leave limit 4 x (0.03 + 0.003) = 0.13, so the rule stays on the bass until the voice's dip deepens.
  3. Against the clean voice through the current rule as reference, the continuity rule is more than 1000 cents below the voice on every reference frame of the 6 longest such episodes.
- In a voice alone this does not happen: a waveform that repeats every T also repeats every 2T, so the dip at 2T is no deeper than the dip at T, and the leave condition fires. It needs a second sound periodic at 2T or 3T but not at T, nearly as loud as the voice.
- Episodes where the continuity rule holds a 2x or 3x lag that the current rule has left, confirmed against the reference:

  | material | episodes | frames |
  |---|---|---|
  | follow-bass an octave below, snr 6 (5 renders) | 27 | 192 of 8225 (2.3%); longest 41 (0.41 s) |
  | follow-bass an octave below, snr 12 | 5 | 62 |
  | follow-bass a twelfth below, snr 6 | 10 | 104 |
  | live-band backgrounds, 8 renders | 2 | 1 frame each |

- A blind page for the 6 longest episodes, each with and without the stay (https://claude.ai/artifact/PUnUEkJZN5qL4s3WGFVMEA), was prepared. The user decided without it.
- Realistic situations that could cause it, none tested:
  - the user's own harmony an octave or a twelfth below returning through stage monitors;
  - singing in octaves with another singer, or an instrument doubling the melody an octave below;
  - room reverb of the previous note just after an upward octave leap (expected: arrival delayed by a few frames);
  - period-doubled phonation (vocal fry, growl).
  
  A bass playing chord roots under the voice, with independent tuning, is what the live-band backgrounds test: 2 single-frame episodes.

Decision (user, 2026-12-04):

- "There may be a slight difference, but a bass exactly an octave below in the background is far too narrow a case."
- The continuity rule is adopted as the plugin's period rule. The stay on a pitch-locked lower sound is recorded as a known weakness, to watch for in live checks.
- Next: switch the default, bump the version, build and test (the agent), then the user's live check.

## 0.7.0 K1: the continuity rule as a test setting, engine match check and blind listening setup (investigation only)

Date: 2026-12-04

The plugin's behaviour is unchanged and the version stays 0.7.0. Fable 5.2 drafted the direction (directions/2026-12-04-k1-continuity-listening.md; proposal reports/K1 継続の規則 指示書案.md, outside git). The owner approved it, and chose to hear each pair twice.

Code (test setting only; the plugin never calls it):

- `DetectorPeriodRule::continuity`, reached by `VoxChordReplay --period-rule continuity`. It is K0's rule at (0.45, 4), described in SPEC.md under the detector's test settings.
- `SimpleChoirEngine`:
  - `chooseContinuityTau()` runs in `detectPitchYin()` after the current rule has chosen, only for this rule and only when L exists.
  - Constants `continuityStayThreshold` 0.45 and `continuityLeaveRatio` 4. The tracking width, R, ε and the 0.30 cap reuse the existing constants (`repeatedRawCents`, `ratioRuleFactor`, `ratioRuleEpsilon`, `candidateThreshold`).
  - State `continuityLag` (L): set from the raw pitch on every valid frame, cleared in `clearTracking()` and `reset()`. `clearContinuityHistory()` does not touch it.
- Harness: `--period-rule` accepts `continuity`; the header line prints its constants.
- Release build succeeded. In the changed files the only warning is C4819 at `SimpleChoirEngine.cpp:1451`, an existing em dash. The added lines are ASCII. ctest: 2 of 2 passed.
- Old and new harness, current and ratio rules: 73 output files, 0 differ.

Match check (direction item 4; tools `run-k1-match.sh` and `k1-match.js`, outside the repository). 143 run pairs in 8 groups: far, near, band A, clean A2, C, S1 + S2, S3, sung leaps.

- Premise: the harness logged the same d′ as the K0 reference on all 258545 frames.
- M1, the one-frame decision with L taken from the harness: 100.000% in every group. 0 mismatches needed the rounding explanation, and 0 are unexplained. Frames with more than 24 dips (not judged): 171 of 171 agree.
- M2, the chained offline rule against the harness: 100.000% in every group except band A, 99.999% (1 frame).
- K0's criteria on the harness choices: all met.

  | choices | band err % | far up | near down % | S1 / S2 | C down % (r2 / r3) |
  |---|---|---|---|---|---|
  | current | 4.28 | 200 | 0.00 | ok / ok | 16.81 / 6.25 |
  | offline (0.45, 4) | 2.77 | 7 | 0.00 | ok / ok | 17.41 / 5.92 |
  | harness continuity | 2.75 | 7 | 0.00 | ok / ok | 17.41 / 5.89 |

  - S3: the harness matches the offline rule on all 12 signals.
  - Sung leaps: 41 of 41 pass L1-L3, max D 0, total E 0. Only a_D4D5 (65 frames) and i_D4D5 (17) differ from the current rule, as offline.
- Voicing: `periodic` differs from the reference on 98 frames. All 98 have a pitch outside 80-900 Hz on one side; there are no other differences.
- Result: pass. Listening material was made.

Listening renders (item 5; `run-k1-listen.sh`): Loop 1's settings (8 voices, character 0, dry/wet 1, Glide 0.15, spread 0, output -3 dB), each material under both rules.

- The far current render is byte-identical to Loop 1's.
- Each continuity render's `selected_lag` column matches the match-check run on the same input. The band renders' dips match W0's reference.
- The control (sung a G3-D5) renders are byte-identical under both rules. Three frames choose a different lag, but none of them is periodic (confidence 0.57-0.66).

Report-only numbers (item 7; `k1-report.js`, `run-k1-time.sh`). These are not used to accept or reject the rule.

1. Frames with a different lag (and with a different voiced flag), per group:

   | group | frames | lag differs | voiced differs |
   |---|---|---|---|
   | far | 4166 | 240 (5.8%) | 5 |
   | near | 4166 | 369 (8.9%) | 0 |
   | low voice | 3087 | 25 (0.8%) | 0 |
   | sung a D4-D5 | 894 | 69 (7.7%) | 0 |
   | control, sung a G3-D5 | 894 | 3 (0.3%), none periodic | 0 |
   | band, 8 renders | 8024 | 608 (7.6%) | 1 |
   | follow-bass octave below snr 6, 5 renders | 8225 | 554 (6.7%) | 0 |
   | follow-bass octave below snr 12, 5 renders | 8225 | 321 (3.9%) | 0 |
   | follow-bass twelfth below snr 6, 5 renders | 8225 | 484 (5.9%) | 0 |

2. far, driving pitch against the 12-02 oracle, counted as in the split test (blocks where both are voiced and the oracle pitch is valid):

   | rule | off by more than x1.25 | 50-386 cents off |
   |---|---|---|
   | current | 8.2% (x3 472, x2 216, x1.5 148, x2/3 128, x1/2 28, other 4) | 0.1% |
   | continuity | 1.9% (x2/3 128, other 48, x1/2 28, x3 16, x1.5 12, x2 4) | 4.5% |

   - Share of blocks off by more than x1.25, current -> continuity:
     - cleared: 7 s 21% -> 0%, 8 s 42% -> 0%, 20 s 69% -> 0%, 34 s 24% -> 0%, 40 s 31% -> 0%;
     - reduced: 33 s 16% -> 2%, 31 s 37% -> 26%;
     - unchanged: 13 s, 15 s and 37 s (14%, 17%, 17%).
   - The x2/3 and x1/2 deviations are unchanged, as under the ratio rule. 31 s is where the oracle itself is known to be wrong.
   - The 50-386 cent share rose, as under the ratio rule (3.4%). This is probably the oracle's own formant side dip (the oracle is the near take through the current rule); this was not checked.
   - The recount of Loop 1's current render gives the same numbers. The split-test entry did not list the 4 "other" blocks.
3. Sung a D4-D5 after the breath (6.07-6.7 s): blocks whose driving pitch is within +-100 cents of R_6 (286.5 Hz). Current 14 of 236 (5.9%); continuity 234 of 236 (99.2%). The other 2 blocks are unvoiced.
4. Frames with harmonic correction active (`hc_mode != 0`), current -> continuity:
   - band 121 -> 66;
   - follow-bass octave below snr 6: 89 -> 60; snr 12: 28 -> 18;
   - follow-bass twelfth below: 73 -> 66;
   - far 1 -> 0;
   - near, low voice and the sung takes: 0 under both.
5. far (44.4 s) wall time, without the frame log, 3 runs per rule, alternating. Current: median 2.08 s (2.05-2.15). Continuity: median 2.03 s (1.97-2.03). No difference at this resolution. The time covers the whole render, including PSOLA and file I/O.

Blind listening setup (item 6; `k1-excerpts.js`, seed 20261204):

- 12 pairs: 11 test pairs and 1 control whose two sides are the same audio. Windows are 5 s, chosen mechanically as in Loop 1.
- Each pair is presented twice, with A and B swapped the second time and the two presentations not adjacent. 24 presentations in all.
- The continuity rule is A in the first presentation of 6 of the 11 test pairs.
- The pair-to-material mapping and the A/B key are not recorded here until the owner has listened.
- Page (private): https://claude.ai/artifact/1JCbvzmFQ4QJAkoWxTneCv
  - Question: which side has less distortion, roughness and pitch wobble and sounds more natural.
  - Answers: A, B, or cannot tell, with an optional one-line memo.
  - The reveal summarises by the direction's 8 groups. A pair is "consistent" when both presentations picked the same rule; otherwise it reads as "cannot tell".

Not as in the direction: none.

## 0.7.0 K0 follow-up: the continuity rule on sung legato leaps (investigation only)

Date: 2026-12-04

No code changed, and the version stays 0.7.0. Fable 5.2 formulated the counting and wrote the direction (directions/2026-12-04-k0-sung-leaps.md; proposal reports/歌った跳躍 判定の定式化.md, outside git). The owner approved it before the continuity rule was run on these takes. Fable looked only at the current rule's choices and the dips near the nominal notes.

Tools (Node and bash, outside the repository): `run-k0-leaps.sh` (harness runs) and `k0-leaps-analyse.js` (counting). The analysis script loads `k0-analyse.js`'s functions unchanged. The harness is the 5aef7db Release build: current period rule, whitening off, `--log-frames --dry-wet 1`.

Material: six takes the owner sang near the mic in a quiet room.

- Two vowels (a, i) x three note pairs: G3-G4, D4-D5 and G3-D5.
- Each take has eight notes of about 1 s: low, high, low, and so on.
- 48 kHz with L = R; the harness reads ch0.
- Total: 42 transitions (octave up 16, octave down 12, twelfth up 8, twelfth down 6).
- The owner notes small pitch offsets, wobble and glides between notes.

Counting (fixed beforehand):

- **Reference R_k.** For each note, the median pitch over its steady part, k + 0.3 to k + 0.7 s.
  - Per frame, it uses the deepest logged dip within +-100 cents of the nominal note.
  - It does not depend on either rule.
  - The sung notes sit -43 to +61 cents from nominal. The steady wobble around R_k is at most 84 cents.
- **Matched.** The frame is valid and the choice is within +-100 cents of R_k.
- **Window.** From 0.3 s before the nominal boundary to 0.7 s after it.
- **Arrival.** The first of three consecutive matched frames, as in S3.
- **D** = continuity arrival - current arrival.
- **E** = frames after both arrivals where the current rule is matched and the continuity rule is not.
- **Exclusion.** A window with 9 or more consecutive unvoiced frames is not legato. Past 9 frames, L has expired under either rule.
- **Pass** for (θs 0.45, Re 4): on every judged transition it arrives (L1), D <= 2 (L2) and E <= 2 (L3).
- On a failure, the check stops; it does not switch to (0.50, 4).

Checks before evaluating, all passed:

- The arrival function equals `s3Value` on the 12 S3 signals (24 of 24, current and (0.45, 4)).
- The current rule rebuilt from the dip lists matches the logged lag on 4244 of 4244 frames. L matches `track_state` with 0 mismatches.
- The proposal's R_k table (48 of 48) and current arrival values (42 of 42) are reproduced.

Exclusion: one transition. In a_D4D5 transition 6 (D5 -> D4), the singer breathes and 25 frames are gated. 41 transitions are judged: up 24, octave down 11, twelfth down 6.

**Result: pass, 41 of 41.**

- D = 0 on every judged transition, and E = 0.
- The continuity rule reached the new note on the same frame as the current rule every time, octave-down and twelfth-down leaps included.
- Every one of the 15 grid pairs also passes, and so does (0.45, 4) at +-50 cents.

Report only:

- **Steady parts.** Voiced frames not matched to their note: current 50, continuity 0.
  - The current rule's errors are all on D4. In a_D4D5: x3 for 35 frames in slot 6, x1.5 for 8 frames in slot 4, and 1 frame in slot 2. In i_D4D5 slot 0: 6 frames.
- **Note heads.**
  - After the breath in a_D4D5 (6.07-6.7 s), frames on the note: current 6 of 59, continuity 59 of 59.
    - The first two valid frames after the breath were right, so L held the true period. The current rule read x3 (about 865 Hz).
  - Take onsets: identical, except i_D4D5, where the continuity rule has 17 of 28 frames on the note and the current rule 11.
- **Hysteresis zone, (b) step.** Frames held at 1/2 or 1/3 of the current lag: 1 in octave-down windows and 1 in up windows.
  - The octave-down frame is in i_D4D5 transition 2, at 2.06 s, during the scoop up into D4. It holds 421 Hz where the current rule reads 211 Hz. This is before arrival, and neither rule is matched there.

Post-hoc (not in the direction): the continuity rule chose differently from the current rule on 82 frames in all. The differences are in a_D4D5 (65) and i_D4D5 (17) only. The other four takes are identical frame for frame.

Against Fable's predictions:

- Predicted: up and twelfth-down leaps pass; octave down on a is the risk, with 0-4 failures; close to even odds overall. Actual: no failures at all.
- The (b) hold during glides happened once and lasted one frame.
- Confirmed: no "never arrives", E about 0, and the current rule's mid-note errors fixed.
- Confirmed against the brief's guess: the post-breath x3 is fixed, because the first frames after the breath were right.

New fact about the current rule:

- Sung on-axis, the vowel a on D4 also gets the upward error: x3 for about 0.5 s and x1.5 for 8 frames. Before this, it had only been seen off-axis.
- The engine output carries it: hc_mode 0, and the pitch driving PSOLA stays at about 865 Hz for 0.5 s.

Limits:

- One singer, near the mic, in a quiet room.
- All figures are per-frame choices before harmonic correction and the tracker. K1 must confirm them in the engine.

Deviation: the +-50 sensitivity row keeps the R_k found with the +-100 search and tightens only "matched". The direction left this open.

Build status: Not built by agent; nothing to build (no code change). The existing 5aef7db Release harness was used.

Next: the owner decides on K1, which needs its own direction (Fable drafts it, the owner approves). K1 adds `--period-rule continuity` to the detector as a test setting, checks the harness against these offline choices, then runs blind listening.

## 0.7.0 K0: a continuity rule rebuilt offline from the W0 logs (investigation only)

Date: 2026-12-04

No code changed, and the version stays 0.7.0. Fable 5.2 formulated the rule and wrote the direction (directions/2026-12-04-k0-continuity-offline.md). This session wrote the scripts and ran them. The rule, the grid, the criteria and the counting were fixed before any result was seen.

Tools (Node, outside the repository): `k0-analyse.js` (rule, identity checks, criteria, report), `make-s3.js` and `run-k0-s3.sh` (S3 leap signals), and two post-hoc scripts. The harness is the 5aef7db Release build, with whitening off.

Rule (per frame, causal, no added latency; state = the last lag taken, L):

- With no L, take the current rule's choice. L expires 100 ms after the last valid frame, at the same time the tracker goes idle.
- Otherwise, find the deepest logged dip k within +-80 cents of L.
  - **Leave** (take the current choice) if a shorter dip has d' < 0.30 and d' <= Re x (d'(k) + 0.003).
  - **Stay** on k if d'(k) < 0.30, or if d'(k) < θs and d'(k) <= 20 x (deepest + 0.003).
  - Otherwise take the current choice.
- On a valid frame, set L to the lag taken.
- Grid: θs {0.30, 0.35, 0.40, 0.45, 0.50} x Re {2, 4, 8}.

Checks before evaluating:

- The current rule rebuilt from the dip lists matches the logged lag on 166117 of 166123 voiced frames (99.996%, every set including S3).
- The current-rule baseline matches W0's `window.csv`, and so does the ratio-rule row.
- "Valid" rebuilt from the logged columns matches `periodic` on all but 112 of 253181 frames.
  - All 112 sit at the 80 / 900 Hz edge, where the logged interpolated lag and the dip-list lag fall on opposite sides. The direction expected this.
- L present vs the trace's `track_state` at the previous block: 0 mismatches on far, near, one band run and one follow-bass run.
- S3 re-input: a harness-written synthetic vowel fed back through `--voice` gives identical frame rows (99 of 99).

S3 (synthetic leaps): two 1.0 s harness vowels spliced, in 12 versions.

- Leaps: 196 -> 392, 196 -> 588 and 392 -> 196 Hz, each on the vowels a and i.
- Each with a hard switch and with a 30 ms linear crossfade. With the crossfade, the second note runs to its 1.03 s point.

Window (criteria: 1 band err <= current + 0.2 pt; 2 far up frames <= 25% of current; 3 near down % <= current + 0.2 pt; 4 S1 and S2 all correct; 5 follow-bass down % <= current + 1.0 pt for ratio 2 and 3; 6 every S3 signal reaches the new pitch within current + 2 frames):

| rule | band err % | far up frames | near down % | S1 / S2 | C down % (r2 / r3) | criteria failed |
|---|---|---|---|---|---|---|
| current | 4.28 | 200 | 0.00 | ok / ok | 16.81 / 6.25 | |
| ratio R 20 (Loop 0) | 4.28 | 39 | 0.00 | ok / 168 wrong | 24.57 / 8.22 | 4, 5 |
| θs 0.30, Re 2 | 4.62 | 2 | 0.00 | ok / ok | 23.31 / 8.59 | 1, 5 |
| θs 0.30, Re 4 | 4.20 | 7 | 0.00 | ok / ok | 19.61 / 7.32 | 5 |
| θs 0.30, Re 8 | 4.18 | 53 | 0.00 | ok / ok | 18.69 / 6.96 | 2, 5 |
| θs 0.35, Re 2 | 3.80 | 2 | 0.00 | ok / ok | 22.51 / 8.08 | 5 |
| θs 0.35, Re 4 | 3.52 | 7 | 0.00 | ok / ok | 18.67 / 6.75 | 5 |
| θs 0.35, Re 8 | 3.51 | 54 | 0.00 | ok / ok | 17.71 / 6.34 | 2 |
| θs 0.40, Re 2 | 3.30 | 2 | 0.00 | ok / ok | 21.80 / 7.72 | 5 |
| θs 0.40, Re 4 | 3.07 | 7 | 0.00 | ok / ok | 17.94 / 6.43 | 5 |
| θs 0.40, Re 8 | 3.06 | 55 | 0.00 | ok / ok | 16.94 / 6.00 | 2 |
| θs 0.45, Re 2 | 2.91 | 2 | 0.00 | ok / ok | 20.81 / 7.22 | 5 |
| **θs 0.45, Re 4** | **2.77** | **7** | 0.00 | ok / ok | **17.41 / 5.92** | **none** |
| θs 0.45, Re 8 | 2.77 | 56 | 0.00 | ok / ok | 16.36 / 5.55 | 2 |
| θs 0.50, Re 2 | 2.75 | 2 | 0.00 | ok / ok | 20.72 / 6.87 | 5 |
| **θs 0.50, Re 4** | **2.62** | **7** | 0.00 | ok / ok | **17.21 / 5.37** | **none** |
| θs 0.50, Re 8 | 2.65 | 56 | 0.00 | ok / ok | 16.17 / 4.99 | 2 |

- **Window: (0.45, 4) and (0.50, 4). By the rule fixed in the direction, the K1 point is (0.45, 4).**
- At (0.45, 4), band down errors fall from 1886 to 665 frames; band up errors rise from 36 to 64.
- At (0.45, 4), criterion 5's margin is small: the octave-below follow-bass is 0.60 pt worse (limit 1.0), while the twelfth is 0.33 pt better.
- S3, frames from the switch to the new pitch (current -> (0.45, 4)):

| signal | hard switch | 30 ms crossfade |
|---|---|---|
| a, 196 -> 588 | 3 -> 3 | 4 -> 5 |
| a, 392 -> 196 | 1 -> 3 (at the limit) | 3 -> 3 |
| i, 196 -> 392 | 3 -> 3 | 4 -> 5 |
| i, 196 -> 588 | 3 -> 3 | 4 -> 5 |
| i, 392 -> 196 | 1 -> 1 | 2 -> 2 |
| a, 196 -> 392 | never -> never (excluded) | never -> never (excluded) |

  - The octave-down leap on a costs 2 frames at θs 0.45 and 1 frame at θs 0.40.
  - **New finding: the current rule reads a steady synthetic a at 392 Hz as 789 Hz on every frame.** H2 (784 Hz) sits near F1 (730 Hz). So the a, 196 -> 392 leap could not be judged, and the octave-up legato leap was tested on i only. The continuity rule follows the error, because there is no correct history to hold.

Report only:

- Far with frames within 5 of an oracle change excluded: up errors 75 -> 0 at (0.45, 4).
- Far at the breakdown seconds, current -> (0.45, 4):
  - 7-9 s: 34.8% (x3 35) -> 11.0% (x3 0)
  - 15-16 s: 21.2% -> 21.2% (its 3 x3 frames are fixed only at Re 2)
  - 20-21 s: 72.0% -> 6.7%
  - 33-36 s: 23.8% (x3 13) -> 18.5% (x3 0)
  - What remains is "other" (17 and 46 frames).
- Frames where (0.45, 4) differs from the current rule (wrong -> right / wrong -> other wrong / right -> wrong, of which the previous frame was already wrong):
  - band 1403 / 169 / 88 (60)
  - follow-bass 587 / 474 / 1017 (1010)
  - far 136 / 62 / 34 (29)
  - near 0 / 11 / 357 (353)
  - S1 and S2: none wrong.
- Hold-zone frames where the held dip is near 1/2 or 1/3 of the current choice (the octave-down risk):
  - Band: 4314 frames. 1667 of them have an oracle: the held dip is right on 1520, the current choice on 19, neither on 128. The other 2647 have no oracle (the clean voice is unvoiced).
  - Follow-bass: 718 frames; the held dip is right on 534, the current choice on 0.
  - None on far, near, S3 or the clean takes.
- Follow-bass down runs that the current rule leaves on the next frame (all SNRs): (0.45, 4) delays 76 of 165 at ratio 2 (690 frames; 60 still wrong when the current rule's correct stretch ends) and 38 of 103 at ratio 3 (268; 32).
  - The direction quoted 91 and 46 runs from the proposal. That count was defined differently.
- Low voices: low_u_pressed's 24 octave-up frames are fixed at every grid point; low_u_far 6 and low_i_breathy 2 frames.
- Leap takes (no oracle):
  - register_leaps_a, low_leaps_i and low_leaps_u: unchanged.
  - register_leaps_i: changed on 132 frames, 0.37-1.84 s, about 269 -> 252 Hz.
- Log limits: more than 24 dips on 206 frames (203 band, 3 clean); confidence shown as 0.7500 with periodic 0 on 20 frames.

Post-hoc (after the criteria were applied; not part of them):

- **Near's 357 right -> wrong frames are most likely oracle errors, not continuity errors.** They lift near's err % from 1.63 to 12.83, all in "other"; criterion 3 counts down errors only.
  - On every one of them, the continuity lag is longer (median 12.3%, 8.1-13.4%) and its dip is much deeper (median d' 0.005 against 0.251 at the current choice).
  - This is the current rule's side-dip error recorded after Loop 0 (E4 read as about F#4). The near oracle comes from the current rule and carries it.
  - The stretches include 1.1-1.8, 16.8-17.4 and 19.2-19.6 s, the spots the user listened to in 486bb1c.
- Far's 34 right -> wrong frames show the same pattern: lag 11.0% longer, d' 0.003 against 0.280. Far's oracle comes from near.
  - Far "other" rises from 91 to 182 at (0.45, 4). 34 of the extra frames are these; the rest move from an upward error to "other" (62 frames, not examined one by one).
- fal_i (112 frames) and register_leaps_i (132 frames) show the same side dip: the continuity lag is 8.5% longer, with d' 0.002-0.004 against 0.155-0.164.
- Note on W0 (its entry is append-only and was not corrected): most of the "other" frames left at far 7-9 s and 33-36 s are frames where the near-derived oracle jumps at note transitions. They are not detector errors. The oracle is unreliable within about 50 ms of a note change.

Against the proposal's predictions:

- B mid-note errors are fixed: far 200 -> 7 up frames at Re 2 and 4. Re 8 leaves about 55, as expected from far's minimum ratio of 5.2.
- Band mid-note errors are mostly fixed: err 4.28 -> 2.77%.
- Octave-below follow-bass, sign unknown: slightly worse (+0.60 pt at ratio 2); the twelfth is better.
- S2 passes, as predicted. The low pressed-u octave-up and near's side dip are fixed as well.
- All figures are per-frame choices before harmonic correction and the tracker. K1 must confirm them in the engine.

Deviations from the direction:

- The 30 ms S3 version runs the second note to its 1.03 s point (total 2.03 s).
- The follow-bass delay is counted over all SNRs.
- Leap-take times are listed for the K1 point only.
- The a, 196 -> 392 signals are excluded, as the direction specified for signals the current rule never reaches.

Build status: Not built by agent; nothing to build (no code change). The existing 5aef7db Release harness was used.

Next, by the owner's earlier decision: record real legato leaps (octave up, octave down, twelfth up) and check them the same way before any K1 listening. K1 itself needs its own direction and approval.

## 0.7.0 W0: whitened d' recorded, veto rule rebuilt offline (investigation only)

Date: 2026-12-04

The plugin's behaviour is unchanged and the version stays 0.7.0. Fable 5.2 formulated the whitening and wrote the direction (directions/2026-12-04-w0-whitening-record.md); this session implemented and ran it. The rule, the grid and the criteria were fixed before any result was seen.

Tools (no parameter, DSP default or UI change):

- `SimpleChoirEngine`: test-only setting `setDetectorWhitening(off | flat | cut)`, read in `prepare()`. The plugin never sets it.
  - When it is on, every analysis frame computes a whitened d' (d'w) and writes it to the frame log only. No decision reads it.
- `Source/WhitenedPeriodicity.h/.cpp` (new):
  - Hann window, 4096-point FFT, Klapuri 2006's 30 triangular bands with gains on the power spectrum.
  - IFFT, division by the window's autocorrelation, then the detector's CMNDF formula.
  - `cut`: a band holding more than q = 0.10 of the band power is attenuated (its excess in dB x 0.33); no band is raised.
  - `flat`: gain 1, a scale check.
  - Klapuri's band formula, nu = 0.33, the triangular power weights and the 2x zero padding were checked against the paper (section 2.1). q = 0.10 is an estimate from the proposal's model.
- `VoxChordReplay --whitening off|flat|cut`.
  - `frames.csv` gains 31 columns (`wp_third` ... `wp_triple`, `dip1_w` ... `dip24_w`), only when whitening is on.
  - The setting is printed in the run header and the machine-info text.
- Deviations from the direction:
  - `compute()` also takes the frame length, like `YinDifferenceFft`.
  - One A2 run failed when two parallel runs created the same folder; it was rerun alone.

Checks:

- Release build of `VoxChordReplay` and `VoxChordProcessorTests` by the agent. No warning in the new or changed code (only the existing C4819 and `SimpleChoirDiagnostics` warnings). ctest 2/2 passed.
- Off: byte-identical to the b8556bd harness on an 11-28 take at 0040 snr6 and on 12-02 far, with and without `--log-frames` (25 of 25 files).
- Flat and cut change no decision. WAV, trace and summary are byte-identical to off, and `frames.csv` matches in its first 74 columns. Checked on the same two inputs and the three S1 vowels.
- Flat sanity (S1, frames 4-172): d'w at the true period is at most 0.0019 (i) and 0.0011 (u), both passing at 0.05. The a vowel at 82.41 Hz gives 0.0168 (report only).
- The current rule rebuilt from the cut logs matches the logged lag on 146015 of 146021 frames (99.996%).

Window (veto: keep the current dip unless its d'w >= theta, then take the next later dip with d' < 0.30 and d'w < theta):

| rule | band err % | far up frames | near down % | S1 | C down % (r2 / r3) | criteria failed |
|---|---|---|---|---|---|---|
| current | 4.28 | 200 | 0.00 | ok | 16.81 / 6.25 | |
| ratio R 20 (Loop 0) | 4.28 | 39 | 0.00 | ok | 24.57 / 8.22 | 5 |
| theta 0.20 | 10.42 | 2 | 0.00 | ok | 40.86 / 18.62 | 1, 5 |
| theta 0.30 | 8.75 | 6 | 0.06 | ok | 28.84 / 11.88 | 1, 5 |
| theta 0.35 | 7.71 | 9 | 0.00 | ok | 24.32 / 9.94 | 1, 5 |
| theta 0.40 | 6.61 | 28 | 0.00 | ok | 21.70 / 8.97 | 1, 5 |
| theta 0.45 | 5.67 | 68 | 0.06 | ok | 19.88 / 7.76 | 1, 2, 5 |
| theta 0.50 | 5.00 | 135 | 0.09 | ok | 18.34 / 7.06 | 1, 2, 5 |
| theta 0.60 | 4.42 | 193 | 0.06 | ok | 17.09 / 6.42 | 2 |

- No theta is admissible: **no window**. As fixed in the direction, W0 stops here; there is no listening step.
- Down errors over the live-band backgrounds grow from 1886 to 3948-7039 frames for theta <= 0.40. The ratio rule did not change the band set at all.
- Every changed frame moves to a longer lag, as designed.

Report only:

- Far, at the breakdown seconds (frame-level choice, before harmonic correction and the tracker):

| seconds | current errors | ratio R 20 | theta 0.30 |
|---|---|---|---|
| 7-9 | 34.8% (x3 35) | 17.4% (x3 9) | 12.3% (x3 2) |
| 15-16 | 21.2% | 18.2% | 18.2% |
| 20-21 | 72.0% (x3 49) | 8.0% | 6.7% |
| 33-36 | 23.8% (x3 13) | 19.4% | 18.5% (x3 0) |

  - The remaining errors are "other" (17 frames at 7-9 s, 46 at 33-36 s) and x2/3 and x1/2 at 15 s, which no rule changes.
- S2 (wrong frames out of 169): current 0, ratio rule 168, theta 0.20 169. From theta 0.30 up, both signals are correct (a 174.61 Hz is already correct at 0.25).
- Low voices: low_u_pressed's 24 octave-up frames are fixed for theta <= 0.35, as with the ratio rule.
- Near's side dip: changed on 148-367 frames for theta <= 0.30, and 13 or fewer above.
- Distributions:
  - d'w at the true period on correct band frames: median 0.143, 95th percentile 0.385.
  - d'w of the dip chosen on far's upward errors: 5th percentile 0.358, median 0.492.
  - The two ranges overlap, which is why no theta separates them.
- Flat against d' (far and near voiced frames): the median difference is 0.000, and the 5th-95th percentile range is -0.07 to 0.10.

Against the proposal's predictions:

- B (off-axis upward errors) is fixed: far 200 -> 6 frames at theta 0.30.
- A under the following bass gets worse, as predicted.
- Over the live band it gets much worse. The proposal expected at most a small change there.
- S2 was predicted to fail. It passes from theta 0.30 up.

Build status: Release built by the agent (`VoxChordReplay`, `VoxChordProcessorTests`). The plugin itself was not rebuilt or installed.

The user decides the next step.

## 0.7.0 Off-axis split test: the far breakdown comes from the driving pitch, not the voicing (investigation only)

Date: 2026-12-04

The plugin's behaviour is unchanged and the version stays 0.7.0. No code change; the existing oracle hook (`--pitch-track`) was used.

Why: Loop 1 left open whether far's breakdown comes from pitch errors or from voicing drop-outs. In the PSOLA path a drop-out does not cut the harmony: each harmony voice crossfades in 15 ms to the unshifted, latency-matched input (`SimpleChoirEngine.cpp` voiced/unvoiced split, `PsolaShifter::processBlock`). So a drop-out is heard as the harmony collapsing to the lead's pitch, which can also sound like a wavering pitch or roughness.

Renders (12-02 far, Loop 1 settings: 8 voices, character 0, dry/wet 1, Glide 0.15, spread 0, output -3 dB):

- as-is: byte-identical to Loop 1's far current render.
- voicing only: the 12-02 oracle's voiced flag, the detector's pitch.
- pitch only: the 12-02 oracle pitch, the detector's voicing.
- both: oracle pitch and voicing.
- The three oracle renders were played blind as X, Y, Z against the named as-is, at 0:07-0:08, 0:15, 0:20 and 0:33-0:35.

User listening (2026-12-04):

| condition | result |
|---|---|
| voicing only | no change anywhere |
| pitch only | improved everywhere except 0:34, which keeps some distortion; more small distortions than "both" |
| both | much improved everywhere except 0:34, which is improved but keeps slight distortion |

- The user also heard the dry voice clearly in "voicing only" and "both".
  - Cause: the oracle voicing carries the near take's consonant timing. 687 blocks (about 1.8 s) where far is singing became unvoiced, and 301 became voiced.
  - Those vowel blocks pass through unshifted, so the output in unvoiced blocks rises from -32.6 to -29.9 dB RMS (voiced blocks stay at -28.0 dB). This is a property of the oracle, not of the plugin.
- Reading: the pitch that drives PSOLA causes most of the breakdown. Correct voicing alone changes nothing; on top of a correct pitch it removes some small distortions.

Driving pitch against the oracle (blocks where both are voiced and the oracle pitch is valid):

| rule | off by more than x1.25 | 50-386 cents off |
|---|---|---|
| current | 8.2% (x3 472, x2 216, x1.5 148, x2/3 128, x1/2 28) | 0.1% |
| ratio (Loop 1) | 3.4% (x2/3 128, x3 60, x2 60, x1.5 56, x1/2 28, other 88) | 3.4% |

- The ratio rule clears 20 s (69% of blocks off -> 0%) but leaves errors at the other breakdown points:
  - 8 s: 42% -> 19%, mostly x2;
  - 34 s: 24% -> 10%, x3, x2 and x1.5.
- This fits Loop 1, where far windows broke on both sides.
- The x2/3 and x1/2 deviations do not change with the rule. Most of them are at 13 s, 31 s and 37 s, and 31 s is where the oracle itself is known to be wrong.
- The 50-386 cent rise under the ratio rule is probably the oracle's own formant side dip. The oracle is the near take through the current rule (Loop 0 post-hoc).

Decision: the next work stays on the pitch side (whitening, user's choice in Loop 1). Voicing is secondary.

## 0.7.0 Loop 1: blind listening result, the one-frame ratio rule is not adopted (investigation only)

Date: 2026-12-04

The plugin's behaviour is unchanged and the version stays 0.7.0. Setup in the next entry.

User answers (A/B revealed after all ten were in). Frames: of 468-469 in the window, those where the two rules' lags differ.

| pair | group | material | window (s) | A | B | picked | frames |
|---|---|---|---|---|---|---|---|
| 01 | worse expected | 12-02 near + follow-bass a twelfth below, snr12 | 11.5-16.5 | current | ratio | current | 14 |
| 02 | worse expected | 12-02 near + follow-bass an octave below, snr12 | 30.5-35.5 | ratio | current | current | 53 |
| 03 | identical | 12-02 far (= pair 07) | 18.0-23.0 | current | current | A | 0 |
| 04 | worse expected | 12-02 near + follow-bass a twelfth below, snr6 | 30.0-35.0 | current | ratio | ratio | 75 |
| 05 | better expected | 12-02 far | 29.5-34.5 | ratio | current | ratio | 41 |
| 06 | worse expected | 12-02 near + follow-bass an octave below, snr6 | 38.0-43.0 | ratio | current | ratio | 122 |
| 07 | better expected | 12-02 far | 18.0-23.0 | current | ratio | ratio | 81 |
| 08 | better expected | 11-29 low_u_pressed | 0.0-5.0 | ratio | current | ratio | 24 |
| 09 | no difference expected | 12-02 near (formant side dip) | 15.0-20.0 | ratio | current | current | 110 |
| 10 | better expected | 12-02 far | 5.0-10.0 | current | ratio | current | 37 (+5 voicing) |

Tallies:

- Better expected (far, low voice): ratio 3, current 1.
- Worse expected (follow-bass): ratio 2, current 2.
- No difference expected (near): current 1.
- Identical control: a preference was given, so a difference was heard where there is none.
- No pair was answered "can't tell".

The user's notes (2026-12-04):

- Many pairs broke down on both sides; some answers were picked "if anything".
- The breakdown heard: roughness or distortion, harmony pitch off or wavering, and, with the follow-bass, the bass sounding muddied.

Reading (direction item 6, fixed before listening):

- The identical control drew a preference, so the reliability of these answers is lowered.
- 3 of 4 for the ratio rule happens by chance 31% of the time (5/16) with no audible difference. 2 of 4 under the bass does not show the ratio rule worse either. Neither direction is shown.
- In every window the two rules pick a different lag in only 3-26% of frames, and their voiced/unvoiced split is the same (except 5 frames in pair 10). The breakdown heard on both sides comes mostly from what the two rules share (estimate).
- Estimate, not tested: the muddied bass may come from the shifter, which transposes the bass in the input along with the voice. No detector change would remove that.

Decision (user, 2026-12-04):

- The one-frame ratio rule is not adopted. The plugin keeps the current rule; the regression test is unchanged. `setDetectorPeriodRule` stays as a test setting.
- Next: whitening ahead of the detector (item 7 of the third survey). A separate model (Fable 5.2, as a subagent) formulates it and proposes a light, minimal implementation; this session implements and tests it.

## 0.7.0 Loop 1: blind listening setup, current period choice vs the one-frame ratio rule (investigation only)

Date: 2026-12-03

The plugin's behaviour is unchanged and the version stays 0.7.0. This entry records the setup only. Which side of each pair is which rule stays hidden until the user has answered; the result goes in a separate entry.

Tools (no parameter, DSP default or UI change):

- `SimpleChoirEngine`: test-only process-wide setting `setDetectorPeriodRule` (`current` | `ratio`), read in `prepare()`. The plugin never sets it, so it always uses the current rule.
  - ratio: the first dip with d' < 0.30 and d' <= 20 x (deepest + 0.003). The rule loop 0 tested at R = 20, cap 0.30.
- `VoxChordReplay --period-rule <current|ratio>`. The rule is printed in the run header and the machine-info text.
  - The direction asked for it in `summary.csv` as well. That file has no description line, so it is not there.

Checks:

- Release build of `VoxChordReplay` and `VoxChordProcessorTests` by the agent. The only warnings are ones already in HEAD (C4189/C4100 in `SimpleChoirDiagnostics`, C4819 from an em dash in `SimpleChoirEngine.cpp`). ctest 2/2 passed.
- Current rule unchanged: an 11-28 take at 0040 snr6 and the 12-02 far take give byte-identical WAV and trace CSV against the 486bb1c harness, with and without `--log-frames`.
- Ratio rule as specified: on every non-fallback frame its lag matches the ratio rule rebuilt from the logged dip lists (12-02 far 3060 of 3060; an 11-28 take with the octave-below bass at snr6, 879 of 879).
- Re-rendering a run's own `_in.wav` gives the same output sample for sample, apart from the extra 0.5 s tail the harness appends.

Material (all at 8 voices, character 0, dry/wet 1, Glide 0.15, spread 0, output -3 dB, frames logged; both rules on the same input):

- 12-02 far and near, and 11-29 low_u_pressed.
- The follow-bass inputs from loop 0 (the four 11-28 takes and 12-02 near) at ratios 2 and 3, SNR 6 and 12 dB.
- No live-band group: on the band material the two rules never pick a different lag (the ratio rule only differs when deepest < about 0.012, which band bleed never reaches).

Excerpts (chosen mechanically before listening; nothing is re-chosen after):

- 5 s windows on a 0.5 s step, scored by the frames where the two rules' lags differ by more than one sample. 20 ms fades, 16-bit PCM. Order and A/B sides from a fixed seed.
- 10 pairs:
  - 4 where loop 0 expects the ratio rule to sound better: far (three windows that do not overlap) and low_u_pressed;
  - 4 where it expects the ratio rule to sound worse: the best window for each follow-bass condition across the five takes;
  - 1 where it expects no audible difference: near, the formant side dip;
  - 1 identical control: the first far window, current rule on both sides.
- Differing frames per input: far 200, low_u_pressed 24, near 265. Follow-bass: octave below snr6, 13-487 per take. The other three conditions differ almost only in 12-02 near (19-208 frames); the one exception is 2 frames of one 11-28 take at a twelfth below, snr6.
- The ratio rule is on side A in 5 of the 9 test pairs. No sample clipped in the conversion.
- Listening page (answers are saved for Claude to read): https://claude.ai/artifact/F6awt8EiBCLbKCREuti19Q

Build status: Release built by the agent (`VoxChordReplay`, `VoxChordProcessorTests`). The plugin itself is unchanged.

## 0.7.0 Loop 0 follow-up: the side-dip error in near does not move the harmony pitch (investigation only)

Date: 2026-12-03

- User listening (2026-12-03): in the 12-02 near render (Glide None), no harmony pitch error is audible at 1.1-1.8 s, 16.8-17.3 s or 19.2-19.6 s.
- The previous entry's prediction ("the harmony voices come out about 2 semitones flat") was wrong.
  - In the PSOLA path, the output period is `inputPeriodSamples / currentRatio` (`PsolaShifter::placeReadyGrains`).
  - Both come from the same detected pitch: period = rate / f_detected, ratio = f_target / f_detected. f_detected cancels, so the output period is rate / f_target.
  - The cancellation lags by a block or two after a jump, because the period is slew-limited to ±8% per block.
- So a detection error changes how the input is cut into grains, not the output pitch. It moves the analysis period that guides the mark search (±0.25P) and the grain width.
- The render agrees: at 1.3, 1.6 and 17.1 s its peaks are at 132, 196, 261 and 328-331 Hz (the held C3, G3, C4, E4), not 2 semitones lower.
- Reading (estimate):
  - The 12% side-dip error stays inside the ±25% mark search, so marks can still land on the true periods.
  - The larger errors (x3, x2 and x1.5 off-axis, an octave down with the band) change what each grain contains, which fits their being heard as distortion.
- The side-dip error stays recorded, but it is not a listening problem now. The loop 0 criteria counted any error over 50 cents, which is stricter than what is audible here.

## 0.7.0 Loop 0: detector dip logging and a voice-following bass (investigation only)

Date: 2026-12-03

The plugin's behaviour is unchanged and the version stays 0.7.0. The analysis criteria (item 5 of the direction) were fixed before any rule was tried.

Tools (no parameter, DSP default or UI change):

- `SimpleChoirEngine`: two test-only process-wide settings, set only by the harness. No choice the detector makes reads them.
  - `setDetectorFrameLogging`: each analysis frame records its gate, the selected and deepest lag and value, the fallback flag, and the first 24 local minima of d' below 0.6 (parabolic lag and value).
  - `setDipProbeTrack`: a reference pitch per host block. The frame also records the lowest d' near 1/3, 1/2, 2/3, 1, 3/2, 2 and 3 times its period.
- `VoxChordReplay`:
  - `--log-frames` writes `<run>_frames.csv`.
  - `--probe-track`, `--probe-hz`, `--probe-from-clean`. With the last one, the clean run's valid raw pitch becomes the reference for the interferer run.
  - `--interferer follow-bass --bass-ratio <2|3>`: a periodic bass (8 harmonics at 1/k) playing the sung note an octave (2) or a twelfth (3) below.
    - Notes come from the clean run's valid raw pitch, quantised to the take's own tuning with a 50 ms hold.
    - The phase is continuous.
  - `--voice-synth <a|i|u>:<hz>`: the regression test's synthetic vowel.
- `tests/SyntheticSignals.h`: the regression test's vowel and bass generators, moved unchanged so the harness can use them.

Checks:

- Release build of `VoxChordReplay` and `VoxChordProcessorTests` by the agent. ctest 2/2 passed.
- The only compiler warning in the changed files is C4819 in `SimpleChoirEngine.cpp`. It comes from an em dash already in HEAD.
- Behaviour unchanged. One 11-28 take at 0040 snr6 and the 12-02 far take give byte-identical WAV and trace CSV against the 78ec98b harness, with and without `--log-frames`.

Material (all at dry/wet 1, frames logged):

- A1: the four 11-28 takes over the live-band backgrounds 0040 (SNR 6 and 12 dB) and 0128 (SNR 6). The reference is the clean run.
- A2: the 19 takes of 11-29 under the same three conditions, with the 48 kHz band segments.
  - The first run gave them the 44.1 kHz segments. The harness refused that, and the set was rerun.
- B: the 12-02 far and near takes. The reference is the 12-02 oracle pitch.
- S1: the regression test's vowels: i at 130.81 Hz, u at 146.83 Hz, a at 82.41 Hz.
- S2: the regression test's vowel a at 196 and 174.61 Hz, with an exact bass an octave below at SNR 0.
- C (held out for the decision): the four 11-28 takes and 12-02 near, with the follow-bass at ratios 2 and 3 and SNR 0, 6 and 12 dB.

Rule under test (the "ratio rule", from the third survey): take the first dip with d' <= min(cap, R * (deepest + 0.003)). The current rule takes the first dip below 0.30.

Results against the pre-registered criteria:

- Sanity check: the current rule, rebuilt from the dip lists, matches the logged lag on 146015 of 146021 non-fallback frames (99.996%).
- Window search with cap 0.30. An R is admissible only if all four criteria hold:
  1. band errors <= current + 0.2 pt;
  2. far upward-error frames <= 25% of current;
  3. near errors <= current + 0.2 pt;
  4. every S1 frame correct.

| R | band err % | far upward frames | near err % | criteria failed |
|---|---|---|---|---|
| current | 4.28 | 200 | 1.63 | |
| 4 | 5.27 | 4 | 13.80 | 1, 3 |
| 6 | 4.41 | 8 | 13.05 | 3 |
| 12 | 4.28 | 20 | 11.45 | 3 |
| 20 | 4.28 | 39 | 9.85 | 3 |
| 24 | 4.28 | 49 | 9.19 | 3 |
| 27 | 4.28 | 58 | 8.56 | 2, 3 |
| 50 | 4.28 | 126 | 2.73 | 2, 3 |

- No R is admissible, so there is no window.
- Cap 0.5 (reference only), for R from 6 to 50:
  - band errors 3.0-3.3%;
  - down errors 1886 -> 123-253 frames;
  - upward errors 36 -> 611-989 frames;
  - near still fails.
- Held-out set C at R = 20. With no window, this is for reference only. Down errors, SNR 6 + 12 pooled:
  - Bass an octave below: 16.81% -> 24.57% (+7.8 pt).
  - Bass a twelfth below: 6.25% -> 8.22% (+2.0 pt).
  - Both exceed the +1.0 pt limit, so the rule would have failed.
  - At SNR 0: 68.1% -> 75.6% and 35.0% -> 40.3%.
- S2: the current rule is correct on every frame from the 4th. The ratio rule is wrong on 168 of 169.
- The follow-bass in practice:
  - The 11-28 takes are sung 4-7 cents sharp of 440 Hz tuning, with 16-22 note changes each.
  - 12-02 near is 2 cents flat, with 103 note changes.

Distributions (not used for the decision):

- Correct frames, q = d'(T) / (min(d'(2T), d'(3T)) + 0.003):
  - band: median 1.03, 1st percentile 0.36;
  - follow-bass an octave below: median 3.3-14.8, 1st percentile 0.43-0.61.
  - A real voice keeps some margin even over an exact bass. The synthetic S2 signal keeps none: its d'(2T) is about 0.0001.
- Far upward-error frames, d'(T/n) / (d'(T) + 0.003):
  - x3: median 35 (min 5.2);
  - x2: median 54 (min 12.5).
  - On the x1.5 frames d'(2T/3) is below d'(T) (0.13-0.17). The reference may be wrong there, the known limit of the near-guided oracle.
- Far voicing drop-outs (the oracle says voiced, the detector is not periodic):

| near | drop-outs | RMS gate | deepest >= 0.25 |
|---|---|---|---|
| 8 s | 17 of 78 | 9 | 8 |
| 15 s | 18 of 83 | 12 | 6 |
| 37 s | 21 of 67 | 7 | 14 |

Post-hoc checks (not pre-registered; they do not change the result above):

- Every reference comes from the current rule, so the current rule's own errors are in it.
- On clean voice, the ratio rule changes the choice in only a few takes. In each spectrum spot check the spectrum supports the ratio rule:
  - 12-02 near: 265 of 3043 voiced frames (8.7%).
    - The current rule takes a side dip just before the period. A strong formant near 3 kHz causes it: 48000 / (144.6 - 128.5) = 2.98 kHz.
    - E4 (328 Hz; harmonics at 328, 656 ... 2622, 2947 Hz) is read as about 370 Hz.
    - Harmonic correction repairs none of these frames.
    - Main segments: 1.13-1.78 s, 16.84-17.33 s and 19.17-19.58 s.
  - 11-29 fal_i (108 frames) and register_leaps_i (110): the same side dip. The true pitch is 255-258 Hz; it is read as 275-280 Hz.
  - 11-29 low_u_pressed, low_u_far and low_i_breathy (30 frames): an octave up. The true pitch is about 100 Hz; it is read as 200 Hz.
  - No other take changes.
- On near, the ratio rule's period on every changed frame has a dip below 0.1 at twice its lag. The current choice never does. So criterion 3 failed only because the reference holds these current-rule errors.
- The rise in down errors in C does not come from the reference. Counting only frames where both rules agree on the clean run, the octave-below bass gives:
  - 15.3% -> 23.4% at R = 20;
  - 15.1% -> 32.3% at R = 12, the window centre if criterion 3 were dropped.

Conclusion:

- A one-frame ratio rule cannot tell an H1-weak voice from a voice over a bass that doubles it an octave or a twelfth below. Any R that fixes far's upward errors adds downward errors under the following bass. This holds for a real voice, not only for the synthetic signal.
- As fixed in the direction (item 5.3), loop 1 still prepares the current rule and the ratio rule side by side for blind listening, and the user decides.
  - The regression test stays unless the user adopts the rule by ear.
- New finding: the current rule also errs on clean on-axis voice, through a formant side dip just before the period (+100 to +580 cents).
  - The earlier picture of the detector's errors did not include this type.
  - It is a candidate for a check of its own (for example a dip at twice the chosen lag), to be designed separately.

12-03 same-instant comparison (near against far at the same moments of the melody):

- The vowel decides which harmonic is strongest; it raises H3.
- Singing off-axis lowers H1 relative to H3 by a steady 9-12 dB.
- No room notch is needed to explain this (an estimate).

Glide check (user, 2026-12-03):

- The far track's rack shows Glide Weak. The earlier "None" screenshot was of the near track's rack. Not a bug.

Build status:

- `VoxChordReplay` and `VoxChordProcessorTests` Release built by the agent. The plugin itself was not rebuilt or installed.

User verification pending:

- Listen to the 12-02 near render at 1.1-1.8 s, 16.8-17.3 s and 19.2-19.6 s. If the detector reads E4 as about F#4 there, the harmony voices come out about 2 semitones flat on those notes.

## 0.7.0 Off-axis singing in a quiet room: an oracle pitch test shows detection errors cause the distortion (investigation only)

Date: 2026-12-03

The plugin's behaviour is unchanged and the version stays 0.7.0. The engine gains a hook that only the replay harness sets.

Material (user, 2026-12-02; recordings kept outside the repository):

- The same melody and lyrics, sung twice to the same MIDI (90 notes, C3-A4; 48 kHz):
  - "near": straight into the mic.
  - "far": deliberately turned away from the mic. Its clip gain was raised by about 14 dB to match levels; the user heard the same distortion before the gain change.
- The voice is 246-393 Hz (the user's "A2-G3" in Yamaha naming, where C3 is middle C).
- The user's report: near barely breaks down; far breaks down clearly at 0:07-0:08, 0:20 and 0:33-0:35, and briefly elsewhere.

Implementation status (tooling):

- `SimpleChoirEngine`: `setPitchOverrideTrack (hz, voiced, count, hopSamples)`, a process-wide table read in `render()` right after `pitchDetector.processBlock()`.
  - It replaces `correctionInputPitchHz` (which drives both the PSOLA ratio and the analysis period) and, optionally, `voiced` (the voiced/unvoiced split).
  - One entry per host block, counted from the engine's last `reset()` by the new member `renderedSamples`.
  - The detector still runs unchanged. The plugin never sets the table, so it stays `nullptr` and the block is skipped.
- `VoxChordReplay`: `--pitch-track <txt>`, one line per host block, `hz` or `hz,voiced` (`hz <= 0` keeps the detector's pitch; `voiced` -1 keeps the detector's split).
- Without the option, the harness output (WAV and per-block trace) is byte-identical to before.
- No parameter, DSP default or UI change.

Investigation:

- Settings found in the project file: the far track's Stolon has Glide 0.15 (Weak, the default). The near track's Stolon has Glide 0 (None). The user believed both were None. A harness replay with `--glide 0.15` matches Waveform's far output (time-profile correlation 0.97; 0.86 with Glide 0).
- The harness reproduces both Waveform outputs (correlation 0.97 for each).
- Measure: harmonic fit = the share of 80-1500 Hz power within +/-30 cents of the harmonics of the held notes (4096-sample frames, 25 ms hop). It is reported per second.
- Detection errors in far (raw detector rows; near has essentially none):
  - upward harmonic errors: x3 3.6%, x2 1.7%, x1.5 2.1% of judged rows;
  - unvoiced rows in the middle of vowels: 22% at 8 s, 21% at 15 s, 31% at 37 s.
- Both coincide with the reported breakdowns.
- Physical picture, at 20.3 s:
  - In far, H1 is -13.9 dB relative to the strongest harmonic, against -1.7 dB in near.
  - d' at the chosen lag T/3 is 0.16-0.28, while d' at the true period T is 0.001-0.003.
  - The first-dip rule takes the first dip below the threshold and so discards a much deeper dip at T.
- Causal test (oracle pitch from the near take, aligned to far; Glide Weak; harmonic fit per second):

| second | as is | oracle pitch | oracle pitch + voicing |
|---|---|---|---|
| 8 | 0.71 | - | 0.82 |
| 15 | 0.67 | - | 0.80 |
| 20 | 0.79 | 0.88 | - |
| 34 | 0.56 | - | 0.68 (partly) |

- Not fixed at 13 s, 31 s and 33 s.
  - At 31.65-31.81 s the two takes diverge, so the near-guided oracle mis-corrects: it treats a x2 error as x1.5. This is a limit of the test.
  - Far's PSOLA marks fall back or slip more often in those seconds; not investigated further.
- User listening (2026-12-03): the breakdown in the as-is render is gone in the render with oracle pitch and voicing.
- Conclusion: the main cause of this distortion is wrong pitch and wrong voicing from the detector, not the shifter.
- Remedies that fixed band bleed (a raised threshold, the sub-multiple check) would make these upward errors worse. The removed 0.6.8 rule (d'(tau) >= 0.15 and d'(2tau or 3tau) <= 0.01) matches these frames; it is untested here.
- Open:
  - Why H1 drops by 10-30 dB when singing off-axis. An idealized cardioid proximity effect explains about 5-8 dB of the H1-to-H3 change.
  - The user's screenshot of "Glide None" matches the near track's Stolon (Spread 81%, Digital), and both racks are named "New Rack". Pending the user's check of the far track's rack. No path in the editor code lets the display differ from the parameter.

Build status:

- `VoxChordReplay` Release built by the agent. The plugin itself was not rebuilt or installed.

User verification pending:

- In Waveform, open the rack on track 1 (far). Expected: Glide Weak, Spread 55%, Type Bright. If it shows None, the display and the parameter disagree.

## GitHub repository renamed to Stolon

Date: 2026-12-01

User decision (2026-12-01): rename the GitHub repository only. The local folder stays `C:\dev\VST_Dev\VoxChord`, because the working session runs inside it and Claude's memory is stored per folder path. It can be renamed later, for example at the post-beta refactor.

- `zawazawako/VoxChord` -> `zawazawako/Stolon` (`gh repo rename`). GitHub answers the old URLs with 301 redirects; checked for the repository page and for a 0.7.0 release asset. So the link in the README inside the published 0.7.0 ZIPs still works. The redirect breaks if a new repository named VoxChord is ever created under the account.
- The release page is now https://github.com/zawazawako/Stolon/releases/tag/v0.7.0.
- Local `origin` points to `https://github.com/zawazawako/Stolon.git`.
- `README.md`: the source link points to the new name. `BUILDING.md`: the example folder for the repository is `Stolon`, noting that any folder name works.
- Unchanged: internal names (CMake target `VoxChord`, `VoxChord_artefacts`, class names), the Standalone settings file `VoxChord.settings`, and the plugin codes.

## 0.7.0 Published as a public beta

Date: 2026-12-01

- `main` fast-forwarded to 21d34f1 and pushed. The annotated tag `v0.7.0` is on that commit.
- GitHub pre-release "Stolon 0.7.0 beta": https://github.com/zawazawako/VoxChord/releases/tag/v0.7.0
  - Assets: `Stolon-v0.7.0-beta-Windows-Standalone.zip`, `Stolon-v0.7.0-beta-Windows-VST3.zip`, `SHA256SUMS.txt`, from `release/v0.7.0/`.
  - Body: `RELEASE_NOTES.md` without its heading.
- Check: all three assets were downloaded again from the release, and both ZIPs match `SHA256SUMS.txt`. The downloaded `SHA256SUMS.txt` is identical to the local one.
- From now on, fixes are 0.7.x. The first item is the distortion found in a quiet environment (see the entry below).

## 0.7.0 User check before publishing

Date: 2026-12-01

Builds checked: the 0.7.0 packages of 5309483. On the dev machine the VST3 went to `%LOCALAPPDATA%\Programs\Common\VST3` for Waveform; it replaced 0.6.2, which was moved to `release/installed-backup/`. The test machine was installed from the USB folder `Stolon-0.7.0-test` with `install.ps1`.

User report:

- Both Tracktion Waveform (dev machine, Windows 11) and Ableton Live 12 (test machine, Windows 10) list Stolon under the developer name Halican DSP.
- The test machine's existing Live Set opened as it was.
- Pitch and the CPU meter were normal.
- The Standalone app ran on both machines.

New finding (not fixed in 0.7.0): during the test, the user reproduced one case of distortion in a quiet environment, probably from a pitch detection error. The user decided to publish 0.7.0 as it is and to investigate this after publication (0.7.x). The conditions and a recording are to be collected for that investigation.

## 0.7.0 Developer name "Halican DSP" and the beta packages

Date: 2026-12-01

User decision (2026-12-01): the developer (vendor) name is `Halican DSP`, shared with the sister product Spora. The name comes from Sweet Trip's album *Halica*; a web search found no other company or product using it. The version stays 0.7.0 because nothing has been published yet.

Changes:

- `CMakeLists.txt`: `COMPANY_NAME "Stolon"` -> `"Halican DSP"`. The manufacturer code `Vxcd`, plugin code `VxC1`, product name and parameter IDs are unchanged.
- `scripts/package-beta.ps1`: the default version is 0.7.0, and the script also refuses binaries whose CompanyName is not `Halican DSP`.
- `SPEC.md`: the header and build version (still 0.6.2) now say 0.7.0, the document split lists `BUILDING.md`, and a baseline line records the vendor name as display-only.

Verification:

- Release and Debug EXE and VST3: CompanyName `Halican DSP`, ProductName `Stolon` (`Stolon_dbg` in Debug), FileVersion 0.7.0. `moduleinfo.json` shows Vendor `Halican DSP`.
- The VST3 class IDs in `moduleinfo.json` are identical to the distributed 0.6.1 bundle, so hosts treat it as the same plugin and saved projects still load.
- VST3 SDK validator (extensive) 537 / 0 (`build/stolon-070-halican-release-sdkvalidator.log`). pluginval strictness 10 SUCCESS in 25 sections (`build/stolon-070-halican-release-pluginval.log`).
- Packages: `release/v0.7.0/Stolon-v0.7.0-beta-Windows-Standalone.zip` and `-VST3.zip` with `SHA256SUMS.txt`. Each contains the binary, `README.md`, `RELEASE_NOTES.md`, `LICENSE` and `THIRD_PARTY_NOTICES.md`. Both ZIPs were expanded, and their binaries are byte-identical to the Release build.

Build status (agent): Release 177 warnings, Debug 180, all pre-existing. ctest 2/2 in Release (22 s) and Debug (115 s).

User check: after a plug-in rescan, the host lists Stolon under Halican DSP. If a host still shows the old name, its plug-in cache needs a full rescan.

Open before publishing: merge to main, tag `v0.7.0` and upload the ZIPs (on the user's instruction). Spora's vendor name is changed in its own repository.

## 0.7.0 First public beta version and the user documents

Date: 2026-12-01

User decisions (2026-12-01):

- The public pre-release is 0.7.0, marked beta, and stays 0.7.0 until it is published. Fixes after publication become 0.7.x; 1.0.0 is for the first stable release.
- README is for users only and kept minimal: no development history, no internal figures, no developer information. Developer information moves to a new `BUILDING.md`.
- No Japanese README in the repository; the distribution page will carry a short Japanese description and a feedback form.
- Remove "Updating from VoxChord": earlier builds were never distributed.

Changes:

- `CMakeLists.txt`: version 0.7.0.
- `README.md` rewritten (162 -> 70 lines):
  - an opening sentence that leads with what Stolon is;
  - status and requirements (beta 0.7.0, Windows 10/11 64-bit, an audio interface recommended);
  - install, with the SmartScreen note for the unsigned Standalone;
  - getting started, separately for the Standalone and the VST3 (host-neutral wording, the mono-input point);
  - a controls table and short Standalone MIDI mapping steps;
  - limitations (one sung line, range A1-A4, loud surroundings);
  - tested environments, license (with "no warranty") and a link to `BUILDING.md`.
- `BUILDING.md` (new): dependencies, build, outputs, static runtime, Debug naming, tests and the replay harness, and the document split.
- `RELEASE_NOTES.md`: a short first-public-beta note.

Build status (agent): Release 177 warnings, Debug 180, all pre-existing (C4819 encoding, SimpleChoirDiagnostics, JUCE C4459). ctest 2/2 in Release (20 s) and Debug (103 s). Both binaries report FileVersion 0.7.0.

Open before publishing:

- The developer (company) name shown in hosts, to be shared with Spora.
- Packaging.

## 0.6.13 Remove the High Quality switch: the harmony always uses PSOLA

Date: 2026-12-01

Direction: `directions/2026-12-01-remove-engine-switch.md`.

User decision (2026-12-01): option (b). The goal is to add no unneeded user-visible settings.

- The switch comes off the screen.
- The parameter stays only for state compatibility and is ignored.
- The Classic harmony code is deleted in the user's post-beta refactor.

Basis: Classic's measured weaknesses (28-30% amplitude modulation on vibrato, formants that move with the ratio, a break near ratio 0.25, a level about 7 dB lower), and PSOLA has been the default since 0.4.0. Classic's shorter latency for high voices was not kept as a reason, given the 0.6.12 decision to release with the current latency.

Changes:

- `VoxChordAudioProcessor::getPsolaEnabled()` always returns `true`; the unused parameter pointer is removed.
- `psolaEnabled`: ID, type, name and default unchanged; now `withAutomatable (false)`.
- Editor: the `High Quality` toggle is removed (declaration, attachment, layout). The header's second row holds Mono Out only; no other control moved.
- The Classic windowed harmony path stays in the code, unreachable. The Auto Tune lead keeps its window shifter.
- Tests:
  - The Classic cases of `pitchRatioRange` became "psolaEnabled off still gives the PSOLA result": key C#1 at 69.3 Hz with the reported ratio 0.13.
  - The automatable check now expects `inputSource` and `psolaEnabled` to be non-automatable.
  - Labels that said Classic now say psolaEnabled off.
- Harness usage text: `--hq` is ignored, so `--cpu-matrix` row c08 measures the same engine as c03.
- SPEC: Parameters (`psolaEnabled`) and Engine Modes. README: the engine switch, the Classic level note and the engine wording in Latency are removed.
- Version 0.6.13.

Verification:

- Screen: plugin window only, via the device-free `VoxChordProcessorTests --ui-preview` (`scratchpad/ui-check-01-before.png`, `ui-check-02-after.png`).
  - The toggle is gone, Auto Tune and Mono Out stand aligned in the toggle column, and PANIC and the other panels are unchanged.
  - No overlap or clipping.
- Default output: harness on 5 recordings with the band at 0040 snr6 gives output WAVs byte-identical to 0.6.11 (10 of 10).
- VST3 SDK validator 537 / 0. pluginval strictness 10 SUCCESS (25 sections).

Build status (agent):

- Release: 177 warnings (incremental), all pre-existing. ctest 2/2 (20 s).
- Debug: 180 warnings (incremental). Apart from C4819 encoding, the only one is the pre-existing JUCE C4459. ctest 2/2 (76 s).

User check: none needed for sound (the default engine is unchanged). Open an older Live Set that had High Quality off; it now plays with PSOLA.

## 0.6.12 Static MSVC runtime

Date: 2026-12-01

User decisions (2026-12-01):

- Adopt the static runtime.
- Release as a public beta with the current harmony latency (23.7 ms at 44.1 kHz). Shortening it towards about 10 ms needs a new synthesis approach and is a research topic after the beta.
- Not taken: a live/recording checkbox (it adds a user-visible setting, and the need is not shown; the user recorded in Waveform and heard no offset between dry and harmony), and the small floor/right-half changes (16-20 ms at best). The README will explain how to align the harmony with a track delay in a DAW.

Changes:

- `CMakeLists.txt`: `set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")` before any target is created.
- SPEC Build Configuration describes it.
- Version 0.6.12.

Verification:

- `dumpbin /dependents`: `Stolon.exe` and `Stolon.vst3` import 19 DLLs, all Windows system DLLs. No `MSVCP140` / `VCRUNTIME140` remain.
- Sizes: 7.76 MB and 7.59 MB.
- VST3 SDK validator: 537 passed / 0 failed (`build/stolon-0612-release-sdkvalidator.log`).
- pluginval, strictness 10: SUCCESS in all 25 sections (`build/stolon-0612-release-pluginval.log`).
- Audio: the 0.6.11 trial build with the same setting gave byte-identical harness output (entry below).

Build status (agent, Visual Studio 18 bundled CMake, full rebuild after reconfigure):

- Release: 191 warnings. Debug: 184.
- The 2 extra in each are C4819 encoding warnings in JUCE's `juce_CharacterFunctions.cpp`. None come from Stolon's sources.
- ctest 2/2 in Release (21 s) and Debug (75 s). Tests are faster with the static runtime.

## 0.6.11 Pre-release checks: plug-in validators, the C++ runtime dependency, and a static-runtime trial (investigation only)

Date: 2026-11-30

No source or build setting changed in the repository.

Plug-in validation (0.6.11 Release VST3, `build/`):

- VST3 SDK validator (extensive): 537 passed, 0 failed (`build/stolon-0611-release-sdkvalidator.log`).
- pluginval, strictness 10, in process: SUCCESS in all 25 test sections, including parameter fuzzing (`build/stolon-0611-release-pluginval.log`).
- The last run before this was 0.6.2.

Runtime dependency:

- `dumpbin /dependents` shows that the Release `Stolon.exe` and `Stolon.vst3` import `MSVCP140.dll`, `VCRUNTIME140.dll` and `VCRUNTIME140_1.dll` (the Visual C++ Redistributable), besides Windows DLLs.
- These are not part of a clean Windows install, so on a PC without the Redistributable neither the Standalone nor the VST3 would load.
- No clean machine was available: Windows 11 Home has no Windows Sandbox.

Static-runtime trial:

- Setup: a separate folder `build-mt/` configured with `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded$<$<CONFIG:Debug>:Debug>`; Release build of the VST3, Standalone, both test targets and the replay harness.
- Dependencies: no C++ runtime DLL remains. 19 imports, all Windows system DLLs, including the UCRT `api-ms-win-crt-*` set.
- Size: `Stolon.exe` 7.38 -> 7.76 MB, `Stolon.vst3` 7.02 -> 7.59 MB.
- Tests: ctest 2/2. The processor tests give the same 97 PASS lines, in the same order, as the dynamic build.
- Validators: VST3 SDK validator 537 / 0; pluginval strictness 10 SUCCESS (25 sections).
- Sound: the harness on three recordings (`low_u_pressed`, `fal_a`, `cv_sa`) with the band at 0040 snr6 gives byte-identical output WAVs and traces from both builds (12 of 12 files).

Decisions pending with the user:

- Adopt the static runtime in `CMakeLists.txt` (recommended), or ship the dynamic build with instructions to install the Redistributable.
- Release packaging waits for this decision and for the README / release-notes update.

## 0.6.11 User check and equivalence at ordinary ratios (investigation only)

Date: 2026-11-30

No plugin source changed. The version stays 0.6.11. SPEC Harmony DSP: the outdated line "Pitch ratio is clamped to 0.25-8.0" now names the per-engine clamps.

- User check: Standalone on the dev machine, the user singing falsetto. The two-octave downshift limit is gone.
- Equivalence: all 2026-11-30 voice-only recordings were run through the 0.6.11 harness with the band at 0040 snr6 and the default chord (D3 G3 B3, so every ratio is above 0.25). That is 17 takes, both the clean and the band output.
  - All 34 output WAVs are byte-identical to the 0.6.10 runs.
  - The change only acts on ratios below 0.25.

## 0.6.11 One ratio clamp per engine: High Quality reaches keys more than two octaves below the voice

Date: 2026-11-30

Direction: `directions/2026-11-30-pitch-ratio-clamp.md`. User decision: option A.

Cause (entry below): `getPitchRatioForNote` clamped the ratio to the Classic range (0.25-8) before the PSOLA path applied its own 1/16-8 clamp. So since 0.3.6 the deep-downshift fix had never taken effect.

The cause, generalised:

- One limit was defined in two places, and the shared helper upstream silently overrode the engine-specific design downstream.
- The 0.3.6 fix was checked on the shifter alone, never from key to output pitch.
- The diagnostics looked at the Classic range, not at the ratio actually used.

Changes:

- `getPitchRatioForNote` returns the unclamped ratio (1.0 when no pitch is detected, as before).
- Each engine clamps once where the ratio is used: Classic `targetRatio` 0.25-8 (unchanged), PSOLA `psolaTargetRatios` 1/16-8.
  - The Character pitch offset is now applied to the true ratio before that single clamp. Before, it was applied to the already clamped one.
  - This only differs when a ratio sits at a clamp edge with a Character offset.
- Diagnostics follow the active engine:
  - `representativePitchRatioClamped` is the ratio that engine uses.
  - `ratioClampHitCount` counts ratios outside that engine's range.
- Regression test `pitchRatioRange`: the whole processor, a 523 Hz harmonic voice, one held key, and the wet output's pitch measured by autocorrelation.
  - High Quality at ratios 0.53 / 0.26 / 0.19 / 0.13 (44.1 kHz), and 0.13 at 48 kHz: the output must be within 50 cents of the key, and the reported ratio must be the one used.
  - Classic at ratio 0.53: the same two checks. At ratio 0.13 the reported ratio must stay at 0.25.
  - On 0.6.10 the two High Quality cases below 0.25 would output about 131 Hz and fail.
  - Classic's output pitch at its 0.25 floor is not checked. At that ratio the window shifter's output repeats every second period, and the autocorrelation read it as 65.5 Hz, an octave below the clamped 130.8 Hz (the D1 behaviour from 0.3.0; the Classic path is unchanged).
- SPEC:
  - Engine Modes: the clamp history, plus a note that below ratio 0.5 the 1-period PSOLA grains leave gaps, so deep downshifts are pulse-like in timbre.
  - Pitch State: the meaning of the two diagnostics.
- Version 0.6.11.

Verification (harness, Release, HQ default; falsetto `fal_a`; wet output pitch per note by autocorrelation):

| key | version | voice C3 (262 Hz) | voice G3 (392 Hz) | voice C4 (523 Hz) |
|---|---|---|---|---|
| C#1 (69.3 Hz) | 0.6.10 | 69.3 | 99.8 | 129.7 |
| C#1 (69.3 Hz) | 0.6.11 | 69.3 | 69.3 | 69.3 |
| G1 (98.0 Hz) | 0.6.10 | 98.0 | 99.8 | 129.7 |
| G1 (98.0 Hz) | 0.6.11 | 98.0 | 98.0 | 98.0 |
| C#2 (138.6 Hz) | both | 138.7 | 138.7 | 138.7 |

Latency and CPU: unchanged (only the ratio values change).

Build status (agent, Visual Studio 18 bundled CMake):

- Release: incremental build, 179 warnings. Apart from C4819 encoding, all are pre-existing (SimpleChoirDiagnostics, JUCE C4459).
- Release ctest 2/2 (43 s).
- Debug:
  - Build with the engine change: 182 warnings (unchanged).
  - After the final test edit: 0 new warnings.
  - ctest 2/2 (205 s).

User checks pending:

- Listen to `StolonFieldData\replay\20261130\listen-0611\` (wet only, falsetto voice, one held key). Compare `voiceC4_keyCs1_0.6.10.wav` (stuck near 131 Hz) with `_0.6.11.wav` (69 Hz), and the same for keyG1 and voiceG3.
- Is the timbre of the deep notes usable? Below ratio 0.5 the PSOLA grains leave gaps, so they are expected to sound pulse-like.
- On the test machine with the female singer: a high voice with very low keys.

## 0.6.10 Test-machine check, and harmony stuck two octaves below a high voice (investigation only)

Date: 2026-11-30

No plugin source changed. The version stays 0.6.10.

User check on the test machine (the show laptop: Ableton Live 12, UR22C ASIO, 44.1 kHz / 128; installed from the USB bundle `Stolon-0.6.10-test`):

- Quiet background: no harmony breakdown.
- CPU: holding harmony notes while singing used to add about 30% CPU; it now adds about 2%. The show-machine CPU question, open since 0.6.2, is answered by the user's measurement in Live.
- Loud music from a speaker behind the singer: no problem.
- With a female singer: when she sang high and the key was very low (for example C#1), the harmony did not reach the key's pitch.

Investigation:

- Cause found in the code: `getPitchRatioForNote` clamps the ratio to `0.25..8` (the Classic range). The PSOLA path is meant to get its wider `1/16..8` clamp.
  - `psolaTargetRatios = jlimit (psolaMinPitchRatio, psolaMaxPitchRatio, rawTargetRatio)`.
  - But `rawTargetRatio` is already the clamped result of `getPitchRatioForNote`, so the PSOLA clamp never acts.
- History:
  - The D1 diagnostics (0.3.0-0.3.1) found that targets more than two octaves below the input were clamped.
  - 0.3.6 (bb0e161) added the wider PSOLA clamp "so the D1 low-MIDI failure is actually fixed in PSOLA mode". SPEC still says deep downshifts below 0.25 reach pitch.
  - The early clamp in `getPitchRatioForNote` (since ac2634f, 2026-05) cancels it. The fix was checked on the shifter alone, never from MIDI note to output pitch.
- Measurement:
  - Harness, HQ (PSOLA) default; falsetto take `fal_a`; one held key; wet only; output pitch by autocorrelation over each note.

| key | input | wanted ratio | output |
|---|---|---|---|
| C#1 (69.3 Hz) | C3 (262 Hz) | 0.264 | 69.3 Hz (right) |
| C#1 (69.3 Hz) | G3 (392 Hz) | 0.177 | 99.8 Hz (input x 0.255) |
| C#1 (69.3 Hz) | C4 (523 Hz) | 0.132 | 129.7 Hz (input x 0.248) |
| G1 (98.0 Hz) | C4 (523 Hz) | 0.187 | 129.7 Hz (input x 0.248) |
| C#2 (138.6 Hz) | C3 / G3 / C4 | 0.53 / 0.35 / 0.27 | 138.7 Hz (right) |

- Whenever the key is more than two octaves below the voice, the harmony stops at exactly two octaves below the voice.
- A singer at C4 (Live naming) with a bass note below C2 hits this at once. It concerns female and high voices more than low male voices.
- The D1 diagnostics hid it.
  - `representativePitchRatioClamped` and the clamp-hit counter use the Classic range even in PSOLA mode.
  - So they report the clamp as expected behaviour rather than as the PSOLA ratio actually used.

Decision pending with the user: how to fix it.

## 0.6.10 Remove the 0.6.8 dip-evidence correction; support voices from A1 up

Date: 2026-11-30

User decisions (2026-11-30):

- Keep the 120 Hz detector high-pass.
- Support low voices from A1 (110 Hz, Live naming) up. G1 is a known limitation.
- Remove the 0.6.8 correction, which compensated a side effect of the high-pass after the fact (root-cause check and margins in the 0.6.8 entries below).
- The user's Standalone check of 0.6.9 (sustained "a") found no problem.

Changes:

- `SimpleChoirEngine`: harmonic correction is back to the 0.6.7 rule.
  - Removed: `hasLongerPeriodEvidence`, `evidenceMinSelectedDip`, `evidenceMaxLongerDip`, the evidence bypass of the new-note exemption and of the confirmation frame, and the change to the unlock counter.
  - Against 0.6.7 (ca8ae02), the engine differs only by the 0.6.9 PSOLA mark diagnostics.
- Regression test: the fading-3rd-harmonic note now runs at 110 Hz only (A1 must keep its pitch). The 98 / 100.5 Hz cases, which go an octave up without the correction, were removed.
- SPEC, Pitch Detector:
  - The dip-evidence sentence was removed.
  - A "Supported low range" item was added: the mechanism (d'(T/2) is about 2 × the odd-harmonic share), the high-pass attenuation, the measured margins, the 0.40 margin rule and the trade-off with band bleed.
- README Limitations: the supported vocal range A1-A4, with the G1 note.
- Version 0.6.10.

Verification:

- The C++ harness ran all 2026-11-30 recordings: voice only (far takes at +24 dB) and the band at 0040 snr6, 0128 snr6 and 0040 snr12. That is 104 trace files and 1,011,318 blocks.
- raw, corrected and driven pitch, confidence, voiced, harmonic-correction mode, gate, periodic and tracker state are identical to the 0.6.7 runs in every block.
- So the low_u_pressed G1 note again goes an octave up for its last 0.25 s, as documented.

Build status (agent, Visual Studio 18 bundled CMake):

- Release: 189 warnings, Debug: 182, both unchanged. Apart from C4819 encoding, all are pre-existing (SimpleChoirDiagnostics, JUCE).
- ctest 2/2 in Release (43 s) and Debug (194 s).

User check: none needed beyond normal use. Sound changes only at G1, where the 0.6.8 behaviour is gone.

## 0.6.9 Blind listening: the correlation mark rule is preferred on every affected voice (investigation only)

Date: 2026-11-30

No plugin source changed. The version stays 0.6.9.

Setup:

- Artifact page with 10 blind pairs (https://claude.ai/artifact/1yBoew7wTUx27baTcZYBwe, private), built from `StolonFieldData\replay\20261130\listen-069\`.
- Each pair is wet only (harness default chord D3 G3 B3), 3-4 s, with A/B assignment balanced.
- Comparison: `--psola-marks peak` (0.6.8) against `correlation` (0.6.9).
- The item names were hidden until the answers were in.

Result (user, headphones):

| group | 0.6.9 chosen | 0.6.8 chosen | can't tell |
|---|---|---|---|
| voices with mark slips (7): sustained a E2 / F2 / F#2, a E2 normal, breathy i A1, i chest C3, falsetto i C4 | 7 | 0 | 0 |
| controls without slips but with marks on a different peak (2): i E2, u E2 | 1 (i E2) | 0 | 1 (u E2) |
| identical control (1) | - | - | 1 (correct) |

Reading:

- 7 of 7 for the correlation rule; by chance this would happen with p = 1/128 ≈ 0.008.
- The identical control was judged identical.
- Moving marks to a different but consistent peak (the controls) was not heard as worse.
- One listener, small sample.

Still open:

- The user's check of the Release Standalone with a sustained "a" at E2-G2.
- The slight residue heard in the narrow-search render, to be checked with a chord close to the voice.
- Removing the 0.6.8 correction.

## 0.6.9 PSOLA analysis marks chosen by period correlation

Date: 2026-11-30

Direction: `directions/2026-11-30-psola-mark-correlation.md`.

User decisions (2026-11-30):

- After the explainer and a comprehension quiz, the user chose option D (consistency with the previous period).
- Search range ±0.25 period.
- Handle mark drift on long notes, and add regression tests.
- Keep the 120 Hz detector high-pass and support from A1 up (see the G1 entries below). The 0.6.8 correction is to be removed in a separate iteration.

Changes (PSOLA analysis marks only; synthesis, grain width, guide, latency, detector and MIDI are unchanged):

- `PsolaShifter::finalizeAnalysisMarksUpTo`:
  - Candidates: the tallest 4 local maxima of the 700 Hz guide inside (previous mark + P) ± 0.25 P.
  - Choice: the candidate whose preceding period of raw input (`L = round(P)`) best correlates with the period preceding the previous mark.
  - Re-anchoring: if the tallest candidate is at least 1.25x taller than that one, the tallest is taken instead.
  - Fallback: without a previous mark or a candidate, or with a best correlation below 0.5, the strongest guide value is taken (the old rule).
  - Only past samples are compared, so marks become final at the same time as before.
- Basis of the constants (replica on the 2026-11-30 recordings, 106 take × note cells):
  - 4 candidates: same result as no limit, while 2 left two cells above 2% slips. In unvoiced stretches up to 92 guide maxima fell in one window, so the limit also bounds the cost.
  - 0.5: steady voiced marks had a best correlation of 0.93 or more at the 1st percentile.
  - 1.25 (added during implementation):
    - Correlation alone kept 7.9% of steady marks more than 0.15 P away from the strongest-peak marks, where that rule was stable. Several notes sat on a minor peak throughout.
    - 1.25 cut this to 2.4% (near-equal peaks only); 1.5 left 3.6%.
    - Slips stayed under 2% in every cell either way.
  - A free correlation search over every position (the first form of D) also gave no slips. But its marks wandered up to 0.15 P within a note and had no fixed reference, so the choice is restricted to guide peaks.
- Test setting `setPsolaMarkRule` (`correlation` default, `highestPeak` = the 0.6.8 rule), read in `PsolaShifter::prepare()`; `VoxChordReplay --psola-marks <peak|correlation>`.
- Diagnostics:
  - Per-shifter counts of marks, fallbacks and slips (more than 0.1 P from the prediction).
  - Voice slot 0's counts are copied to `PitchState` and the processor atomics.
  - The harness trace gains the columns `psola_marks,psola_fallbacks,psola_slips`, and `summary.csv` gains `psolaMarks,psolaFallbackPct,psolaSlipPct`.
- Version 0.6.9. SPEC: Engine Modes (PSOLA analysis marks) and Processor Regression Tests.

Regression test (`psolaMarkChecks`, 44.1 and 48 kHz):

- Synthetic voices: a glottal pulse train with vibrato, jitter, shimmer and breath noise through three formant resonators.
  - 5 standard vowels at G1-G4, every 3 semitones.
  - 48 "hard a" variants at G1-G3: first formant 750/850 Hz, bandwidth 40/60/90 Hz, two pulse shapes, both polarities. These reproduce the near-equal peaks of the recorded "a".
- Results (Release):
  - Correlation rule: 0 of 497 signals above 2% (worst 1.4% / 1.0%).
  - Strongest-peak rule on the same hard-a signals: 54 / 51 above 2%. The test therefore sees the fault.
  - The default is `correlation`.

Recordings (C++ harness, Release, voice only, wet, harness default chord; take × note cells; marks on steady blocks, meaning gate open and pitch within 100 cents of the note median):

| rule | cells > 2% slips | worst | mean |
|---|---|---|---|
| peak (0.6.8) | 11 | 15.4% (sustained a F2) | 1.04% |
| correlation (0.6.9) | 0 | 1.6% | 0.11% |

- `--psola-marks peak` reproduces 0.6.8 exactly: the wet renders of the sustained a E2 / F2 / F#2 / A2 are sample-identical to the 0.6.8 harness renders in `listen-longa`.
- The C++ peak-rule values match the JavaScript replica cell for cell. Examples: sustained a F2 15.4%, F#2 10.3%, D2 7.3%, E2 6.3%; low_i_breathy A1 7.0%; fal_i C4 4.3%.
- Counting all blocks of each note, correlation has 4 cells above 2% (worst 3.0%). Those slips are fallbacks in unvoiced or transitional blocks, where both rules behave the same.

CPU (`--timing`, low_u_normal G1-E2, 48 kHz / 128, dev machine):

| run | peak | correlation |
|---|---|---|
| offline, 3 repeats × 3 alternated runs: mean per block | 73.5-76.0 us | 77.0-80.1 us |
| offline: load | 2.76-2.85% | 2.89-3.00% |
| realtime pacing × 2 each: mean per block | 309-312 us | 327-328 us |
| realtime pacing: load | 11.6-11.7% | 12.3% |
| realtime pacing: max block | 1371-2009 us | 1507-1991 us |

- The max block varies more between runs of the same rule than between rules (OS preemption).
- The cost (about +17 us per block when paced, all 8 shifters) is small enough that sharing the analysis across voices was not needed.

Latency: unchanged (the mark finalization condition and the latency formula are untouched).

Build status (agent, Visual Studio 18 bundled CMake):

- Release: full build 189 warnings, and an incremental rebuild 19 warnings. All are pre-existing (SimpleChoirDiagnostics, JUCE, C4819); none come from the changed files.
- Debug:
  - Full build: 182 warnings (unchanged).
  - Incremental rebuild after re-anchoring: 12 warnings, all pre-existing (C4819 encoding, JUCE C4459).
- ctest 2/2 in Release (44 s) and Debug (202 s). The new mark test adds about 100 s to the Debug run.

Listening (user, pending):

- `StolonFieldData\replay\20261130\listen-069\`: 9 blind pairs plus 1 identical control, wet only. The key is in `key\`.
  - Material: sustained a E2 / F2 / F#2, a E2 (low_a_normal), i chest C3, breathy i A1, falsetto i C4.
  - Controls: i and u at E2, which have no slips under either rule but whose output waveforms differ (difference +3.6 / −4.9 dB), because the marks sit on a different but consistent peak.
- Release Standalone / VST3 0.6.9 in `build\VoxChord_artefacts\Release\`: sustained "a" at E2-G2 in the Standalone.

Not done here:

- Sharing the analysis across the 8 voices (not needed for cost).
- Checking the slight residue the user heard in the narrow-search render with a chord close to the voice.
- The 0.6.8 correction removal.

## 0.6.8 PSOLA mark hopping on every recording, and candidate mark rules (investigation only)

Date: 2026-11-30

No plugin source changed. The version stays 0.6.8.

User listening of the A/B renders in the next entry:

- `_current` reproduces the Standalone distortion.
- `_narrow-search` removes most of it, and a little remains.
- So the distortion comes from the shifter's analysis marks, not from detection.

Mark-slip map (the replica from the next entry, every 2026-11-29 recording except the far takes, plus the eight sustained "a" takes):

- The material splits into 106 take × note cells.
- Slip: the mark lies more than 0.1 P from the prediction, counted on steady stretches.
- With the current rule, 14 cells exceed 2%. Besides "a", the list includes:
  - register_leaps_i C3 (chest) 12.9%;
  - low_i_breathy A1 7.0%;
  - fal_i C4 4.3%;
  - register_leaps_i C4 3.8%;
  - low_i_pressed C2 2.5%;
  - low_i_breathy G1 2.2%;
  - fal_i G4 2.0%.

| rule | cells > 2% | worst | mean |
|---|---|---|---|
| current: highest guide peak within ±P/4 | 14 | 15.4% | 1.00% |
| A: highest guide peak within ±0.15 P | 4 | 4.7% | 0.30% |
| B: guide = 2nd-order low-pass at 1.5 f0, ±P/4 | 6 | 13.6% | 0.48% |
| C: nearest local peak to the prediction, switch only if another is 1.25x higher, ±0.15 P | 0 | 1.9% | 0.14% |
| D: position maximising normalised correlation with the previous mark's period (raw input), ±0.15 P | 0 | 1.2% | 0.05% |

- B creates new slips where the fundamental is weak (low_i_normal C2 13.6%, register_leaps_i G2 7.0%). After the low-pass, the 2nd harmonic still leaves two peaks.
- Small jitter (RMS of offsets within 0.1 P) is about 1-2.5 samples in every rule. D lowers the mean over all cells from 3.3 to 2.3 samples.
- All eight PSOLA shifters receive the same input and pitch (`SimpleChoirEngine.cpp`, the shifter loop), so the analysis marks are computed eight times.
  - For D, the estimated cost is 27k multiply-adds per mark at 160 Hz and 86k at 90 Hz.
  - Done once per voice, that could reach 30-40% of the 44.1 kHz / 128 budget in the heaviest block at low pitch.
  - Shared analysis would cut it to a few percent.
  - Not measured.
- Explainer for the user, covering the PSOLA principle, the two abstract causes and these options: https://claude.ai/artifact/JX22YzjdQZcXParWFs8L3L (private).

Decision pending with the user: blind A/B of C and D in temporary builds, then the choice.

## 0.6.8 A 110 Hz cutoff, the lowest affected note, and the "a" distortion as PSOLA mark hopping (investigation only)

Date: 2026-11-30

No plugin source changed. One line was edited temporarily for an A/B render and then reverted. The rebuilt harness reproduces the earlier output byte for byte.

High-pass at 110 Hz (same replica and material as the next entry; threshold 0.30):

- low_u_pressed G1: 0 of 37 frames are an octave up (24 with 120 Hz).
- Voice only, octave-up frames by note:
  - 120 Hz: G1 29 (low_u_pressed 24, low_u_far 5) and G2 1.
  - 110 Hz: G1 2 (low_u_far) and G2 1.
  - 100 Hz: G2 1.
  - The G2 frame is one transient in register_leaps_a, present at every cutoff.
  - No octave-up frame at A1 (110 Hz) or above, at any cutoff.
- With the band. Each cell is too low / unvoiced, all takes:

| condition | 100 Hz | 110 Hz | 120 Hz (shipped) |
|---|---|---|---|
| 0040 snr6 | 4.56 / 13.83 | 3.69 / 15.33 | 2.76 / 17.13 |
| 0128 snr6 | 4.07 / 21.88 | 4.02 / 23.01 | 3.90 / 24.55 |
| 0040 snr12 | 0.10 / 1.63 | 0.05 / 1.95 | 0.04 / 2.42 |

- Falsetto too low at 0040 snr6: 15.57 / 13.07 / 9.92%. The 2026-11-28 takes (44.1 kHz) at 0040 snr6: 7.0 / 3.6 / 1.6%.

Sustained "a" (user report: Standalone on the dev machine, distortion at about E2-G2, not with other vowels):

- Re-exported takes, one note each from D2 to A2, about 7 s, 48 kHz.
- In the 0.6.8 harness every take is detected correctly throughout:
  - no gate drop, no harmonic correction and no pitch jump;
  - d' at the half period 0.70 or more;
  - no output clipping.
- So the distortion does not come from detection.
- PSOLA analysis marks, from a replica of `finalizeAnalysisMarksUpTo`:
  - The guide signal is a one-pole 700 Hz low-pass. The peak is searched within ±P/4 around the previous mark + P.
  - Only steady stretches are counted (gate open, pitch within 100 cents of the note median).
  - A slip means the chosen peak lies more than 0.1 P from the predicted position.

| take | slips | | take | slips |
|---|---|---|---|---|
| a D2 | 7.3% | | a G2 | 0.6% |
| a D#2 | 4.4% | | a G#2 | 0% |
| a E2 | 6.3% | | a A2 | 0% |
| a F2 | 15.4% | | low_a_normal C2 / D2 / E2 | 0.6 / 0.5 / 4.8% |
| a F#2 | 10.3% | | low_i_normal, low_u_normal C2-E2 | 0.3-1.3% |
| register_leaps_a G2 | 10.3% | | register_leaps_i G2 | 0% |

- The slips alternate by about ±0.2 P. For example, F2 gives +55, −56, +58, −56 samples at P = 282. This is one cycle of the first formant (about 850 Hz). Two peaks of nearly equal height lie inside the search window, and the mark hops between them.
- Reading (a hypothesis, to be confirmed by listening):
  - In "a" the first formant (700-900 Hz) sits near the guide's 700 Hz cutoff. A one-pole filter lowers it by only about 3-4 dB, so the guide keeps a second peak about 0.2 P from the glottal one.
  - In i and u the first formant is near 300 Hz (about 2 f0), so its other peak lies outside ±P/4.
  - Grains taken at hopping marks are misaligned by about 1 ms, which would be heard as roughness.
- Replica variants:
  - A search of ±0.15 P removes every slip in the "a" takes; i and u are unchanged.
  - A guide at 400 or 250 Hz only moves the slips to other notes.
- A/B render from a temporary build with a ±0.15 P search (reverted):
  - Files: `listen-longa\a_<note>_current.wav` and `a_<note>_narrow-search.wav`, wet only, harness default chord, for E2, F2, F#2 and A2.
  - A2, which has no slips, is identical in both (difference −109 dB). The others differ.

User check pending:

- Does `_current` reproduce the Standalone distortion?
- Does `_narrow-search` remove it?

## 0.6.8 Root-cause check: the low-voice octave-up error comes from the 120 Hz detector high-pass (investigation only)

Date: 2026-11-30

No plugin source changed. The version stays 0.6.8.

Question, from a review of the process with the user: is the natural-voice error that 0.6.8 corrects a side effect of the 0.6.5 high-pass?

Method:

- A raw YIN replica at 48 kHz in JavaScript, without the tracker.
  - It copies `detectPitchYin`: lag range, CMNDF, candidate rule, fallback and interpolation. The RMS gate reads the unfiltered frame.
  - At the shipped setting (high-pass 120 Hz, threshold 0.30) it matches the C++ raw pitch within 5 cents on all 24,421 voiced, scored frames of the 2026-11-30 recordings.
- High-pass cutoffs: none, 80, 100 and 120 Hz (4th-order Butterworth). Candidate thresholds: 0.25 and 0.30.
- Material: the 2026-11-30 recordings.
  - Voice only, with the far takes at +24 dB.
  - With the live band at 0040 snr6, 0128 snr6 and 0040 snr12, using the harness input WAVs.
  - Truth as in the 0.6.8 entry.

Results:

- low_u_pressed, 2.40-2.80 s (G1): 24 of 37 frames are an octave up with 120 Hz. None are with no filter, 80 Hz or 100 Hz. With 120 Hz the chosen dip is the half period at d' 0.22-0.30. Without the filter the true period is chosen, at d' 0.00-0.06.
- Voice only, all takes, threshold 0.30:
  - Too-high frames: 0.12% with 120 Hz (low notes 0.26%, far takes 0.18%), and 0.00% at 100 Hz or below.
  - Unvoiced: 0.78-0.83% for every cutoff.
- With the band, threshold 0.30. Each cell is too low / unvoiced, in % of scored frames, all takes:

| condition | no filter | 80 Hz | 100 Hz | 120 Hz (shipped) |
|---|---|---|---|---|
| 0040 snr6 | 10.06 / 18.01 | 7.64 / 13.72 | 4.56 / 13.83 | 2.76 / 17.13 |
| 0128 snr6 | 3.92 / 26.95 | 4.14 / 20.75 | 4.07 / 21.88 | 3.90 / 24.55 |
| 0040 snr12 | 1.30 / 1.27 | 0.88 / 1.20 | 0.10 / 1.63 | 0.04 / 2.42 |

- 100 Hz against 120 Hz, with the band:
  - Errors rise. Falsetto too low goes from 9.9 to 15.6% and leaps from 1.1 to 4.3% (0040 snr6).
  - Dry drops fall. Unvoiced low notes go from 27.1 to 20.9% (0040 snr6) and from 36.9 to 32.4% (0128 snr6).
- On the 2026-11-28 takes (44.1 kHz, a singer at 145-210 Hz, earlier sweep at threshold 0.30), 0040 snr6 is too low on 7.0% of frames with 100 Hz, against 1.6% with 120 Hz.
- Threshold 0.25 gives the same picture, with more octave-down errors under the band.

Reading:

- The error that 0.6.8 corrects is caused by the 0.6.5 high-pass. The 4th-order 120 Hz filter lowers a 98-101 Hz fundamental by about 7-8 dB. With the 3rd harmonic weak, the half-period dip then passes 0.30. Without the filter, or with one at 100 Hz or below, the same frames are correct.
- 0.6.8 therefore repairs a side effect of an earlier fix.
- The conflict underneath: a fixed high-pass cannot tell the band's bass from a low male voice's own fundamental, because both sit around 80-120 Hz.
  - A higher cutoff protects against the bass (octave-down errors).
  - A lower cutoff protects the low voice (octave-up errors and dry drops).
- Decision pending with the user: keep 0.6.8, revert it, or change the high-pass. Nothing is changed here.

Also opened (user field report, 2026-11-30):

- In the Standalone on the dev machine, a sustained "a" at about E2-G2 distorts, probably through a detection error. Other vowels did not reproduce it.
- Recordings: 7 of the 8 files in `inbox\20261130-longa` (D#2-A2) exported as digital silence, so a re-export has been requested.
- The D2 take is clean in the 0.6.8 harness: no pitch jumps, no correction, no clipping.
- Existing recordings of "a" at E2, D2 and G2 keep d' at the half period at 0.81 or more, far from the 0.30 threshold. Two other causes remain open:
  - level, because "a" is the loudest vowel;
  - PSOLA pitch-mark placement.
- The 120 Hz high-pass barely touches 147-220 Hz, so it is not involved there.

## 0.6.8 Dip evidence in harmonic correction, from the voice recordings (stage 3)

Date: 2026-11-30

Direction: `directions/2026-11-30-harmonic-dip-evidence.md`.

Recordings (user, dev machine, Waveform stems, SM58, 48 kHz 16-bit; kept outside the repo):

- Low male voice, notes G1 A1 C2 E2 D2 (Live naming; the user's range, E1 was not reachable; order as sung): i and u, each normal / far (15-20 cm) / pressed / breathy, plus a normal. Leaps A1-A2-A1 and C2-G2-C2 on i and u.
- Falsetto C3 G3 C4 E4 G4 on a/i/u. Register leaps on a and i: C3 (chest) - C4 (falsetto) - C3 and G2 - G3 - G2. The first figure was sung an octave above the plan (C2-C3-C2); the spectrum confirms it (odd harmonics of C2 30 dB or more below the even ones).
- Consonants sa/ta/ha, four times each on about E2.
- Not recorded: fry, breathy and vibrato falsetto, falsetto leaps, a free phrase. The room track exported as digital silence.
- The far takes peak at -41/-44 dBFS and stay below the -45 dBFS RMS gate: unvoiced in the plugin as recorded. They were also run with input gain +24 dB.
- Truth for scoring: the planned note of each bar (note changes are found from the metronome grid; 0.15 s after onsets and 0.2-0.4 s around leaps are not scored). Errors are octave or twelfth classes (350-cent windows).
- Band mixes: the live 0:40 and 1:28 segments resampled to 48 kHz (windowed sinc; level and a 1 kHz sine check unchanged), SNR 6 and 12 dB.

0.6.7 results (four settings; harmony = confirmed pitch more than 350 cents off with the gate open):

| material | condition | raw errors | harmony wrong S on / S off / H on | dry while singing S / H | gate toggles/s S / H |
|---|---|---|---|---|---|
| low | voice only | 0.26% | 0.27 / 0.27 / 0.27% | 0.44 / 0.32% | 0.12 / 0.06 |
| low | 0040 snr6 | 0.13% | 0.08 / 0.08 / 0.08% | 27.11 / 16.65% | 4.88 / 1.58 |
| low | 0128 snr6 | 0.36% | 0.26 / 0.25 / 0.26% | 36.91 / 27.60% | 5.11 / 2.14 |
| low | 0040 snr12 | 0.18% | 0.24 / 0.23 / 0.24% | 4.64 / 1.77% | 1.73 / 0.44 |
| low far +24 dB | voice only | 0.19% | 0.18 / 0.18 / 0.18% | 3.88 / 3.74% | 0.24 / 0.17 |
| leaps | voice only | 0.02% | 0.02 / 0.02 / 0.02% | 0.07 / 0.05% | 0.03 / 0.03 |
| leaps | 0040 snr6 | 1.35% | 1.81 / 1.43 / 1.81% | 14.32 / 3.85% | 4.92 / 1.10 |
| leaps | 0128 snr6 | 2.25% | 2.91 / 1.92 / 2.91% | 23.32 / 10.60% | 6.81 / 1.86 |
| leaps | 0040 snr12 | 0.04% | 0.04 / 0.04 / 0.04% | 0.49 / 0.00% | 0.28 / 0.00 |
| falsetto | voice only | 0.00% | 0.00 / 0.00 / 0.00% | 0.77 / 0.77% | 0.19 / 0.19 |
| falsetto | 0040 snr6 | 10.75% | 11.74 / 11.20 / 11.74% | 7.52 / 3.43% | 2.59 / 0.72 |
| falsetto | 0128 snr6 | 17.60% | 14.73 / 17.62 / 14.73% | 11.07 / 4.35% | 3.88 / 0.98 |
| falsetto | 0040 snr12 | 0.21% | 0.18 / 0.26 / 0.18% | 1.28 / 1.00% | 0.41 / 0.14 |
| consonants | voice only | 0.00% | 0.00 / 0.00 / 0.00% | 0.66 / 0.66% | 0.12 / 0.12 |
| consonants | 0040 snr6 | 6.66% | 3.79 / 5.10 / 4.32% | 4.72 / 0.72% | 2.49 / 0.38 |
| consonants | 0128 snr6 | 5.91% | 3.41 / 4.51 / 3.57% | 7.32 / 1.35% | 4.16 / 0.23 |
| consonants | 0040 snr12 | 0.00% | 0.00 / 0.00 / 0.00% | 0.69 / 0.69% | 0.12 / 0.12 |

- Harmonic correction helps on the consonant takes and on falsetto at 0128 with the band, and costs a little on the leaps and on falsetto at 0040 (both with the band). Voice only it never acted.
- Hysteresis cuts dry drops and gate toggles strongly with the band; harmony errors are the same or slightly higher (consonants 0040: 3.79 -> 4.32%).

- Voice only, one natural-harmonic error: low_u_pressed, first note (G1, about 101 Hz), its last 0.25 s (2.51-2.76 s) detected at 201 Hz; 24 frames, harmony wrong on 25. Harmonic correction did not catch it in either setting.
  - Spectrum of that part: the 101 Hz fundamental is the strongest component; the 3rd harmonic fell from -5 dB (early in the note) to -14 dB. The detector high-pass lowers 101 Hz by about 7 dB.
  - CMNDF: 0.22-0.30 at the chosen lag (201 Hz), just below the 0.30 candidate threshold, and 0.0006-0.005 at twice the lag.
  - Why correction missed it: confidence is 1 - (deepest d' in range), here the 2x dip, so 0.998; the new-note exemption (more than 350 cents at confidence >= 0.9) applied.
- Everything else voice-only was correct: no errors on the falsetto, consonants, breathy or (with +24 dB) far takes, nor in the steady parts of the leaps.
- With the band at SNR 6, falsetto has 11-18% raw errors (octave and twelfth below: band-induced, out of scope beyond preprocessing). The male low notes drop to unvoiced in 27-37% of sung frames (hysteresis: 17-28%). At SNR 12 both are below 1.3%.

Stage 3 design (offline replica of the tracker, extended with the rule options; at 48 kHz it matched the C++ runs block for block, apart from one frame where a raw 79.99 Hz is stored as 80.00 in the CSV):

- Feature separation, frames with d' >= 0.15 at the chosen lag: the natural-voice octave-up frames had d' 0.0006-0.005 near twice the lag; correct frames never went below 0.0183 with band bleed (5530 frames) or 0.147 voice-only (228 frames).
- Tried and rejected:
  - Selected-dip confidence (1 - d' at the chosen lag) for the new-note exemption and the unlock: fixed the voice-only error (23 of 24 frames) but raised falsetto band errors 11.76 -> 16.08% (0040 snr6) and 14.67 -> 21.59% (0128 snr6).
  - A history-free period rule (take 2x / 3x the lag when d' there is <= 0.01 and the chosen dip is >= 0.15): no breaks on any recorded or synthetic set, but it failed the existing regression test "voice 196/174 Hz over a bass an octave below" at every rate (built and tested as a first 0.6.8). The synthetic voice and bass are perfectly periodic, so d' at twice the lag is near 0; the live band never got that low only because of drums and noise. From one frame's dips, "voice + bass an octave below" and "low voice with a weak 3rd harmonic" look the same.
- Adopted: the same dip evidence inside harmonic correction, where the reference (previous agreeing pitch) must already be the longer period. With evidence for the raw/2 (raw/3) candidate, the frame is not treated as a new note, needs no second confirmation frame, and does not count towards the unlock.
  - Replica: fixes all 24 voice-only error frames; every other set (recordings with the band in 3 conditions, the four 11-28 takes with the band, synthetic stress and vowels) is identical to 0.6.7. Same with looser 0.10/0.02 and 0.10/0.05 (those also fix 5 frames of the far takes at +24 dB). 0.15/0.01 kept as measured.
  - Not fixed: errors present from a note's start (no reference), such as the synthetic stress cases.

C++ verification (0.6.8 Release harness against the 0.6.7 runs; harmony = confirmed pitch more than 350 cents off with the gate open):

| set | harmony wrong (blocks) 0.6.7 -> 0.6.8 | fixed / broken |
|---|---|---|
| recordings, voice only (18 takes + 2 far at +24 dB) | 122 -> 22 | 100 / 0 |
| recordings + band 0040 snr6 | 2747 -> 2747 | 0 / 0 |
| recordings + band 0128 snr6 | 3466 -> 3466 | 0 / 0 |
| recordings + band 0040 snr12 | 131 -> 131 | 0 / 0 |
| 11-28 takes, voice only | 0 -> 0 | 0 / 0 |
| 11-28 takes + band 0040 snr6 / 0128 snr6 / 0040 snr12 | 132 / 152 / 8 -> same | 0 / 0 |
| synthetic stress | 7914 -> 7914 | 0 / 0 |
| synthetic vowels | 0 -> 0 | 0 / 0 |

- Raw detection is identical to 0.6.7 in every run; only the harmony pitch changes.
- The replica with the adopted rule matches the 0.6.8 runs block for block, except where a confidence of exactly 0.75 or a raw 80 Hz is rounded in the CSV; the same blocks differ when replaying 0.6.7.
- Still wrong voice-only:
  - low_u_far (+24 dB), end of the G1 note, 5 frames (about 50 ms). Same mechanism, but its first two frames had d' 0.015 and 0.012 at twice the lag, so the jump passed as a new note and became the reference. A limit of 0.02 would fix it and changes nothing else in this data. It was not taken because 0.02 is at the lowest correct-band value (0.018).
  - register_leaps_a: one transient frame.
- Listening files (harness default chord, voice only): `StolonFieldData/replay/20261130/listen-068/low_u_pressed_0.6.7.wav` and `_0.6.8.wav`, error at 2.51-2.76 s.

Regression tests: all pass in Debug and Release (ctest 2/2).

- New: a low note whose 3rd harmonic falls from -5 to -14 dB mid-note (levels as measured), at 98 / 100.5 / 110 Hz and at 44.1 and 48 kHz. It must keep its confirmed pitch on 95% or more of confident blocks.
- In 0.6.7 the 98 and 100.5 Hz notes go an octave up after the drop (checked with the 0.6.7 harness on the same signal).
- The existing "voice over a bass an octave below" checks pass.

Build: Debug and Release succeeded (agent, Visual Studio 18 bundled CMake). Not checked by ear.

- Debug warnings: 182 (same as 0.6.7).
- Release was incremental. Its 19 warnings are all pre-existing ones (SimpleChoirDiagnostics, JUCE, the em dash in SimpleChoirEngine.cpp); none come from the changed code.

## 0.6.7 Pitch tracking on two axes: no jump guard, no median

Date: 2026-11-29

Direction: `directions/2026-11-29-tracker-two-axes.md`.

Changes (detector post-processing and the PSOLA gate only; YIN, high-pass, thresholds, shifters and MIDI unchanged):

- Axis A, periodic state (drives the gate): `single` (default, confidence >= 0.75 and RMS >= -45 dBFS on every frame) or `hysteresis` (on at 0.75, off below 0.55). Process-wide test setting, not a user parameter.
- Axis B, tracker (drives the pitch): idle / tracking / holding.
  - The first valid frame of a run sets the confirmed pitch directly; while tracking it is smoothed 0.7.
  - An invalid frame moves to holding: the pitch is kept, the continuity history is cleared.
  - 100 ms after the last valid frame everything is cleared.
- Removed: the jump guard, the 5-frame median, and the stable pitch as a reference. `displayStablePitchHz` is display only.
- Harmonic correction keeps its rules. Its reference is now the raw pitch of a frame that agreed within 80 cents with the previous frame, both with no correction proposed, within the current run.
  - Found while testing: the first rule, "the latest frame without correction", let the first error frame (still waiting for its second confirmation frame) become the reference. Correction then never fired; "on" and "off" gave identical runs.
- The PSOLA gate reads `voiced` (periodic and not idle); the engine-side 0.75/0.55 hysteresis is gone.
- Diagnostics in `PitchState` and the harness CSV: `periodic`, `track_state`, `selected_dip`, d' near τ/2, 2τ, 3τ and near the confirmed pitch's lag. Harness options `--gate`, `--harmonic-correction`. The harness `gate` column is now `voiced`.
- Regression tests added: synthetic female vowels (a/i/u, 262/523/784 Hz); leaps 220 -> 330/440 Hz (no gate drop on confident frames, new note within 100 ms); reset after 250 ms of silence (idle, next note starts at its own pitch); defaults.
- SPEC: Pitch State, Pitch Detector post-processing, PSOLA gate. Fixed the statement that the harmony ratio pitch is median-filtered.

Replay (4 takes; harmony pitch against each build's voice-only run; S = single gate, H = hysteresis; on/off = harmonic correction):

| condition | build | wrong > 350 c, all singing | wrong > 350 c, gate open | gate toggles/s | dry drops while singing (n / ms) | rests with gate on | HC fixed / broke |
|---|---|---|---|---|---|---|---|
| voice only | 0.6.6 | 0% | 0% | 1.84 | 0 | 0% | 0/0 |
| voice only | 0.6.7 S / H | 0% | 0% | 1.61 / 1.57 | 0 | 0% | 0/0 |
| 0040 snr6 | 0.6.6 | 2.40% | 1.33% | 6.46 | 68 / 3483 | 46.2% | 13/0 |
| 0040 snr6 | 0.6.7 S on | 2.75% | 1.67% | 4.35 | 65 / 3297 | 52.5% | 10/2 |
| 0040 snr6 | 0.6.7 S off | 3.37% | 2.03% (replica) | 4.35 | 65 / 3297 | 52.5% | - |
| 0040 snr6 | 0.6.7 H on | 2.74% | 2.51% | 1.93 | 21 / 1219 | 57.8% | 10/2 |
| 0040 snr12 | 0.6.6 | 0.13% | - | 4.60 | 29 / 685 | 30.3% | 0/0 |
| 0040 snr12 | 0.6.7 S on | 0.22% | 0.09% (replica) | 3.30 | 25 / 615 | 35.2% | 0/0 |
| 0128 snr6 | 0.6.6 | 3.88% | 1.49% | 9.06 | 116 / 5863 | 17.7% | 29/7 |
| 0128 snr6 | 0.6.7 S on | 4.31% | 2.11% | 6.14 | 71 / 4772 | 21.8% | 20/1 |
| 0128 snr6 | 0.6.7 S off | 5.45% | 3.25% (replica) | 6.14 | 71 / 4772 | 21.8% | - |
| 0128 snr6 | 0.6.7 H on | 4.39% | 3.48% | 3.41 | 32 / 2635 | 36.7% | 20/1 |

- Gate toggles and dry drops fall: by a third with `single`, by two thirds with `hysteresis`.
- With the band, more frames of wrong-pitch harmony play with the gate open (1.33 -> 1.67%, 1.49 -> 2.11%). 0.6.6's guard dropped some wrong frames to dry. `hysteresis` adds errors while holding (gate open on a held wrong pitch), so `single` stays the default.
- Rests with the gate on rise (the bass during rests). Low priority as before.
- Onset recovery (median time from a phrase start until the harmony pitch is within 100 cents): 23 ms in both builds on 0040 snr6, 35 -> 23 ms on 0128 snr6.
- Reference rules for harmonic correction were compared with an offline replica of the tracker. The replica reproduces the C++ runs block for block (driven pitch and gate, 3842/3842 blocks in all checked runs). Gate-open wrong %, 0040 snr6 / 0128 snr6 / 0040 snr12:
  - latest frame without a proposed correction: 2.18 / 2.33 / 0.18;
  - two agreeing frames (adopted): 1.67 / 2.11 / 0.09;
  - median of three: 2.18 / 2.33 / 0.18;
  - correction off: 2.03 / 3.25 / 0.09.
  - Keeping the reference across short gaps, or gliding instead of re-initialising after a gap, did not help consistently.
- Synthetic leaps (fifth, octave, minor third): 0 gate drops on confident frames. In 0.6.6 the gate switched 8 / 12 times on the fifth / octave.
- CPU, back to back on the same take (Release, 44.1 kHz / 128): 0.6.6 mean 93.4 us per block (3.22%), YIN blocks 235 us; 0.6.7 84.9 us (2.92%), YIN blocks 209 us. Within noise; not slower.

Stage 2, synthetic stress material (formant vowels, male i/u at 98/131/147 Hz, female a/i at 262/392/523 Hz, 0.6 s each; `scratchpad/stress`):

- No errors with:
  - the fundamental at 0.25x;
  - period-to-period amplitude alternation of 15% and 30%;
  - noise at SNR 15 and 10 dB;
  - vibrato of ±100 cents.
- Odd harmonics at 0.5x: no octave errors. At 0.3x and below: octave-up errors on male i/u and female a. At 0.1x, all four voices.
- Harmonics that are not multiples of 3 at 0.5x: no twelfth errors. At 0.3x and below: twelfth-up errors.
- In every case the error starts with the note and stays. Harmonic correction never fired: it has no correct reference to pull toward.

Stage 3, can the YIN dips separate these errors from correct frames? (Single-frame rule: take raw/2 or raw/3 when the longer period's dip is deeper than the chosen dip by delta.)

- Chosen dip minus the dip at 2τ:
  - octave-up errors: up to 0.200;
  - correct frames with the band: up to 0.233 (the bass-an-octave-below case, which has the same shape with the opposite answer).
- The rule at delta 0.15 fixed 303 octave and 183 twelfth error frames but broke 10 correct band frames. At 0.25 it broke none but fixed only 60 twelfth frames.
- No rule implemented. The material has no mid-note errors that a previous-pitch hint could use. The rule waits for the user's recordings (low male i/u in several voice types, falsetto, register leaps).

Build status: Debug and Release build succeeded (agent, Visual Studio bundled CMake). Full-build warnings 182 Debug / 189 Release, unchanged; none in the changed files. `ctest -C Debug` and `ctest -C Release`: 2/2 passed.

User verification pending:

- Release VST3/Standalone (`build/VoxChord_artefacts/Release/`):
  - normal singing, with and without loud music behind;
  - leaps and phrase starts;
  - consonants (s, t, h) staying natural.
- The gate rule and harmonic correction can only be switched in the harness. Their comparison needs a blind test from harness renders.

## 0.6.6 Blind listening: with heavy band bleed, better detection is not audible (investigation only)

Date: 2026-11-29

No plugin source changed; version stays 0.6.6.

Findings from the replay logs and a synthetic test:

- Synthetic leaps (formant vowel, voice only; 0.6.4 and 0.6.6 give the same result). In the 350 ms after the leap the gate switched:
  - 8 times on a fifth (46 ms dry in total);
  - 12 times on an octave (70 ms dry);
  - 2 times on a minor third (one dip at low confidence).
  - Cause: the jump guard compares the 5-frame median with the stable pitch, and the stable pitch moves only 20% per accepted frame.
  - The four real takes contain no such in-phrase leap (0 events in 45 s of voice-only audio).
- One-frame errors while singing (0.6.6, SNR 6):
  - 10 in 0040 and 11 in 0128; none on voice only. All were about one octave below the voice.
  - The guard rejected none of them: a single outlier does not move the 5-frame median, and harmonic correction needs two frames in a row.
  - The harmony pitch (`correctionInputPitchHz`, updated before both) moved −800 to −900 cents every time.
- Guard rejections while singing (0.6.6):
  - of a correct pitch: 13 (0040) and 89 (0128);
  - of a wrong pitch: 0 and 9.
  - For comparison, 0.6.4 on 0040: 132 correct, 98 wrong.
- Dry drops while singing (gate off while the voice-only run is voiced), by cause:
  - confidence 0.55-0.75: 62 (0040) and 64 (0128). The detector returns unvoiced below 0.75, so the PSOLA gate's 0.55 off threshold never acts.
  - jump guard: 5 and 50;
  - confidence below 0.55 or RMS gate: 1 and 2.
- SPEC says the harmony ratio uses the median-filtered pitch; the code uses the pitch before the median. To be fixed with the next SPEC change.

Prototype A/B:

- Temporary edits to `SimpleChoirEngine` and the harness, reverted afterwards. The rebuilt Debug harness reproduces 0.6.6 exactly.
- Versions:
  - (1) 0.6.6;
  - (2) detector fed the voice-only signal, shifters fed voice + band;
  - (3) 0.6.6 with the harmony pitch held for one frame on an octave or twelfth jump.

| segment | version | harmony pitch > 350 c off | errors of 1-5 blocks | gate toggles/s |
|---|---|---|---|---|
| 0040 | (1) | 2.48% | 14 | 6.46 |
| 0040 | (2) | 0% | 0 | 2.69 |
| 0040 | (3) | 0.92% | 4 | 6.46 |
| 0128 | (1) | 4.12% | 17 | 9.06 |
| 0128 | (2) | 0% | 0 | 2.69 |
| 0128 | (3) | 3.02% | 6 | 9.06 |

Blind listening by the user:

- Artifact page with 14 pairs of 4 s wet-only excerpts from the same six spots; A/B random.
- (1) vs (2): picked (2) 3 times, (1) 3 times, "can't tell" 0.
- (1) vs (3): picked (3) 0, (1) 1, "can't tell" 5.
- Identical controls: "can't tell" 1, a difference heard 1.

Reading:

- At SNR 6 dB the shifted band bleed dominates what is heard. Even perfect detection gave no consistent preference, and the one-frame hold was not audible.
- Detection-side work against band bleed (one-frame hold, mid-band candidate check, HMM) is not pursued for now.
- The sample is small: 6 pairs per comparison, one listener.

Open: whether the gate flicker on in-phrase leaps and at phrase onsets is audible without heavy bleed. The user will check by singing leaps in the Standalone.

## 0.6.6 User check on the dev machine, and a corrected reading of the 0128 gate toggles (investigation only)

Date: 2026-11-29

No plugin source changed; version stays 0.6.6. This corrects the "Reading" of the 0128 toggle regression in the 0.6.5 entry. The numbers there are right; the mechanism is different.

User check (Release Standalone 0.6.6, dev machine, user report):

- A loud Bluetooth speaker played music behind the singer to stand in for the band. No breakdown in a short check.
- Range, sung on purpose, note names as in the plugin keyboard and Ableton Live (middle C = C3): C1 to A4 gave no problem. From B4 the voice no longer seemed to be detected.
  - B4 is 987.8 Hz, above the 900 Hz ceiling. A4 (880 Hz) is the highest semitone inside the range. The observation matches the spec.
  - C1 to D#1 (65.4-77.8 Hz) lie below the 80 Hz floor. There the detector can only report unvoiced (the harmony passes the dry voice) or the octave above (the harmony sounds an octave below the key). Which of the two happened was not checked.
- 96 kHz: no problem. The user notes that live use at 96 kHz is unlikely.
- The user could not tell from the 0.6.5 entry when the 0128 toggles would happen. That led to the re-analysis below.

Re-analysis of the 0128 toggles (replay logs from the 0.6.5/0.6.6 runs, 4 takes, SNR 6; a gate-off counts when the clean take is voiced at that block):

| condition | build | gate-offs at confidence >= 0.75: within 0.35 s after a rest | same, mid-phrase | gate-offs at low confidence or RMS | rest blocks voiced |
|---|---|---|---|---|---|
| 0128 | 0.6.4 | 10 | 1 | 81 | 296 / 6028 (4.9%) |
| 0128 | 0.6.6 | 52 | 0 | 69 | 1064 / 6024 (17.7%) |
| 0040 | 0.6.4 | 37 | 84 | 61 | 2340 / 6028 |
| 0040 | 0.6.6 | 5 | 2 | 65 | 2784 / 6024 |

Mechanism (block logs plus a code reading):

- During a rest the band's bass (about 82 Hz, E2 in scientific naming) passes the voicing test more often than in 0.6.4. It fills the 5-frame median and sets the stable pitch.
- The median history is not cleared when the 100 ms hold expires. This was already so in 0.6.4.
- The singer's next note is more than 350 cents away from the bass. `shouldAcceptCandidate` accepts a jump only on the second frame in a row at confidence >= 0.9. Each accepted frame moves the stable pitch only 20% of the way (log domain), so the next frame is again a jump.
- About 7 to 8 accepts are needed before the stable pitch comes within 350 cents. Meanwhile voiced alternates every hop for about 0.2 s, and the PSOLA gate switches between harmony and dry every 11.6 ms.
- Examples: `normal` 4.79-4.97 s and `quiet` 5.67-5.87 s of `bg0128-snr6/bg_snr6.wav`. The raw pitch is correct there (confidence 0.81-0.99).
- The harmony's input pitch (`correctionInputPitchHz`) is updated before the jump guard and already follows the sung note. Only the gate drops.
- The earlier reading (stable pitch settled an octave low mid-phrase, then the return to T is rejected) does not match: no high-confidence gate-off on 0128 happens mid-phrase.

When to expect it live: the band's bass is loud in the vocal mic during a rest of at least about 0.1 s, keys are held when the next phrase starts, and the first note is more than about a minor third from the bass note. The expected symptom is a fluttering or partly dry harmony for the first 0.2 s of the phrase, not a wrong pitch. Whether it is audible is for listening to decide.

Candidate follow-ups (not implemented, need the user's decision):

- (a) Clear the median history and the jump counter when the hold expires, so a new phrase does not inherit the rest's pitch. Narrowest; covers the two examples above.
- (b) When a jump is confirmed, set the stable pitch to the new value instead of smoothing 20% per frame. This removes the alternation everywhere, but a confirmed wrong-octave jump would also move the harmonic-correction reference at once.
- (c) The 0.6.5 proposal: keep voiced on a rejected jump. Not preferred now: it hides the gate drop without fixing the stale state.

## 0.6.6 The detector decimates at 88.2 kHz and above

Date: 2026-11-29

Direction: `directions/2026-11-29-detector-decimation-high-rates.md`.

Why: the frame (2048) and hop (512) are fixed in samples. At 96 kHz the frame was 21.3 ms, and the overlap at the 80 Hz lag was 848 samples, shorter than one period. At 192 kHz the maximum lag was clamped at 2046, which put the real floor near 94 Hz. Every 0.6.5 constant was measured at 44.1 kHz.

Changes (detector only):

- Decimation factor: the smallest power of two with host rate / factor < 80 kHz. That gives 1 at 44.1/48/64 kHz, 2 at 88.2/96, 4 at 176.4/192 and 8 at 352.8/384.
- `analysisRateHz = host rate / factor` sets the lag range, the lag-to-Hz conversion and the 120 Hz high-pass coefficients.
- When decimating, an anti-alias low-pass is applied first: 4th-order Butterworth at 0.25 x the analysis rate (12 kHz at 96 kHz), double-precision state.
- The frame and hop count analysis-rate samples: at 96 kHz, 42.7 ms and 10.7 ms, as at 48 kHz. The 100 ms hold still counts host samples, including the ones decimation drops.
- `VoxChordReplay` (test tool): the YIN-block classification of `--timing` uses the hop in host samples (512 x factor).
- Version 0.6.6.

Regression tests: `detectorRobustness()` now runs its 7 checks at 44.1, 88.2, 96 and 192 kHz (28 checks, all pass).

- Against the 0.6.5 detector (source temporarily stashed), the 4 checks at 192 kHz fail: the three low male vowels and the 85 Hz tone.
- At 88.2/96 kHz the steady synthetic signals pass even with 0.6.5. The real-voice replay below shows the difference there.

Replay harness (final pitch). Setup: the 4 takes, the MIDI clip, wet, live band segments. For 96 kHz the takes and band segments were resampled from 44.1 kHz with a windowed-sinc resampler, kept outside the repository. Values are means of the 4 takes.

| run | voiced% | gate toggles/s | octave flips/s | dev > 900 cents |
|---|---|---|---|---|
| clean, 44.1 kHz 0.6.5 / 96 kHz 0.6.5 / 96 kHz 0.6.6 | 88.8 / 88.5 / 88.9 | 2.38 / 2.82 / 2.18 | 0.00 / 0.17 / 0.00 | - |
| 0040 snr6 | 79.7 / 82.3 / 78.4 | 4.93 / 14.09 / 5.90 | 1.21 / 3.46 / 1.07 | 1.3% / 2.2% / 1.3% |
| 0040 snr12 | 87.7 / 87.9 / 86.9 | 2.69 / 7.73 / 3.66 | 0.04 / 0.42 / 0.10 | 0.05% / 0.18% / 0.04% |
| 0128 snr6 | 70.6 / 75.9 / 71.4 | 8.51 / 21.61 / 8.44 | 1.04 / 3.17 / 1.07 | 1.3% / 2.8% / 1.2% |

- At 96 kHz the detector now behaves like 44.1 kHz. For reference, 0.6.4 at 96 kHz: 21.6 toggles/s and 33.5% dev > 900 on 0040 snr6.
- At 44.1 kHz, 0.6.6 is identical to 0.6.5: `VoxChordReplay --compare` reports identical traces and summaries for all 4 takes x 0040/0128 snr6.

CPU (`--timing`, `normal` take, clean, 3 repeats, dev machine, unpaced):

| | mean per block | p99 | load | YIN blocks / mean |
|---|---|---|---|---|
| 96 kHz, 0.6.5 | 64.5 us | 234 us | 4.84% | 3657 / 166 us |
| 96 kHz, 0.6.6 | 57.2 us | 217 us | 4.29% | 1863 / 166 us |
| 44.1 kHz, 0.6.4 | 64.5 us | 212 us | 2.22% | 1719 / 161 us |
| 44.1 kHz, 0.6.6 | 65.5 us | 217 us | 2.26% | 1719 / 163 us |

- At 96 kHz YIN runs half as often, at the same cost per analysis. The 0.6.5/0.6.6 high-pass and gate buffer cost nothing measurable at 44.1 kHz.

Latency:

- The wet latency is unchanged.
- At 88.2 kHz and above, the detector now reacts like at 44.1/48 kHz (42.7 ms frame instead of 21.3 ms at 96 kHz). That earlier speed came from a window shorter than YIN's own rule.

Build status:

- Debug and Release builds succeeded (agent). Release: 189 warnings, unchanged, none in the changed files.
- ctest 2/2 passed in Debug and Release.

User verification pending:

- If the live rig runs at 88.2/96 kHz: listen for the same behaviour as at 44.1/48 kHz.

## 0.6.5 Detector-only high-pass (120 Hz) and a separate candidate threshold (0.30)

Date: 2026-11-29

Direction: `directions/2026-11-29-detector-highpass-candidate-threshold.md`.

Changes (detector only; the PSOLA, Classic, dry, Lead Tune and output paths are unchanged):

- The detector's input copy passes through a 4th-order Butterworth high-pass at 120 Hz: two RBJ biquads, Q 0.5411961 / 1.3065630, double-precision state. Coefficients are set in `prepare()`.
- The RMS gate (-45 dBFS) reads a new unfiltered ring buffer, so the high-pass cannot gate a low voice. Memory: +8 KB, allocated before playback.
- Voicing and candidate choice are separate decisions:
  - `confidence = 1 - min d'` over the search range, and voiced needs `confidence >= 0.75`. This is the same voicing decision as before: a dip below 0.25 existed exactly when the old rule voiced.
  - The period is the first dip below `candidateThreshold = 0.30`, descended to its local minimum. The fallback and parabolic interpolation are unchanged.
- `yinThreshold` is removed. Version 0.6.5 (CMakeLists, README).

Basis for the constants (raw YIN, mean of the 4 takes, scratchpad scripts; the full survey is in the untracked `reports/`):

| configuration | 0040 snr6 octave-down | 0128 snr6 | clean too-high | synthetic low male vowels E2-E3 (a/i/u/e/o, vibrato) |
|---|---|---|---|---|
| 0.6.4 (no HPF, 0.25) | 29.4% | 4.1% | 0.0% | all correct |
| HPF 120 + 0.25 | 4.4% | 3.5% | 0.1% | all correct |
| **HPF 120 + 0.30 (chosen)** | **1.6%** | **2.4%** | 0.1% | **all correct** |
| HPF 120 + 0.35 | 0.5% | 1.2% | 0.2% | u at G2 and D3 fail |
| HPF 150 + 0.25 | 3.1% | 3.6% | 0.1% | i at C3, u at D3: 20% octave-up |
| HPF 150 + sub-multiple 0.5 | 0.6% | - | 0.2% | 40-82% correct per note |
| no HPF + 0.45 / 0.55 | 11.3% / 6.6% | 0.1% / 0.0% | 0.1% | 40-96% / 29-83% correct per note |

- Higher thresholds and 150 Hz fail where a vowel's first formant (i/u, about 270-300 Hz) sits on the second harmonic (C3-D3, G2). The odd harmonics then carry too little power, and the T/2 dip passes the threshold.
- Synthetic C2/D2 vowels (below the 80 Hz floor) are reported unvoiced with or without the high-pass.

Regression tests (`detectorRobustness()` in `tests/ProcessorRegressionMain.cpp`, 7 new checks, all pass):

- Low male vowels i at C3, u at D3 and a at E2 are detected within 50 cents, voiced.
- A voice at 196 Hz (and at 174.6 Hz) over a sawtooth bass one octave below, at equal RMS, is reported as the voice. A temporary build with the old settings (threshold 0.25, high-pass at 1 Hz) fails both checks and reports the bass octave, so the checks cover the fix.
- An 85 Hz sine at -40 dBFS RMS stays voiced, which checks that the gate reads the unfiltered input.
- Sines at 100-880 Hz (the 0.1.11 self-test set) are within 20 cents.

Replay harness, final pitch after post-processing. Setup: 4 takes, the MIDI clip, wet, fft kernel, live band segments looped from the field-data inbox. Values are means of the 4 takes. dev > 900 is measured against each build's own clean run.

| run | voiced% | gate toggles/s | octave flips/s | harmonic-correction changes/s | dev > 900 cents | rests voiced% |
|---|---|---|---|---|---|---|
| clean, 0.6.4 / 0.6.5 | 88.5 / 88.8 | 2.34 / 2.38 | 0.04 / 0.00 | 0 / 0 | - | 2.3 / 2.4 |
| 0040 snr6 | 67.3 / 79.7 | 12.8 / 4.9 | 3.10 / 1.21 | 2.55 / 0.48 | 35.6% / 1.3% | 42.7 / 49.8 |
| 0040 snr12 | 81.1 / 87.7 | 6.38 / 2.69 | 1.44 / 0.04 | 0.99 / 0.00 | 3.5% / 0.05% | 30.3 / 35.2 |
| 0128 snr6 | 67.3 / 70.6 | **6.23 / 8.51** | 1.84 / 1.04 | 1.04 / 0.82 | 2.5% / 1.3% | 5.6 / 18.9 |

- Final-pitch errors fell more than the raw-frame figures. The harmonic correction does not pull the corrected pitch back in aggregate: its changes fell from 2.55 to 0.48 per second on 0040 snr6.
- **Regression found by the post-processing audit (not changed here, out of scope):** on 0128 snr6 the gate toggles more (6.2 to 8.5 per second).
  - Gate-off events with confidence >= 0.75 rose from 12 to 55. The raw pitch at those events is mostly the voice.
  - Reading: after the stable pitch has settled an octave low, the raw pitch returns to the correct T. `shouldAcceptCandidate` then rejects it as a jump above 350 cents and sets voiced = false until two very-high-confidence jumps in a row. Before, the raw pitch stayed at 2T, so there were fewer toggles but the pitch was wrong.
  - Candidate follow-up: on a rejected jump, keep the previous stable pitch and voiced state instead of dropping to unvoiced. This is a post-processing change, and its effect on sound needs the user's listening.
- Rests are reported voiced more often (0128: 5.6% to 18.9%). By the user's earlier decision this has low priority, since keys are usually not held during rests.
- 96 kHz (takes and band resampled to 96 kHz): 0.6.5 also helps there. 0040 snr6 dev > 900 fell from 33.5% to 2.2%, and 0128 from 6.4% to 2.8%. Gate toggles stay far above 44.1 kHz (14-22 per second), which is the separate 96 kHz frame issue (next direction).

Build status:

- Debug and Release builds succeeded (agent, Visual Studio's bundled CMake). Release: 189 warnings, the same count as before, none in the changed files.
- ctest 2/2 passed in Debug and Release.

User verification pending:

- Listen in Live (Standalone and VST3): sung harmonies with the band, especially passages like 0:40 (synth bass) and 1:28.
- Listen for the gate switching between harmony and dry on weak or band-heavy passages (the 0128 toggles above).
- A low male voice (E2-D3), if one is available, for octave-up errors.

## 0.6.4 Re-analysis: band bleed mostly causes octave-down errors of the voice (investigation only)

Date: 2026-11-28

No plugin source changed; version stays 0.6.4. This corrects the reading in the 0.6.3 investigation entry ("wrong detections are E2-G#2, the synth bass"). The values there are right; the cause is different.

Method:

- A replica of `detectPitchYin` was written twice, in C# and in JavaScript (the learning page). Neither includes post-processing.
- The C# replica reproduces the harness raw pitch exactly at the checked blocks, for example `normal` 0040 snr6 block 563: 82.80 Hz, confidence 0.904.
- For each analysis frame (hop 512) four signals were analysed: the clean take, the replay input (clean + live band at SNR 6/12), the input after a 4th-order 150 Hz HPF, and the band alone (input minus clean).
- Reference: the clean take's frames with confidence >= 0.75 and RMS >= -45 dBFS.

Where the wrong frames land (>900 cents from the clean take, SNR 6):

| Segment | At voice/2 (+-50 c) | At the band's own f0 (+-50 c) |
|---|---|---|
| 0040 (4 takes) | 87-96% | 10-24% (mostly also at voice/2) |
| 0128 (4 takes) | 67-77% | 28-36% |

- Only 2 frames in all takes, at SNR 6 and 12, followed the band's own f0 with confidence >= 0.75 and away from voice/2.
- The detected value follows the voice's own drift, for example voice 201.2 Hz → 100.5 Hz, voice 204.7 Hz → 102.1 Hz. These takes sit at 145-210 Hz, so voice/2 falls at 72-105 Hz, which is the same range as the bass.

Mechanism:

- Each component adds about 2P(1 - cos 2*pi*f*tau) to d(tau).
- With the bass about an octave below the voice, tau = T_v sits near half a bass period, where the bass term is close to its maximum. tau = 2T_v sits near one bass period, where it is small.
- The 2T_v dip therefore passes the 0.25 threshold on the normal path, without the fallback. Frame `normal` 0040 t = 1.637 s: d'(T_v) = 0.41, d'(2T_v) = 0.10, result 82.8 Hz at confidence 0.90.

Decision-rule experiment (raw YIN, % of reference frames > 900 cents, mean of 4 takes):

| Condition | As is | Shortest dip within 0.1 of the minimum (fallback only) | d * W/(W - tau) | Sub-multiple check | As is + HPF 150 | Sub-multiple check + HPF 150 |
|---|---|---|---|---|---|---|
| clean | 0.0 | 0.0 | 0.0 | 0.1 | 0.1 | 0.2 |
| 0040 snr12 | 5.2 | 5.2 | 5.8 | 0.2 | 0.1 | 0.2 |
| 0040 snr6 | 29.5 | 29.5 | 27.7 | 8.4 | 3.2 | 0.6 |
| 0128 snr6 | 4.1 | 4.1 | 3.6 | 0.2 | 3.6 | 0.6 |

- The sub-multiple check: if a local minimum within +-4% of tau/3 or tau/2 has d' < 0.5, take it. Confidence stays with the original dip.
- With 0.6 instead of 0.5, 0040 snr6 drops to 4.7%, and clean octave-up errors rise from 0.1% to 0.3%.
- The "unvoiced" share (confidence < 0.75) is unchanged by the check. As is: 15.1% (0040 snr6), 23.7% (0128 snr6).
- The C# and JavaScript replicas give identical "as is" values.

Limits:

- Raw-frame metric only. The harness metric uses the post-processed pitch.
- One singer, 145-210 Hz. Female and low male voices are untested. The check could add octave-up errors for voices with a strong second harmonic.

Artifacts (outside the repository):

- Learning page with the frames and the experiment: https://claude.ai/artifact/TD5EWq3rrGN9bBgMc8bKHk (private).
- Survey report with an added note: `reports/` (untracked).

Build status: no build (no source change).

## 0.6.4 FFT YIN kernel becomes the default (chosen by blind listening)

Date: 2026-11-28

Changes:

- The default YIN difference kernel is now `fft` (was `simd`): the process-wide setting in `Source/YinDifference.cpp` and the detector's initial value in `Source/SimpleChoirEngine.h`. `simd` and `reference` stay selectable from test tools (`VoxChordReplay --yin-kernel`).
- `VoxChordProcessorTests` now requires the default to be `fft` ("yin kernel: default is fft"). The MSVC Debug heap check restores the previous kernel instead of forcing `simd`.
- Harness usage text, SPEC (kernel list, Pitch Detector, test coverage), README version.

Why:

- Blind listening by the user on the nine pairs in `replay\20261128\blind-simd-fft\` (A/B order random per pair): the user told the kernels apart in almost every pair.
  - `simd` sounded warm and kept the nuance of the singing; `fft` sounded digital, cold and planar ("面的").
  - `fft` is closer to the sound the user wants.
- Cost difference is small: paced YIN analysis block 0.43 ms (`fft`) against 0.40 ms (`simd`), worst block 1.11 against 1.02 ms (44.1 kHz / 128, 0.6.3 entry).

Measurements that did not show the audible difference (recorded as they are; the decision follows listening):

- A/B difference per 100 ms frame, relative to the signal energy:
  - pairs 01-08 (clean and band_snr12): at most -46 to -70 dB;
  - pair 09 (`quiet` `white_snr12`): -3 dB, because the PSOLA grain path diverged after one differing frame.
- Band-wise difference for pair 03, the largest of the eight: -30 to -77 dB relative to the signal in the same octave band. The largest relative difference is in 12.8-22 kHz (-30 dB), a band that holds -50 dB of the total energy.
- Texture features over all 92 renders per kernel: high-band share above 4 kHz, spectral centroid, spectral flatness (100 Hz-5 kHz), L/R correlation, envelope roughness (20-150 Hz).
  - `fft` minus `simd` has no consistent sign.
  - Its size is no larger than `reference` minus `simd`.
- These metrics do not capture what the listener heard.

Decisions recorded with this entry (user, 2026-11-28):

- The live-show "pitchless noise" matches the pitch misdetection (bass lock-on) more than the simulated dropouts. A 150 Hz high-pass before Stolon improves it, though not completely.
- No fail-safe ducking or muting of the harmony when detection is doubtful.
- No work on false detections during rests (keys are usually not held while resting).
- Voice-band weighting of the detector is acceptable, but it must work for both male and female singers.
- Next: survey of detection-robustness methods, then a learning page built on the user's takes, then a design.

Observed, not measured:

- The detector frame is fixed at 2048 samples at every sample rate.
  - At 96 kHz it is 21.3 ms. At the 80 Hz lag (1200 samples) the difference sum covers only 848 samples, less than one period.
  - At 192 kHz the lag range is clamped, which raises the effective floor to about 94 Hz.
  - Impact on low voices at high sample rates is not yet measured.

Build status: Debug and Release build succeeded (agent, Visual Studio bundled CMake). `ctest -C Debug`: 2/2 passed. Warnings: 182 Debug / 189 Release. All of them are C4819 (source code page) or come from untouched files (`SimpleChoirDiagnostics.cpp`, JUCE).

User checks pending:

- 0.6.4 Standalone / VST3 in Live. The staged `Stolon-0.6.3-fft` trial build behaves the same apart from the version number.

## 0.6.3 Real-voice replay and the live recording: the detector locks onto the bass (investigation only)

Date: 2026-11-28

No plugin source changed in this entry; version stays 0.6.3. All voice material and outputs are outside the repository (`C:\dev\VST_Dev\StolonFieldData`).

Inputs:

- Four dry takes recorded by the user on the dev machine: `loud`, `normal`, `onchi` (deliberately off-pitch) and `quiet`.
  - Format: 44.1 kHz, 16-bit, dual mono (L-R at -89 dB), 10.65 s.
  - Levels: peaks -14 to -21 dBFS; active RMS -27.3 / -32.3 / -29.9 / -32.7 dBFS.
- One MIDI clip for all four takes (120 BPM, 17 notes, chords such as A-C#-E and G#-B-F#).
  - Alignment was checked against the source project: the clip starts at 0 and the tempo is 120 BPM.
  - A chord is held in 92-98% of the voiced blocks.
- `inbox\20261128\`. Outputs: `replay\20261128\<take>\{simd-wet,simd-mix,reference-wet,fft-wet}` (standard 23-condition matrix with the MIDI clip).

Kernels on real voice (non-bleed conditions, 17 per take, 4 takes):

- 0 voiced, 0 gate and 0 harmonic-correction mismatches between any two kernels.
- Raw pitch within 3.1 cents, with one exception: the onset frame of `quiet` `white_snr12` (fft 128.48 Hz against simd 130.28 Hz, 24 cents, confidence 0.93 / 0.91).
- Output waveforms differ by -5.5 to -80 dB of signal energy.
  - The largest differences follow a single differing frame. In `quiet` `white_snr12` the pitch tracks agree again after that onset frame, but the waveforms stay apart at about -5 dB until the next rest. The PSOLA grain phase is path-dependent, so the shifted output keeps the offset. This is a phase difference, not a pitch difference.
  - Bleed runs (closed loop) diverge further, from -15 dB up to +1.5 dB, with 0-16 voiced mismatches. Any difference is amplified through the loop, between any pair of kernels.
  - Neither `simd` nor `fft` is consistently the closer one to `reference`: `simd` is the odd one out in `onchi`, `fft` in `quiet`.

Detector on real voice with the synthetic interferers (simd, per take: voiced %, gate toggles/s, % of blocks > 900 cents off, % of rest blocks voiced):

- clean: 84-94%, 2.0-2.8/s, 0%, 1-3%. The real voice toggles slightly more than the synthetic one (1.67/s).
- White/pink/brown at 20 dB: same as clean. At 6 dB: 62-80% voiced, up to 22% of blocks > 900 cents off (`loud` `white_snr6`).
- Tone at 12 dB: 10-12 toggles/s, and 52-91% of the rests are voiced.
- Synthetic band: at 20 dB like clean (synthetic voice: 9.8 toggles/s); at 12 dB 4.6-6.1 toggles/s; at 6 dB 66-68% voiced.
- Bleed: no effect up to -6 dB, as with the synthetic voice.

Live recording from the show (audience position, mono, 44.1 kHz, 3:07; kept in the field-data inbox):

- The user marks the Stolon passages and the unstable moments; the clearest failure loses almost all sense of pitch. There, the voice sings B over a G#m7 chord, which the user confirms was entered correctly.
- Overrun fingerprint, inconclusive:
  - A YIN-block overrun at 128/44.1 kHz would put clicks every 512 samples, which shows as an 86.13 Hz line in the spectrum of the 3-10 kHz envelope. None appears at the failure (-8.7 dB against the local median).
  - Injecting simulated overruns shows that the probe only detects them when the harmony is about as loud as the whole recording (+11.7 dB at 0 dB, nothing at -10 dB). The recording therefore neither shows nor excludes dropouts.
- Real band as the interferer. Two 11.2 s segments of the recording were looped behind the four takes (simd, wet, `replay\20261128\<take>\livebg-<seg>\snr<dB>`):
  - `0040` (0:40-0:51, no Stolon): a loud synth bass around E2-F#2, then sustained lead lines.
  - `0128` (1:28-1:39): the passage with the failure.

  | background | SNR | voiced % | gate toggles/s | > 900 cents | rests voiced |
  |---|---:|---:|---:|---:|---:|
  | none (clean) | - | 84-94 | 1.6-2.0 | 0% | 1-3% |
  | 0040 | 20 dB | like clean | like clean | 0% | like clean |
  | 0040 | 12 dB | 78-84 | 5.9-7.8 | 2-7% | 12-43% |
  | 0040 | 6 dB | 65-69 | 9.8-11.4 | 27-48% | 36-47% |
  | 0128 | 6 dB | 64-70 | 4.5-5.9 | 1-3% | 5-6% |

  (Metrics against the clean take's voice activity and pitch.) The real band is far more disruptive than the synthetic one (synthetic band at 6 dB: 1.3-6.3% > 900 cents).
- When the detector is wrong with the `0040` background, it reports E2-G#2 (82-104 Hz) in nearly every wrong block (for example `loud` 6 dB: 468 wrong blocks, mostly G#2, F#2 and E2). That is the synth bass, inside the detector's 80-900 Hz search range. The detector input is full-band, with no high-pass. The G#m7 at the failure has its root, G#2 (104 Hz), in the same range. A harmony ratio computed from a bass fundamental moves the voice by a large wrong factor with a mismatched grain period, which fits "no sense of pitch". Not confirmed for the show itself: the recording cannot isolate Stolon's input.
- High-pass test: the mixed inputs were filtered (4th-order Butterworth) before Stolon, as an EQ before the plugin would do (`snr<dB>-hpf<fc>`, `clean-hpf<fc>`).
  - Clean takes: practically unchanged (> 900 cents 0-0.4%).
  - `0040` at 6 dB, % > 900 cents: 26.5 / 35.0 / 48.2 / 32.7 without the filter, 15.9 / 15.6 / 7.3 / 9.2 with 100 Hz, 3.0 / 0.6 / 2.0 / 1.9 with 150 Hz. Gate toggles also fall, from 10-11/s to 4-5/s.
  - `0040` at 12 dB: 0-0.4% with 150 Hz.
  - `0128` at 6 dB: no gain (1-6%), and gate toggles rise from 4.5-5.9/s to 8-14/s.
  - Rests voiced rises with either filter, to 18-58%: without the bass, the band's mid-range lines are taken as voice while nobody sings.
- Interpretation:
  - Low-frequency band sound in the vocal mic is a concrete mechanism for wrong harmony while singing. CPU dropouts remain a separate candidate; 0.6.3 addresses those.
  - A high-pass in front of the detector removes the bass lock-on, but it does not stop the detector from following the band during rests.

Prepared for listening (outside the repository):

- `replay\20261128\overrun-sim\`: real-voice harmony with every 4th block, or 30% of the 4th blocks, zeroed or repeated, to compare with the show's sound.
- `replay\20261128\blind-simd-fft\`: nine blind A/B pairs (simd against fft, the same input). The key is in a subfolder.
- FFT-default trial build: a worktree at `C:\dev\VST_Dev\VoxChord-fft`, one line changed so the default kernel is `fft`, not committed. Release `Stolon.exe` and VST3 are staged in `to-test-machine\Stolon-0.6.3-fft\`. With no `--yin-kernel`, its replay tool reproduces the earlier `--yin-kernel fft` outputs byte for byte (23/23).

User verification pending:

- Compare the show's sound with `overrun-sim` (dropouts) and with `livebg-0040\snr6` / `snr12` (bass lock-on).
- Blind A/B of `simd` against `fft` before choosing the kernel.
- For the next show, consider a high-pass (about 150 Hz) on the vocal track before Stolon; check that the lowest sung notes still track.

## 0.6.3 Faster YIN difference function (SIMD default, FFT selectable for comparison)

Date: 2026-11-28

Implementation status (follows `directions/2026-11-28-yin-kernels.md`):

- Background: the entry below measured the YIN blocks at 1.6-1.7 ms when paced like an audio callback (up to 97% of the 2.9 ms budget at 44.1 kHz / 128); all other blocks took about 0.13 ms. The difference function is the only O(frame x lag) step.
- New `Source/YinDifference.{h,cpp}` with three kernels for `d(tau)`, tau = 1..maxLag+1:
  - `reference`: the 0.6.2 loop, moved without changing the order of operations.
  - `simd`: SSE2, four lanes and four accumulators, in a fixed summation order. Falls back to `reference` without SSE2.
  - `fft`: autocorrelation by a zero-padded 4096-point real `juce::dsp::FFT`, plus double prefix sums of the squared samples; values below 0 are clamped. It allocates in `prepare()` only, through a pimpl, so the header does not pull in `juce_dsp`.
- `SimplePitchDetector::prepare()` reads the process-wide kernel (`getYinKernel()`, default `simd`) and prepares the FFT only when `fft` is selected. It is no longer `noexcept`, because the FFT allocates.
- `detectPitchYin()` replaces the loop with a switch on the kernel. Everything after the difference function is unchanged.
- No parameter, latency or audio-path change. The plugin never changes the kernel; `VoxChordReplay --yin-kernel` does, for tests.
- CMake: `YinDifference.cpp/.h` in `VoxChord`, `juce::juce_dsp` linked PRIVATE. `VoxChordOfflineTest` and `VoxChordShifterCompare` also compile `YinDifference.cpp` and link `juce_dsp`, because they compile the engine directly.
- `processor-regression` gains `yinKernels()`:
  - `simd` and `fft` against `reference` on six frames (noise, harmonic 96/220/880 Hz, quiet tone, silence) at maxTau 553/601/1201. Tolerance is 1e-4 of the mean `d`.
  - No writes above maxTau.
  - The default is `simd`.
  - In MSVC Debug, the CRT heap is watched during `fft` audio callbacks. This last check goes beyond the direction: it confirms the realtime-safety claim for `fft`.
- `VoxChordReplay` gains `--yin-kernel <reference|simd|fft>` and `--bench-yin`. The kernel also appears in the run header and in `cpu_machine.txt`.
- Version 0.6.3 (CMake, README).

Build status (agent, at the user's request; generator Visual Studio 18 2026):

- Debug and Release: all targets build, 0 errors.
  - Warnings are the same set as the 0.6.2 build: JUCE C4819 encoding warnings, the FieldDiagnostics C4459, and the existing C4189/C4100 in `SimpleChoirDiagnostics.cpp`. No warning in a new or changed file.
  - Logs: `build/stolon-063-{debug,release}-build.log`.
- CTest 2/2 passed in Debug and Release; all 15 (Release) / 16 (Debug) `yin kernel:` checks pass. Logs: `build/stolon-063-{debug,release}-ctest.log`.
- Staged Release `Stolon.exe` and `VST3\Stolon.vst3` both report ProductName `Stolon`, FileVersion `0.6.3`.

Kernel benchmark (`--bench-yin`, i7-1355U, one 2048 frame, maxTau 553, 2000 calls). Log: `build/stolon-063-bench-yin.log`.

| kernel | median us | p99 us | mean us | vs reference |
|---|---:|---:|---:|---:|
| reference | 624.6 | 1144.2 | 666.6 | 1.0x |
| simd | 90.7 | 176.1 | 97.3 | 6.8x |
| fft | 99.2 | 216.8 | 106.2 | 6.3x |

Equivalence (standard 23-condition matrix, wet and mix, compared with `build/replay/baseline-0.6.2-{wet,mix}`). Logs: `build/stolon-063-compare-<kernel>-<wet|mix>.log`.

- `reference`: all 46 runs byte-identical to 0.6.2 (CSV, WAVs, `summary.csv`). The move did not change the arithmetic.
- `simd` and `fft`: 0 voiced, 0 gate and 0 harmonic-correction mismatches in every run; driven pitch within 0.09 cents (fft bleed -6 dB: 0.51 cents).
- **The direction's criterion "rows with raw pitch > 1 cent apart <= 0.1% of rows" is not met as written:**
  - `brown_snr12` has 4 rows (0.17%) with both kernels; `fft` `bleed_m6db_15ms` (wet) also has 4 rows.
  - Each case is one analysis frame, held for 4 blocks. In every case the frame is unvoiced (confidence 0.73 and 0.62, below 0.75), so its raw pitch feeds nothing: voiced, gate and driven pitch are identical.
  - In `brown_snr12`, `simd` and `fft` agree with each other (248.45 Hz, confidence 0.7385); `reference` is the odd one out (249.86 Hz, 0.7295). The serial float sum has the largest rounding error of the three, and the fallback minimum search (no CMNDF value under the threshold) picks between near-equal minima.
  - Counted over all 92 runs per kernel, no row where either side is voiced differs by more than 1 cent.
  - The criterion should have been limited to voiced frames.
- `INPUT DIFFERS` is reported for every bleed run. In those conditions the input contains the fed-back output, so any output difference changes the input; the criterion should have excluded them.
- Output difference against 0.6.2:
  - Range: -38.5 to -93 dB.
  - Largest: `fft` `bleed_m6db_15ms` at -38.5 dB, a closed loop at -6 dB that amplifies small differences.
  - Next: `pink_snr20` at -49 dB (both kernels) and `fft` `pink_snr6` at -47 dB.
  - In `pink_snr20` the differences sit inside one note (4.5-5.2 s). There, `out_peak` differs by about 1% (about 0.1 dB) in 15 of 2343 blocks, with the gate open in both. Likely cause: a slightly different input period moves a PSOLA pitch-mark search window by a sample. `simd` and `fft` produce the same difference here.
- Default left at `simd`, as the direction specifies. The criterion miss above is reported to the user, who decides the kernel.

CPU (i7-1355U, AC, Balanced, 44.1 kHz, block 128). Logs: `build/stolon-063-cpu-<kernel>-{offline,realtime}.log`. Outputs: `build/replay/cpu/k-<kernel>-{offline,realtime}/`. The `reference` realtime figures are from the entry below; the 0.6.2 binary runs the same arithmetic.

| realtime pacing | reference | simd | fft |
|---|---:|---:|---:|
| c03 voice 4v: YIN block mean us | 1603 | 395 | 432 |
| c03: p99 of all blocks, us | 2100 | 535 | 581 |
| c03: worst block, us | 2354 | 715 | 849 |
| c03: load % | 13.4 | 6.3 | 6.6 |
| c11 band only, chord held: load % | 17.3 | 7.2 | 7.6 |
| worst block of any block-128 condition, us (% of 2902) | 2826 (97%) | 1023 (35%) | 1114 (38%) |

- Offline, c03: YIN block mean 721 / 159 / 164 us and load 5.8 / 2.4 / 2.5% for reference / simd / fft.
- With `simd`, the YIN block costs about 4x less when paced (1.60 -> 0.40 ms) and about 4.5x less offline. That is less than the 6.8x kernel ratio, because the rest of the analysis block (about 0.13 ms paced) is unchanged.
- Every block-128 condition now has its worst block at or below 35% of the budget, inside the 50% margin set in the entry below. Before the change, every YIN block exceeded 50%.
- `simd` is slightly faster than `fft` when paced (YIN mean 395 vs 432 us; worst 1023 vs 1114 us), and its numerics are simpler (no cancellation path).

User verification pending:

- Test machine: follow `C:\dev\VST_Dev\StolonFieldData\to-test-machine\Stolon-0.6.3\README.txt`. It supersedes the `VoxChordReplay-cpu` procedure of the entry below, since `--yin-kernel reference` reproduces 0.6.2.
  - Six realtime CPU matrices: reference/simd/fft on Balanced/AC, reference on High performance/AC, reference/simd on Balanced/battery.
  - Then the 0.6.3 VST3 in Live at the show settings: dropouts, sound compared with 0.6.2, and Live's CPU meter while silent and while singing.
- Decide the kernel: keep `simd` (recommended: fastest, simplest numerics) or switch to `fft`. Also decide whether the unused kernel is removed later.
- Listening: whether 0.6.3 harmony sounds the same as 0.6.2. Offline output differences are -38.5 to -93 dB.

## 0.6.2 CPU measurement in the replay harness (tooling only)

Date: 2026-11-28

Background:

- User observation (2026-11-28): on the test machine (Windows 10, i7-1065G7 laptop, power plan Balanced), CPU use rises about 30% only while harmony is being generated. The pitchless noise at the show may have been CPU dropouts. Show setting: ASIO, 44.1 kHz, buffer 128, so each block has 2.902 ms.
- Estimate from the code, before measuring:
  - The YIN difference function (`SimpleChoirEngine.cpp` `detectPitchYin()`) does about 980,000 multiply-adds per analysis at 44.1 kHz (tau 1..553, 2048 - tau each).
  - It accumulates into one float, so the adds run one after another and are not vectorised. JUCE's MSVC flags are `/Ox`, without `/fp:fast`.
  - Analysis runs every 512 samples, so at buffer 128 all of it lands in one block in four.
  - YIN only runs when the frame is at least -45 dBFS. That fits "only while singing"; with a band reaching the mic, it also runs between phrases.
- Earlier E4 (0.6.1 field entry below) was measured at 48 kHz / 512 with the CPU running flat out. The show conditions had never been measured.

Implementation status (follows `directions/2026-11-28-cpu-measurement.md`; the plugin is unchanged, version stays 0.6.2):

- `VoxChordReplay` gains `--timing`.
  - It times only the `processBlock` call with `steady_clock`.
  - Each block is classified from the running sample count and the detector's frame RMS: `yin` (YIN ran), `gated` (analysed a frame below -45 dBFS) or `plain` (no analysis). The harness mirrors `rmsGateDb` as `detectorRmsGateDb`.
  - It writes `<name>_timing.csv`, `cpu_summary.csv` and `cpu_machine.txt`. The machine record holds CPU, cores, OS, power source, power plan name, build type, pacing and the command line.
  - A 2 s untimed warm-up runs on a separate processor instance before each timed condition.
- `--pace realtime` waits to each block deadline without spinning, so the CPU idles between blocks as it would under an audio callback.
  - The wait uses a high-resolution waitable timer, falling back to `timeBeginPeriod(1)` + `Sleep(1)`.
  - The thread runs at `THREAD_PRIORITY_TIME_CRITICAL` with MMCSS "Pro Audio".
  - The Windows code lives in `tests/ReplayPlatform.h` / `tests/ReplayPlatformWin.cpp`, linking `avrt`, `winmm` and `powrprof`.
- `--seconds` loops the voice to a given length; `--repeat` pools several timed runs.
- `--cpu-matrix` runs 13 timing-only conditions (no WAVs), with defaults of 20 s and 3 repeats (1 with realtime pacing). Chords are fixed; `--midi` and `--chord` are rejected.
- `--compare <dirA> <dirB>` compares trace CSVs and WAVs of two folders. It reports byte identity, voiced/gate/hc mismatches, raw and driven pitch differences, whether the inputs were identical, and the output difference in dB. It writes `compare_vs_<dirA>.csv` in dirB.

Build status (agent, at the user's request; generator Visual Studio 18 2026):

- Debug and Release: all targets build, 0 errors, 0 warnings in the build logs. Logs: `build/stolon-cpu-{debug,release}-build.log`.
- CTest 2/2 passed in Debug and Release. Logs: `build/stolon-cpu-{debug,release}-ctest.log`.
- The standard matrix, rerun with the new binary (wet and mix), is byte-identical to the d6975ea outputs in all 23 conditions: CSV, input WAV and output WAV, plus `summary.csv`. The d6975ea outputs are kept as `build/replay/baseline-0.6.2-{wet,mix}`. Logs: `build/stolon-cpu-compare-{wet,mix}.log`.
- `band_snr6` run without timing, with `--timing`, and with `--pace realtime`: outputs byte-identical in all three.
- The Debug binary runs `--cpu-matrix --seconds 2 --repeat 1` to the end and prints the Debug warning.
- Error exits:
  - Exit 2: `--matrix --cpu-matrix`, `--cpu-matrix --midi`, `--cpu-matrix --chord`, `--pace bogus`, `--repeat 0`, `--seconds 0.5`, and `--compare` with one folder.
  - Exit 1: `--compare` with a missing folder.

Dev machine results (i7-1355U, 10 physical / 12 logical, Windows 11, AC, power plan Balanced; 44.1 kHz, block 128 unless noted, 20.5 s per run). Logs: `build/stolon-cpu-matrix-{realtime,offline}.log`. Outputs: `build/replay/cpu/synthetic-{realtime,offline}/`.

Realtime pacing (MMCSS Pro Audio, high-resolution timer, 1 repeat):

| condition | mean us | p99 us | max us | load % | YIN mean us | YIN max us | plain mean us |
|---|---:|---:|---:|---:|---:|---:|---:|
| c01 silence | 52 | 95 | 286 | 1.8 | - | - | 50 |
| c02 voice, no notes | 378 | 2096 | 2448 | 13.0 | 1628 | 2448 | 114 |
| c03 voice, 4 voices | 390 | 2100 | 2354 | 13.4 | 1603 | 2354 | 132 |
| c04 Warm 100% | 411 | 2150 | 2555 | 14.2 | 1672 | 2555 | 144 |
| c05 Vowel 100% | 404 | 2117 | 2592 | 13.9 | 1655 | 2592 | 139 |
| c06 Digital 100% | 400 | 2130 | 2532 | 13.8 | 1618 | 2532 | 141 |
| c07 8 voices | 419 | 2173 | 2826 | 14.5 | 1677 | 2826 | 153 |
| c08 Classic | 443 | 2203 | 2718 | 15.3 | 1686 | 2718 | 180 |
| c09 Lead Tune | 414 | 2163 | 2440 | 14.3 | 1673 | 2440 | 148 |
| c10 voice + band 6 dB | 502 | 2144 | 2456 | 17.3 | 1611 | 2456 | 133 |
| c11 band only, chord held | 502 | 2151 | 2536 | 17.3 | 1613 | 2536 | 132 |
| c12 block 256 | 760 | 2279 | 2794 | 13.1 | 1724 | 2794 | 241 |
| c13 block 512 | 1495 | 2616 | 2745 | 12.9 | 1933 | 2745 | - |

Offline (flat out, 3 repeats), main rows:

- YIN blocks average 0.71-0.74 ms, plain blocks 0.05-0.07 ms; load 5.7-7.7%.
- Silence: 15 us per block.
- Single offline blocks reach 2.4-24.9 ms. Offline runs at normal thread priority, so these isolated maxima are OS preemption, not plugin cost. The paced runs, at raised priority, show no such outliers.

Interpretation:

- **YIN decides the worst block.**
  - Realtime, buffer 128: a YIN block takes 1.6-1.7 ms on average, 2.1-2.2 ms at p99 (73-76% of the 2.9 ms budget), and up to 2.35-2.83 ms (81-97%).
  - Every other block takes 0.11-0.18 ms.
  - Nothing else comes close: voices, Character, Classic and Lead Tune each add 5-65 us to a plain block.
- **Pacing roughly doubles the cost.** On Balanced, a YIN block takes 1.60 ms paced against 0.74 ms flat out, a 2.2x difference; plain blocks show 2.4x. With idle gaps between blocks the CPU lowers its clock, so an offline measurement such as E4 underestimates the show load.
- **Average load:**
  - Silence: 1.8%.
  - Singing without notes: 13.0%.
  - Singing with 4 voices: 13.4%.
  - YIN accounts for about two thirds of the average (c03). The held notes themselves add little, because all eight PSOLA shifters already run once a first pitch has been detected.
  - The user's "+30% while harmony plays" therefore matches "+YIN while singing". The test machine has a slower CPU, so it is consistent with the larger figure.
- **A band keeps YIN running.** In c11 (band only, chord held, nobody singing), every analysis block ran YIN (1765 of 1765). In c03 (voice only), 534 of 1765 were gated during rests. Average load rises from 13.4% to 17.3% with the band.
- **Against the safety margin**, Stolon's worst block should stay at or below 50% of the budget, because Live, the ASIO driver and other tracks share the same 2.9 ms. On the dev machine every YIN block exceeds 50% (c02: 852 of 7063 blocks over half the budget). The test machine (i7-1065G7, older and slower) is likely to exceed the full budget in YIN blocks. Its own measurement is pending.
- The pre-measurement estimate (YIN serial sum, one block in four, sensitivity to clock speed) is confirmed.
- Next: `directions/2026-11-28-yin-kernels.md` (SIMD and FFT difference functions, 0.6.3). On the harmony side, the plain-block cost (0.13 ms) is small, so no optimisation is needed there for the dropout question.

User verification pending:

- On the test machine, run the four measurements in `C:\dev\VST_Dev\StolonFieldData\to-test-machine\VoxChordReplay-cpu\README.txt`: Balanced/AC, High performance/AC, Balanced/battery, and offline. Bring the four folders back to `StolonFieldData\inbox`.

## 0.6.2 Replay harness for the live-show distortion (tooling only)

Date: 2026-11-27

Field observations (test machine, user report, 2026-11-27):

- The test machine was restored to the show setup (0.6.1 VST3, Ableton Live 12, Windows 10, UR22C). The show's distortion barely reproduced. CPU-load dropouts did occur.
- Show environment: Yamaha Steinberg USB ASIO, 44100 Hz, buffer 128 samples (13.9 ms round trip in Live), Intel Core i7-1065G7 laptop, Windows power plan "Balanced". The earlier E1-E4 field diagnostics ran at 48 kHz / block 512.
- Blue screen once when Live was opened; none after reboot. Event 1001: bug check `0x9F` (DRIVER_POWER_STATE_FAILURE), parameter 1 = `3`, meaning a device driver held a power IRP too long. This is a kernel-mode driver failure that a user-mode VST3 plugin cannot cause directly. Suspected: a device driver, such as the USB audio interface, waking from power saving when Live opens the ASIO device. Not confirmed: the dump `C:\Windows\MEMORY.DMP` has not been analysed. An earlier unexpected restart (event 41) dates from 2026-02-25, before this project.
- User recollection of the show: only the harmony distorted. It was a pitchless, noise-like sound, either as if the pitch shift failed or as if the pitch jumped wildly. It came and went with no clear trigger. Lowering and raising the input gain did not stop it. A band (drums, guitar, synth bass) played, with floor monitors (the user doubts the monitors reached the mic). It happened with both an SM58 and a cheap Behringer mic, sung at near-zero distance, the same as at home. No monitor speakers and no band recording are available for home tests.
- Hypotheses (unconfirmed):
  1. Band sound in the mic misleads detection. Changing the gain leaves the voice-to-band ratio unchanged, which matches the gain observation. The detector's level gate is -45 dBFS, so band sound between phrases can keep it running while chord keys are held.
  2. CPU dropouts (the user's hypothesis). The noise may resemble a dropout. On the test machine, holding harmony notes adds roughly 30% CPU. At 44.1 kHz / 128 the block budget is 2.9 ms, and the detector's per-hop cost (one hop per 512 samples) lands in one block out of four. This also does not depend on input gain. To be investigated next, separately.

Implementation status:

- Follows `directions/2026-11-27-distortion-replay-harness.md`. Tooling only: no plugin source, parameter or DSP change, and no version bump (as with the 0.6.1 field diagnostics).
- New console target `VoxChordReplay` (`tests/ReplayHarnessMain.cpp`, links `VoxChord` + `juce::juce_audio_utils`, not registered with CTest).
  - It feeds a voice through `VoxChordAudioProcessor::processBlock` on the VST3 code path (undefined wrapper, so ch0 is read), with the mono input copied to L and R as in a Live mono track.
  - The voice is a WAV recording (ch0; `--start` / `--length`) or a synthetic 7-note G3-D4 line at 44.1 kHz with a 1 s rest after the 4th note.
  - MIDI comes from a `.mid` file or a held chord (default 62,67,71 from 0.10 s). File events are placed at their sample position inside the block, so blocks split as in a DAW. Notes held across `--start` are re-struck at the cut.
  - Plugin parameters are set from arguments; the defaults are the plugin defaults.
  - Interferers, scaled to an SNR against the voice's active RMS (50 ms windows within 30 dB of the loudest):
    - white, pink (Kellet) and brown noise;
    - harmonic tones;
    - a synthetic band (kick, snare, hi-hat, low-passed saw bass E1-G1-A1-C2, guitar power chords; 120 BPM; plays through the rests);
    - a background WAV.
  - Optional closed-loop bleed of Stolon's own output (gain <= -3 dB, delay >= one block). The input is clamped at +/-8 and runaway samples are counted.
  - Per run it writes the stereo output WAV, the mono input WAV actually fed (32-bit float), a per-block CSV of the pitch state, and a row of `summary.csv`.
  - Summary metrics:
    - voiced %, and jumps of the corrected pitch per second (> 100 cents, and > 900 cents);
    - driven-pitch jumps (> 50 cents) and harmonic-correction changes;
    - D4 gate toggles per second;
    - deviation from the clean run at the same block;
    - voiced % and gate-open % in blocks without voice (`gap*`);
    - clamp hits, peaks, clipped samples and runaway samples.
  - The D4 gate is re-derived in the harness from the pitch state after each block. This approximates the engine's per-render gate; the plugin does not expose the real one.
  - `--matrix` runs 23 conditions (26 with `--bg`).

Synthetic matrix (44.1 kHz, block 128, 4 voices, HQ, chord held throughout; `build/stolon-replay-synthetic-{mix,wet}.log`; without bleed, the mix and wet-only runs give identical detector metrics, because Dry/Wet does not reach the detector; with bleed they differ, because the signal fed back differs):

| run | voiced% | gate toggles/s | octave flips/s | dev > 900 cents | gap voiced% |
|---|---|---|---|---|---|
| clean | 97.7 | 1.67 | 0 | - | 10.1 |
| white / pink / brown, SNR 20-12 dB | 96.5-97.7 | 1.67 | 0-0.48 | 0-0.3% | 8.3-10.1 |
| white / pink / brown, SNR 6 dB | 92.7-94.1 | 1.67-3.33 | 0-0.95 | 0-0.9% | 2.9-3.4 |
| tone (233 + 349 Hz), SNR 20 dB | 88.8 | 17.1 | 0.24 | 0% | 82.5 |
| tone, SNR 6 dB | 87.4 | 3.81 | 0.71 | 45.8% | 85.3 |
| band, SNR 20 dB | 92.1 | 9.76 | 0 | 0% | 21.7 |
| band, SNR 12 dB | 91.9 | 6.42 | 0.48 | 0.3% | 19.9 |
| band, SNR 6 dB | 65.3 | 12.4 | 3.33 | 18.2% | 15.1 |
| band, SNR 0 dB | 30.2 | 7.85 | 1.90 | 50.7% (median 1192 cents) | 13.6 |
| bleed -30 to -6 dB, 8-30 ms | 95.4-97.7 | 1.67-5.47 (wet-only 30 ms) | 0 | 0% | 10.1-15.0 |

- Broadband noise: robust down to 6 dB SNR, which agrees with E3.
- Pitched background:
  - A steady tone keeps the detector voiced through the rests (82-85% of rest blocks against 10% clean), so the harmony shifts the background while no one sings.
  - The synthetic band makes the D4 gate toggle 6-12 times per second while singing (1.67 clean). This means the harmony switches between shifted and dry audio. From 6 dB SNR it also produces octave-type pitch errors.
  - Every deviation above 50 cents is also above 900 cents, and every jump above 100 cents is also above 900 cents: the errors are octave/harmonic jumps, not gradual drift.
- Feedback of Stolon's own output barely affects detection. For this material, this weakens the floor-monitor hypothesis.
- What this does not show:
  - The voice and band are synthetic.
  - Nothing has been listened to yet.
  - The gate is an approximation.
  - Whether these detector symptoms sound like the show's noise.
  - CPU load (not measured by this tool).

Build status (agent; generator Visual Studio 18 2026):

- Debug and Release: all targets build, 0 errors; no warnings in `tests/ReplayHarnessMain.cpp` (only the existing C4819 encoding warnings). Logs: `build/stolon-replay-{Debug,Release}-build.log`.
- CTest 2/2 passed in Debug and in Release (`build/stolon-replay-ctest.log`).
- Self-checks:
  - The clean run's deviation columns are empty.
  - `white_snr20` deviates by 0.3 cents (median).
  - A repeated `--matrix` gives a byte-identical `summary.csv` and `band_snr6.wav`.
  - A single `--interferer band --snr-db 6` run reproduces its matrix row.
  - Exit code 2 for `--bleed-ms 2` at block 128, for a missing `--voice` file and for an unknown option.
  - A hand-written `.mid` (a chord from 0 s to 2 s) with `--start 1.0`: the 3 notes are re-struck at the cut and released at 1.0 s.
  - `--interferer bg` with a WAV background runs.

User verification pending:

- Listen (headphones, dev machine) to `build/replay/synthetic-wet/` `clean`, `band_snr12`, `band_snr6`, `band_snr0` and `tone_snr20`, and the same names in `synthetic-mix/`. Does any of them sound like the show's noise?
- Test machine:
  - Dry voice recordings in three styles with MIDI.
  - The phone-speaker band test: hold a chord without singing while music plays near the mic, then sing over it.
  - Dropouts with the "High performance" power plan and with buffer 256.
  - 0.6.2 install checks.

## 0.6.2 Hide Input Source in VST3 and leave input routing to the host

Date: 2026-11-27

Implementation status:

- Follows `directions/2026-11-27-vst3-input-source.md`. Background: field-diagnostics E1 (0.6.1 entry below) showed that on the VST3 code path all four Input Source settings give identical results - the DSP reads ch0 only, and a signal on ch1 alone is silence. Reading ch0/L in VST3 is the 0518_5 design, but 0518_5 also said VST3 should have no physical-input selector, while the editor showed the `Input` dropdown in every format. In VST3 the dropdown could be changed and displayed the new value while doing nothing.
- User decision: in VST3 the host owns input routing entirely; the plugin offers no input choice. Rejected alternatives: honour Input 1 / Input 2 / Mix 1+2 in VST3, or the full Standalone behaviour including Auto (Auto switches channel every block with no hold).
- `VoxChordAudioProcessor::usesInputSourceSelection()` (public, noexcept) returns `wrapperType == wrapperType_Standalone`. `copyInputToDryBuffer()` and the editor both use it, so the DSP and the UI cannot disagree. The anonymous-namespace `isStandaloneWrapper()` was its only other definition and is removed. The branch result on the audio thread is unchanged.
- Editor: the Input dropdown is still built and attached, but `setVisible (processorRef.usesInputSourceSelection())` hides it outside Standalone. `layoutHeader` is unchanged, so in VST3 the slot is left empty and PANIC keeps its position and size.
- `inputSource` is now `AudioParameterChoiceAttributes().withAutomatable (false)`. ID, ParameterID version 1, name, choice strings/order and default (Auto) are unchanged.
- `processor-regression` gains `inputRouting()`: a 220 Hz sine on ch1 only, Dry/Wet 0, 44.1 kHz, block 512, ~0.5 s, judged on the last block's output peak. VST3 with Input 2 and with Auto must be below 1e-4; Standalone with Input 2 and with Auto must exceed 0.05 (expected ~0.14 at the -3 dB Output default). The processor type is set with `AudioProcessor::setTypeOfNextNewPlugin` and reset to `wrapperType_Undefined` immediately, because JUCE keeps that thread-local value. It also checks that `inputSource` is not automatable and every other parameter still is.
- Input-selection DSP (Auto / Input 1 / Input 2 / Mix 1+2, VST3 ch0 only), Input Gain position, bus layouts, all other parameters, MIDI handling and latency are unchanged.
- README: VST3 users choose the vocal input in the DAW. The note explains setting the track to the microphone's mono input and the stereo-pair (`1/2`) pitfall. Version 0.6.2.
- Context, not verified: Ableton's manual states that a Live track's device chain is always stereo and a mono input is copied to both left and right, so a track set to the microphone's mono input puts the voice on ch0. The user recalls their Live track input was mono. If so, this defect did not cause the reported wet distortion, which remains unexplained.
- Side effect to note for UI checks: the device-free `--ui-preview` of `VoxChordProcessorTests` builds an undefined-wrapper processor, so it now shows the host-format header (Input hidden). The Standalone app still shows the dropdown.

Build status (agent, at the user's request; generator Visual Studio 18 2026):

- Debug: all targets build, 0 errors. Release: all targets build, 0 errors. No warnings in the changed files; the existing C4819 encoding warnings and the FieldDiagnostics C4459 shadowing warning remain. Logs: `build/stolon-062-{debug,release}-build.log`.
- CTest 2/2 passed in Debug and in Release; all five `input routing:` checks PASS in both. Logs: `build/stolon-062-{debug,release}-ctest.log`.
- Release EXE and VST3 binary report ProductName `Stolon`, FileVersion `0.6.2`.
- Release VST3 SDK extensive validator: 537 passed / 0 failed (`build/stolon-062-release-sdkvalidator.log`). pluginval strictness 10: SUCCESS across 25 test sections, including parameter fuzzing (`build/stolon-062-release-pluginval.log`).
- What the tests do and do not show: the four routing checks pin per-format routing that already behaved this way before 0.6.2 (they guard against regression); the automatable check is the one that covers new behaviour. Hiding the editor dropdown is not covered by any automated test.

User verification pending:

- Standalone: the `Input` dropdown is shown, and Auto / Input 1 / Input 2 / Mix 1+2 behave as before (mic on UR22C Input 2 with `Input 2` or `Auto` reaches the meters and the output).
- VST3 in Live: the `Input` dropdown is absent, its slot is empty, and PANIC is in the same place and size. Note whether `Input Source` still appears in Live's automation chooser.
- A Live Set saved with 0.6.1 opens normally with 0.6.2.
- Optional: confirm the Live track input was mono (`Ext. In` -> `1` or `2`, not `1/2`), and that Stolon's own Input meter moves while singing.

## 0.6.1 Field-report investigation: Glide None, VST3 CPU, wet distortion

Date: 2026-09-19

Investigation status (no plugin behaviour changed in this entry):

- User tested the 0.6.1 VST3 in Ableton Live 12 (Windows 10, UR22C, mic on an audio track, MIDI from a separate MIDI track) and reported three issues. No audio interface is available here, so the reported rig cannot be reproduced directly.
- Added `tests/FieldDiagnosticsMain.cpp` / target `VoxChordFieldDiagnostics` (tooling only, not registered with CTest). A console `AudioProcessor` reports `wrapperType_Undefined`, and `copyInputToDryBuffer` enables the Input Source selector only for `wrapperType_Standalone`, so the harness exercises exactly the code path a VST3 host takes. Log: `build/stolon-field-diagnostics.log`.

Findings:

- **Input routing (confirmed defect).** E1: with the signal only on channel 1, the engine sees -100 dB, detects no pitch and outputs silence, and this is identical for all four Input Source settings. The Input Source parameter has no effect at all on the VST3 path, so the `Input` dropdown visible in the VST3 editor is inert. This is a confirmed defect in its own right and the leading candidate for the reported distortion: if the mic is not on the host's channel 0, Stolon analyses whatever leaks into channel 0 and shifts by a ratio derived from it. Standalone is unaffected because its selector works, which matches the user's report that the VST3 fails far more often. Not yet confirmed as the user's actual cause - it requires knowing their Live track routing.
- **CPU (reproduced; consistent with design, not a VST3 defect).** E4 measured 8.7-19.5% of one logical core at 48 kHz / block 512 across 1-8 voices, both engines, Character 0% and 100%. Cost is almost independent of voice count, consistent with the long-standing finding that YIN detection dominates. The reported "20% at 4 voices" in Live therefore matches what the plugin costs; it is not evidence of a VST3-specific regression. The apparent Standalone/VST3 gap is largely a metric difference: Task Manager divides by all logical processors (on the dev machine one full core reads as 8.3%), whereas a DAW meter shows audio-thread budget, which is close to per-core occupancy.
- **Pitch robustness (not reproduced).** E3 fed a harmonic vocal-like source with noise from 60 dB down to 6 dB SNR: median detected pitch stayed within 15 cents, with zero harmonic-correction activations, zero unvoiced frames and zero ratio-clamp hits, including with a low target note. This is weak negative evidence only - the synthetic source has no consonants, breath or formant transitions, so it does not exercise the failure modes a real voice would.
- **Block splitting (new observation, unexplained).** `processBlock` splits the buffer at every note event, so a DAW's sample-accurate MIDI produces several `render()` calls per block. E2 compared identical audio with 0/4/16/64 extra events per block. Sustain-pedal CC events, which are filtered out before splitting, leave the output bit-identical (diff exactly 0), so the control is clean. Note Off events for an unheld note - a genuine no-op for voice state - change the waveform substantially (difference RMS -12.6 dB against output RMS -17.6 dB) while leaving level statistics nearly unchanged (RMS -17.6 vs -17.7 dB, peak 0.467 vs 0.459). The divergence appears at 4 splits and does not grow at 64. So the engine is not sample-exact under block splitting, but the measurement does not show degradation, and it is not established as a cause of the reported distortion.
- **Glide None (not reproduced; symptom reinterpreted).** `getGlideCoefficient` maps glide to `0.005 + glide^2 * 0.495` seconds: None = 0 ms, Weak (0.15) = 16.1 ms, Strong (0.50) = 128.8 ms. A 16 ms glide is not audibly distinguishable from none, so "the GUI says Weak but it sounds like None" is not a contradiction: the likely reading is that the parameter genuinely stays at 0.15 and the editor is reporting it correctly. The editor re-derives the box from the parameter on its 30 Hz timer, so it will always show the parameter's true nearest setting. That points at the host round trip of `setValueNotifyingHost(0.0)` rather than at the editor logic, but this is unconfirmed: it cannot be observed without a VST3 host.

Not established:

- Whether the user's Live track actually routes the mic away from channel 0.
- Why a write of exactly 0.0 to `glide` would not stick in Live.
- Any mechanism that demonstrably produces the reported wet distortion.

User verification pending:

- Whether Stolon's own Input meter (not Live's track meter) moves while singing, and whether setting the Live track to a mono input on channel 1 changes the distortion.
- Which Character mode and engine were active when the distortion occurred.

## 0.6.1 beta packaging (branch ui/electronica)

Date: 2026-09-12

Implementation status:

- User approved the UI and asked for 0.6.1 to be packaged the same way as before, with the bundled documents brought up to date. No source change in this entry.
- User reports the Standalone startup time is resolved on their machine. The measured cause stands and is now documented rather than fixed in code: the holder opens audio and MIDI devices before the window exists, and loading the installed ASIO drivers dominates. Measured on 2026-09-06: Release full start 1.95-1.98 s, Debug full start 2.40 s, Debug editor-only (no audio/MIDI) 0.37 s, ASIO driver COM creation 0.14 s (Realtek) and 0.66 s (Yamaha Steinberg USB). README and RELEASE_NOTES now state this as expected behaviour.
- Document updates: README gains the startup note, a corrected meter/keyboard description (segmented meter, CLIP readout, keyboard labelled C1-C5) and a build section that no longer pins Visual Studio 17 2022 - 0.6.1 was built with Visual Studio 2026, and any VS2022-or-newer generator works. THIRD_PARTY_NOTICES now says melatonin_blur is linked but unused by the 0.6.x editor, which draws no shadows. RELEASE_NOTES gains the Standalone startup note.
- SPEC corrections for the current implementation: the meter is 14 fixed-colour slots with a dimmed peak-hold slot and a CLIP readout (the old red cap/outline and gradient text described the pre-0.6.1 meter), and the keyboard entry now states MIDI notes 36-84 labelled C1-C5 instead of "C2-C6".

Build and verification status (agent):

- Release build already matched the committed source (artefacts newer than the newest source file); a rebuild confirmed it is up to date. CTest Release 2/2 passed. Log: `build/stolon-pack-release-build.log`.
- `scripts/package-beta.ps1 -Version 0.6.1` produced `release/v0.6.1` with both ZIPs and `SHA256SUMS.txt`. The script's own metadata check (FileVersion 0.6.1, ProductName Stolon) passed for the EXE and the VST3 binary.
- Both ZIPs were expanded and checked: `Stolon.exe` and the VST3 binary are SHA-256 identical to the built Release outputs, the VST3 bundle keeps its `Contents/x86_64-win` and `Contents/Resources/moduleinfo.json` structure, and all four bundled documents (README, RELEASE_NOTES, LICENSE, THIRD_PARTY_NOTICES) match the updated working-tree copies. The recorded SHA256SUMS entries match freshly computed hashes.
- Earlier 0.6.1 verification still applies and was not repeated: Debug and Release builds of all targets, CTest 2/2 in both, VST3 SDK extensive validator 537/537, pluginval strictness 10 SUCCESS.

User verification pending:

- Install and run the packaged ZIPs from a clean location, including a DAW rescan of the VST3.
- The 960 x 588 window on a high-DPI DAW host, and hardware/live acceptance as listed in the previous entries.
- Publication is still the user's call; nothing has been uploaded.

## 0.6.1 UI layout revision after user review (branch ui/electronica, pre-publication)

Date: 2026-09-06

Implementation status:

- Three points from the user's review of the first 0.6.1 UI:
  1. The Spread / Dry-Wet size difference felt wrong. The design spec only asks for Amount to be small and both of the others to be large, so the extra tier was an over-reading. `spreadKnobInset` is removed and both columns are 216 wide, so the two dials are identical; Amount stays the only smaller dial.
  2. The MIDI and Level areas were too tall for their content, which spent the taller window on empty space. The bottom band goes from 224 to 164 and the window height from 640 to 588; width stays 960 because the four-column Harmony row needs it. Harmony keeps its 200 px control row. Meter segments drop from 24 to 14 with a 1.5 px gap to suit the shorter meter, and the warning band is re-cut to the top three slots so the dB mapping is unchanged in intent.
  3. The Type row sat left of centre inside Character. `ParameterComboBox` in caption-left mode now centres caption and box together as one row, so Type and the Amount dial share a centre line. The header Input row is unaffected (its caption plus box already fills the column exactly).
- `Metrics::referenceWidth/Height` are removed from the shared theme: a window size is product-specific, so `StolonLayout` owns it. No other product-independent value moved.
- Layout and one component-drawing constant only. No DSP, parameter, attachment, state or timer change.

Build and verification status (agent):

- Debug and Release: all targets build. CTest 2/2 passed in both configurations. Logs: `build/stolon-ui3-{debug,release}-build.log`.
- Release VST3 SDK extensive validator: 537 passed / 0 failed (`build/stolon-ui3-release-sdkvalidator.log`).
- Device-free captures checked at the new size: `build/stolon-ui3-debug-final.png` (Debug, 962x620 including chrome) and `build/stolon-ui3-release-final.png` (Release). All three review points read as fixed; no clipping, overlap or truncation.
- Release editor idle CPU, device-free, sampled over 5.04 s: 5.27% of one logical core, against 0.62% measured on the previous 0.6.1 capture and 15.27% on the 0.6.0 UI. Idle sampling on a loaded machine is noisy, so treat this as "well below the 0.6.0 UI", not as a precise figure.
- Agent-started preview processes were terminated.

User verification pending:

- Confirm the three review points on the actual display, and the 960x588 window in a DAW and at high DPI.
- Release packaging for 0.6.1 is still not produced; `release/v0.6.0` holds the mid-grey build.

## 0.6.1 Electronica UI system (branch ui/electronica, pre-publication)

Date: 2026-09-06

Implementation status:

- User judged the 0.6.0 mid-grey UI too "AI-looking" and asked for a brush-up before the beta release, working from `ui_ref/STOLON_UI_DESIGN_SPEC.md` and `ui_ref/stolon_ref_0906.png`. Approved decisions: window 860x540 -> 960x640 (fixed, no proportional resize), full file split per design spec section 4, agent builds and self-checks every phase. Direction recorded in `directions/2026-09-06-stolon-ui-electronica.md`.
- Work is on branch `ui/electronica`. `main` stays at 004c338, tag `stolon-0.6.0-mid-grey`; the tested 0.6.0 ZIPs were copied to `release/v0.6.0-mid-grey-ui`. Reverting the whole redesign is `git checkout main`.
- New shared UI layer in namespace `electronica`: `Source/UI/Theme` (Palette/typography/metrics), `Source/UI/LookAndFeel/ElectronicaLookAndFeel`, `Source/UI/Components` (ParameterValueLabel, ParameterKnob, ParameterSlider, ParameterComboBox, ParameterToggle, SectionPanel, LevelMeter, MiniKeyboard, OrganicBackdrop). Stolon-specific parts are `Source/UI/Stolon/StolonGlyph` and `StolonLayout` plus the editor. `Source/VoxChordLookAndFeel.h/.cpp` is removed and `CMakeLists.txt` target_sources updated.
- `PluginEditor.cpp` went from 1287 to 551 lines: it now only places controls and feeds them from the processor. Sections are `SectionPanel` components that own their children, so layout is expressed in panel-local coordinates.
- Visual system: pale blue-gray ground, 88%-opaque panels with hairline borders, no shadow/gradient/glass, muted teal accent reserved for value and state, muted red-brown PANIC, segmented meters, blue-gray keyboard, `StolonGlyph` (one voice separating into four phase-shifted lines) and a faint `OrganicBackdrop`. Knob hierarchy is Dry/Wet > Spread > Character Amount.
- The decorative marketing copy present in the reference image is deliberately NOT implemented (design spec section 2.2); those positions carry a thin rule instead.
- No DSP change. Parameter IDs, plugin/manufacturer codes, APVTS state type, preset compatibility and the internal VoxChord settings location are untouched; every existing attachment was moved, not rewired. Glide keeps its manual sync against the continuous `glide` parameter.
- Performance: the meter now repaints only when its slot count, peak-hold slot, clip state or readout changes, and the keyboard only when the held-note set changes (previously both repainted every 30 Hz frame). Decoration and glyph paths are built in `resized()` only. No audio-thread GUI call, no runtime blur, no animation.
- Removed the never-displayed pitch self-test summary formatting from the editor (both of its `showDebug*` switches were compile-time false, so no visible behaviour changed). The displayed D1 and lead-retune Debug readouts are unchanged, and the MIDI activity string moved into the Debug-only counters line.
- Two build-level issues found and fixed while integrating: the theme accessor could not be called `colours()` because `juce::LookAndFeel::colours` hides it inside a LookAndFeel subclass (renamed to `palette()`), and `JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR` suppresses the implicit default constructor, so `LevelMeter`/`MiniKeyboard` need an explicit `= default`.

Build and verification status (agent):

- Debug: all targets build; CTest 2/2 passed (processor-regression 10.31 s, midi-mapping 3.63 s). Log: `build/stolon-ui2-debug-build.log`.
- Release: all targets build; CTest 2/2 passed. Release EXE and VST3 metadata verified as `Stolon 0.6.1`; the Debug VST3 force-include mechanism was not touched. Log: `build/stolon-ui2-release-build.log`.
- Release VST3 validation: VST3 SDK extensive validator 537 passed / 0 failed (`build/stolon-ui2-release-sdkvalidator.log`), and pluginval strictness 10 reported SUCCESS across 25 test sections with zero failures (`build/stolon-ui2-release-validator.log`).
- Release editor idle CPU, device-free, measured on the test executable's `--ui-preview`: 0.62% of one logical core over 5.04 s, against 15.27% recorded for the 0.6.0 UI under the same method. The change is consistent with the meter and keyboard no longer repainting every frame. This is a short idle sample, not a live audio benchmark.
- Existing C4819 source/dependency encoding warnings remain; no new warnings introduced.
- Three device-free Debug UI iterations were checked by window-only capture (`--ui-preview`): fixed a truncated Input dropdown, dead space under the Harmony row, background decoration that read as hard slivers at panel edges (panels are now slightly translucent), a weak Spread/Dry-Wet size difference, and PANIC text contrast. The MIDI Mapping window was captured separately (`--midi-mapping-preview`) and shares the palette. A Release capture confirmed the Debug-only readouts are absent and the keyboard takes the freed height. All agent-started preview processes were terminated.
- A hung build task from an earlier run was holding `Stolon_SharedCode.pdb` open through two orphaned `cl.exe` processes, which made every rebuild fail with C1041; the orphans were killed. This was an environment issue, not a project or code defect.

User verification pending:

- Judge the new appearance on the actual display and in a DAW, including hover/drag/focus and disabled states, and the 960x640 window in host and high-DPI contexts.
- Audio, latency and live feel are unchanged by design but unverified in use; keyboard/USB and long-session acceptance from the 0.6.0 entry still stand.
- Release packaging for 0.6.1 has not been produced yet: the ZIPs in `release/v0.6.0` are still the mid-grey build. Packaging waits until the look is approved.

## 0.6.0 Reduce UI brightness to mid-grey (pre-publication)

Date: 2026-09-06

Implementation status:

- User found the white UI too bright and requested a midpoint between it and the original dark UI. Changed only palette RGB values and PANIC field colours: mid-grey background/panels, pale-grey dial/value faces, darker readable text and retained sky-blue accents. Main and Mapping layouts, drawing paths, interaction, DSP and parameter IDs are unchanged. No new class or dependency.
- Updated SPEC and release notes. Public beta version remains 0.6.0 as requested. The white UI is retained in commit ce1097b and release/v0.6.0-white-ui; the original dark baseline remains tagged stolon-0.6.0-before-ui.

Build and verification status (agent):

- Debug/Release Standalone and VST3 builds succeeded. Existing C4819 encoding warnings remain. Logs: build/stolon-mid-{Debug,Release}-final.log.
- Final hardware-free Debug screenshots checked: build/stolon-mid-final-ui.png and build/stolon-mid-final-midi-mapping.png. No new clipping, overlap or control-position changes; the pre-existing Debug diagnostic ellipsis remains. Owned previews terminated.
- Rebuilt release/v0.6.0 ZIPs and SHA256SUMS.txt. This is a colour-only change: no new tests or repeated DSP/validator runs; the previous functional regression results remain recorded in the preceding entry.

User verification pending:

- Check perceived brightness on the user's display and in the DAW. This is a visual adjustment, not a claim about eye health. Spora unchanged; no website upload.

## 0.6.0 Distribution-site UI refresh (pre-publication)

Date: 2026-09-06

Implementation status:

- User requested a different visual atmosphere based on http://127.0.0.1:4321/vst-distribute/, keeping every control in place and retaining sky blue as an accent. Inspected the local HTML/CSS and a headless browser screenshot (build/site-reference.png); the optional new frontend skill was unnecessary for this JUCE-only styling change.
- Completed and committed the functional 0.6.0 baseline first: 4e5d426, tag stolon-0.6.0-before-ui. Its tested ZIPs are preserved in release/v0.6.0-before-ui. This separate UI commit can be reverted without removing MIDI recovery, renaming or packaging fixes. Version stays 0.6.0 per the user's public beta version instruction; no public release has been uploaded.
- Replaced dark surfaces/soft shadows with light neutral panels, white dial faces, ink text and fine outlines. Sky blue marks control values/active states. PANIC keeps red emphasis; meter upper bands retain amber/red. Mapping and Standalone chrome share the palette. No control bounds, fonts, layout calculations, parameter IDs, mapping behavior, DSP or audio latency changes.
- Removed unused shadow members and their public header dependency. The first Mapping-test compile found that obsolete blur include; removed it rather than broadening the test target's dependencies. LookAndFeel pointers are cleared before their owners are destroyed.
- Source-level comparison confirms the main editor resized/layout function matches the before-ui tag exactly. Screenshots before/after have identical window dimensions (main 862x572, Mapping 782x442); dark-to-light changes introduce no new clipping. Debug-only diagnostic strings retain their pre-existing ellipsis and are absent from Release.

Build and verification status (agent):

- Final Debug/Release EXE, VST3 and both test targets built successfully; CTest 2/2 suites passed in each configuration. Final Release extensive VST3 validator passed 537/537. Existing C4819 encoding warnings remain. Logs: build/stolon-ui-final-{Debug,Release}-{build,tests}.log and build/stolon-ui-final-validator.log.
- New UI ZIPs created in release/v0.6.0 with SHA256SUMS.txt; expanded binaries match their built Release originals. Before-design ZIPs remain in release/v0.6.0-before-ui. Final Debug captures: build/stolon-final-ui.png and build/stolon-final-midi-mapping.png; all owned previews were stopped.
- Debug device-free idle sample measured 44.55% of one logical CPU over 5.02 seconds. This is not production/audio CPU. Added --ui-preview to the processor test executable only to inspect the Release editor without opening audio/MIDI or user settings; its dialog owns the editor and is destroyed before the heap-owned processor. Release device-free editor measured 15.27% of one logical CPU over 5.01 seconds. This short idle sample is not a before/after comparison or live audio benchmark. Release-only editor capture: build/stolon-release-ui.png; no diagnostic text, clipping or control overlap observed. Preview terminated. The updated test executable built in Debug/Release and normal CTest passed again (2/2 each); it is not shipped in either ZIP.

User verification pending:

- Assess the new appearance and hover/drag/focus states in actual use; DAW/high-DPI display and audio/hardware acceptance remain unverified. Spora has not been modified.

## 0.6.0 Stolon beta packaging and performance-input recovery

Date: 2026-09-06

Implementation status:

- User approved three release-readiness fixes and explicitly selected version 0.6.0. Prior authorization for autonomous regression/build verification applies.
- Standalone device polling now snapshots every enabled/available input, not just mapping profiles. Loss/disable requests the existing atomic global Panic on the observed transition. Remaining input activation is preserved; unchanged polls and added/reconnected inputs do not issue Panic. Existing one-second poll and message-thread ownership are retained; no new DSP path, callback allocation/lock or per-device voice abstraction.
- Five regression checks cover unprofiled input disable, USB disappearance while still enabled, unchanged input sets, reconnection and absence of repeated Panic/automatic selection.
- Public UI, product/vendor metadata and Release binary names are Stolon; Debug VST3 is Stolon_dbg. Internal CMake targets, manufacturer/plugin codes, APVTS IDs/state type and user-settings directory remain unchanged for compatibility. No DSP or latency changes.
- Added hardware-free Debug main-editor preview alongside the existing Mapping preview. Added RELEASE_NOTES.md and scripts/package-beta.ps1; updated README/SPEC. Packaging checks binary product/version and creates complete VST3-bundle/Standalone ZIPs with README, notes, licenses and SHA-256 list. Existing 0.5.0 staging remains historical and is not overwritten.

Build and verification status (agent):

- Debug and Release EXE/VST3/processor/mapping test builds succeeded. CTest passed both suites in both configurations, including five new performance-only input-loss checks. Debug VST3 validator: 47 passed; Release extensive validator: 537 passed; zero failures. Existing C4819 source/dependency encoding warnings remain.
- Release EXE/VST3 metadata verified as Stolon 0.6.0. Old/new VST3 class IDs match. Both release/v0.6.0 ZIPs were expanded separately and binary SHA-256 hashes match the built Release outputs; VST3 directory structure is retained. SHA256SUMS.txt accompanies the ZIPs. Logs: build/stolon-{debug,release}-{build,tests,validator}.log.
- Final Debug Standalone refresh and before-design screenshots are recorded in build/stolon-debug-final.log and build/stolon-before-{ui,midi-mapping}.png. Hardware-free preview only; no real audio/device acceptance claimed.

User verification pending:

- Real keyboard held-note disable/USB unplug/reconnect (including a keybed never selected in Mapping). Observed loss clears all voices within the polling interval; replay notes on other still-enabled inputs.
- APC/UR22C with Spora/DAW coexistence, high-DPI DAW UI, replacement of an existing VoxChord project, and long-session live/audio acceptance. No website upload performed.

## 0.5.7 Neutral mode tooltip and Spora handoff

Date: 2026-09-06

Implementation status:

- Removed the device example from the Relative tooltip: it now reads "Relative: increments from encoders." Absolute guidance and the mode-mismatch notice are unchanged. This is a wording-only change; no custom class, mapping, parameter, DSP, input or persistence changes.
- Created directions/2026-09-06-spora-midi-mapping-prompt.md as the user-requested handoff prompt (ignored internal direction). It fixes input activation vs Learn selection, all enabled profiles, per-port source identity/conflicts, shared relative accumulation, per-binding Pickup, bounded callback lifetime, persistence and failure handling. It specifies the exact final GUI strings, tooltip, dimensions, colours and forbidden obsolete text, with the VoxChord source files as references. Spora targets/switch/Note behaviour are explicitly product-specific rather than inferred from VoxChord's five targets.
- Changed Source/MidiMappingPanel.h, CMakeLists.txt, SPEC.md and TESTLOG.md. Version 0.5.7. Spora files have not been modified; the output is a prompt for its separate implementation task.

Build and verification status (agent):

- Debug/Release EXE, VST3 and Mapping tests built successfully. Both standard-path EXE PE versions verified as 0.5.7. Existing Mapping suite passed: Debug 119 checks, Release 118, zero failures. No DSP or protocol change; no additional DSP/SDK validator tests were added for this wording-only change.
- Device-free Debug preview layout checked in build/shared-midi-hover.png. Disabled mode controls in this empty-device preview did not expose the tooltip, so its text was verified in source and the actual Release binary: new text present, old device-example text absent. Owned preview terminated. Existing dependency C4819 warnings remain; no build errors.
- No VoxChord process was running when the Release build began, so this iteration updates the standard Release/Standalone/VoxChord.exe instead of a separate versioned folder.
- Logs: build/shared-midi-{debug,release}-build.log and shared-midi-{debug,release}-{tests,details}.log. No new tests were added for the wording-only change.

User verification pending:

- Use build/VoxChord_artefacts/Release/Standalone/VoxChord.exe (0.5.7) and hover a MODE selector; the example device name should be absent. Provide the handoff prompt to the Spora implementation session. Its product-specific target list and any switch/Note requirements must be resolved there.

---

Older entries (0.1.0 to 0.5.6) are in `TESTLOG-archive/TESTLOG-0.1.0-0.5.6.md`.
