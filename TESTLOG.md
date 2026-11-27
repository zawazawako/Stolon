# VoxChord Test Log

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


## 0.5.6 Remove nonessential Mapping status text

Date: 2026-09-06

Implementation status:

- User requested removal of the normal Enabled banner, mode suffix numbers, MODE/STATUS wording, small text below mode selectors and the 7-bit CC footer. The number/footer/header renames already existed in 0.5.5; the user's running standard-path EXE was still 0.5.4. This iteration additionally removes the entire per-row status Label and the normal Connected status message.
- Retained a single essential input-activation/Learn instruction under the port selector. Unavailable-input/save-error notices replace this instruction when needed. Removed received-CC diagnosis from the port tooltip; it remains internal for diagnostics/tests.
- Mode selectors display only Absolute and Relative, under MODE. Their tooltips explain absolute position values vs relative increments (APC example), and warn that a mismatch with the controller's mode may cause incorrect operation. No permanent protocol/specification paragraph or small Active/Pickup/Offline text remains. Dropdowns are vertically aligned with Learn/Clear.
- Changed Source/MidiMappingPanel.h, Source/StandaloneMidi.cpp (normal status string only), CMakeLists.txt, README.md, SPEC.md and TESTLOG.md. No new classes, no changes to mode defaults, saved bindings, MIDI decoding, pickup, device activation, threads, DSP, parameters or latency. Version 0.5.6.

Build and verification status (agent):

- Debug and Release EXE/VST3/mapping-test builds succeeded; both new EXE PE versions verified as 0.5.6. Existing Mapping suite passed with 119 Debug checks and 118 Release checks, zero failures. The UI-only change did not require additional DSP tests or SDK validator runs.
- Device-free Debug preview captured at build/minimal-ui.png (782x442), explicitly filtered by the owned preview PID to avoid the user's old Release window. Verified that protocol/footer/banner and small per-row state text are absent; MODE dropdowns align with Learn/Clear and the single instruction fits. Owned preview was terminated. Tooltip content was checked in source; actual controller operation/subjective UI use remains user verification.
- Because the user is running the standard Release/Standalone/VoxChord.exe, the new Release EXE is built to Release/Standalone-0.5.6/VoxChord.exe through a command-scoped MSBuild OutDir override after dependencies build. No persistent build configuration changes and no interruption or overwrite of the user's running old app.
- Logs: build/minimal-debug-build.log, minimal-release-build.log, minimal-release-standalone-build.log and minimal-{debug,release}-{tests,details}.log. Build logs contain existing dependency code-page C4819 warnings; no compiler/link errors.

User verification pending:

- Exit the old app and launch build/VoxChord_artefacts/Release/Standalone-0.5.6/VoxChord.exe to see this UI. The standard Release/Standalone path remains old while it is running. Confirm minimal text and hover a MODE selector to read the short choice guidance and mismatch notice. Saved APC assignments remain Relative without relearning.


## 0.5.5 Compact MIDI Mapping text

Date: 2026-09-06

Implementation status:

- User confirmed 0.5.4 receives both APC keybed and knob input. User then asked what Relative (1/127) and Absolute/Pickup mean and requested fewer persistent explanations on the Mapping GUI. Absolute remains supported because position-based CC controllers require a different interpretation from APC relative increments; no speculative claim about actual customer usage rates was made.
- Renamed displayed modes to Absolute and Relative, omitting protocol numbers. Removed always-visible input instructions, Last CC/no-CC diagnosis and the specification footer. Moved input activation and CC diagnosis into the port selector tooltip; mode tooltips describe positional knobs vs incremental encoders. Added an owned JUCE TooltipWindow so those hints actually display in this dialog.
- Kept compact Connected/unavailable/save-error text and row state Active/Pickup/Offline. Empty/no-selection state has no redundant prompt below the selector. Save failures remain visible without an orphan separator. Header now says MODE. Panel height reduced from 442 to 380; window from 472 to 410; added a gap between selector and Refresh.
- Modes, default Absolute, saved assignments, input activation, relative encoding, pickup rules, threading and all DSP/parameter behaviour are unchanged. For this APC use saved Relative. No new custom class; only an existing JUCE TooltipWindow member. Updated the existing GUI test's mode-label lookup; no new tests for cosmetic text.
- Changed Source/MidiMappingPanel.h, StandaloneMidi.h/.cpp (status text only), StandaloneApp.cpp (window height), tests/MidiMappingTests.cpp (label lookup), CMakeLists.txt, README.md, SPEC.md and TESTLOG.md. Version 0.5.5.

Build and verification status (agent):

- Final Debug and Release EXE/VST3/mapping-test builds succeeded. Existing MIDI Mapping suite passed: Debug 119 checks, Release 118, zero failures; includes actual panel Learn/Relative callbacks and multi-input regressions. The source changes are UI/status formatting only; no new DSP tests or repeated SDK validator run were needed.
- User Release 0.5.4 remained open. Built the new Release EXE into build/VoxChord_artefacts/Release/Standalone-0.5.5/VoxChord.exe using a command-scoped MSBuild OutDir override with BuildProjectReferences=false after its dependencies had built. No persistent build configuration change, no termination or overwrite of the running user EXE. Standard Release/Standalone/VoxChord.exe remains 0.5.4. Both the Debug and separate new Release PE versions were verified as 0.5.5.
- Device-free Debug preview captured as build/compact-ui.png (782x442). The owned preview PID was explicitly selected so the user's running Release Mapping window could not be captured by mistake. Persistent explanatory paragraphs are absent; selector, controls and labels fit. Owned preview terminated; user's Release application left running.
- Logs: build/compact-{debug,release}-build.log, compact-debug-final-build.log, compact-release-standalone-build.log and compact-{debug,release}-{tests,details}.log. Existing dependency code-page C4819 warnings remain.

User verification pending:

- After exiting the old app, use build/VoxChord_artefacts/Release/Standalone-0.5.5/VoxChord.exe to review reduced text and hover tooltips in the updated Release Mapping dialog. Actual APC hardware operation remains user-verified on 0.5.4, not re-observed by the agent after this cosmetic change.


## 0.5.4 Preserve active MIDI inputs and map multiple controllers

Date: 2026-09-05

Evidence and cause:

- User observed that choosing MIDIIN2 in Mapping unchecked the APC product-name port in Active MIDI Inputs, stopping keybed input. The previous adapter conflated selected edit/Learn profile with device activation: disconnect(true) disabled the old port when openedForMapping was set. Relative decoding was unrelated to that checkbox change.
- User approved separating input activation from edit/Learn selection, and allowing independent controllers to operate the same target. Implementation and Debug/Release builds/tests were explicitly authorised, overriding the default user-build setting.

Implementation status:

- Removed enable/disable from MidiDevices and removed Mapping connect/disconnect/Retry ownership. Active MIDI Inputs in the existing AudioDeviceManager is the sole activation authority. Mapping selection, Learn and shutdown never acquire/release a port or alter its checkboxes. Refresh observes availability only.
- Added fixed Receiver slots (maximum 16, matching the existing saved-profile limit) with stable callback addresses and per-port Last CC snapshots. All enabled saved profiles receive concurrently; the selected ID only controls editing/Learn. No profile selected and a hidden/closed Mapping window both leave existing mappings active. Disconnected saved profiles remain selectable; devices are never substituted by name.
- Core retains five shared target accumulators/mailboxes and per-device bindings/Pickup state. Source identity is stable port ID + channel + CC. Same source on one port retains replacement confirmation; the same parameter/source numbers on separate ports are independent assignments. Relative increments accumulate in serialised dispatch order before coalescing; they cannot overwrite each other using private device values. A controller changing a target rearms other controllers' Pickup for that target.
- Editing/Learn re-arms the edited port; other ports preserve their Pickup and fractional motion unless a shared pending target must be invalidated. Review found and corrected an intermediate implementation that globally rearmed controls on another port's Learn. Preset/actual input-set changes invalidate all pending controls. Existing global Panic is retained on observed input loss/disable, never on editor selection. As before, this safety recovery can release notes held on another keyboard.
- Reused JUCE AudioDeviceManager's existing midiCallbackLock: dispatch across all ports is serialised and removeMidiInputDeviceCallback waits for in-flight callbacks. All receivers are detached before callback-owned state mutation/destruction. No new callback lock, GUI call, APVTS setter, heap allocation or I/O was introduced. Five latest values are applied on the existing 5ms message-thread timer through APVTS; GUI remains 10Hz. No DSP, parameter IDs/ranges, supported targets, VST3 mapping policy, audio buffers or reported latency changed.
- Expanded fake input boundary to model two independent active ports with the same serialised dispatch contract. Added duplicate-across-device, additive relative motion, independent Pickup, selected-only Learn, no-selection, saved-profile restart, unavailable profile editing, concurrent floods, held-note survival and lifecycle tests. Existing conversion, corruption/save failure, DSP/processor and allocation tests retained.
- Changed Source/MidiMapping.h, StandaloneMidi.h/.cpp, MidiMappingPanel.h, StandaloneApp.cpp (preview seam only), tests/MidiMappingTests.cpp, CMakeLists.txt, README.md, SPEC.md and TESTLOG.md. Added nested Receiver and fixed Core device/state records; no new framework or dependency. Version 0.5.4. Approved direction: directions/2026-09-05-multi-input-mapping.md (ignored).

Build and verification status (agent):

- Debug final build succeeded; CTest 2/2 suites passed, 144 checks (25 processor + 119 mapping), zero failures. MIDI control CRT heap operations: zero. Debug control latency: n=100, median 5.048ms, p95 6.673ms, max 11.809ms; no physical device/audio scheduling included.
- Release final EXE/VST3 and test builds succeeded; CTest 2/2 suites passed, 142 checks (24 processor + 118 mapping), zero failures. Release receive-to-APVTS: n=100, median 3.301ms, p95 6.257ms, max 7.593ms. Core benchmark: 111.46ns/event, 111.457ms/million absolute events. This is a control-path microbenchmark, not whole-application live-audio CPU or device latency measurement.
- Steinberg SDK validator: Debug 47 passed/0 failed; Release extensive 537 passed/0 failed. Version 0.5.4 verified in both Standalone PE files.
- Initial Debug command named a nonexistent final regression target after successfully building EXE/VST3/mapping tests; corrected to VoxChordProcessorTests and completed its build and tests. Dependency C4819 code-page warnings remain in full builds; final incremental source builds have no compiler warnings/errors observed.
- Used the device-free Debug Mapping preview for visual verification. New activation guidance, edit-port dropdown, five rows and Refresh fit without clipping; Retry is absent. Only the owned application window was captured (build/multi-ui.png), and that preview process was terminated. Visible-panel Learn/Relative interaction remains exercised by the automated tests.
- Logs: build/multi-{debug,release}-build.log; multi-debug-processor-build.log; multi-{debug,release}-final-build.log; multi-{debug,release}-{tests,details,validator}.log. No hardware settings or user's mapping file were modified during tests.

User verification pending:

- Run build/VoxChord_artefacts/Release/Standalone/VoxChord.exe (0.5.4). In Options -> Audio/MIDI Settings -> Active MIDI Inputs, enable both APC Key 25 and MIDIIN2(APC Key 25). Select MIDIIN2 in Mapping and retain Relative (1/127) on APC rows. Existing assignments need no re-learning.
- Confirm both input checkboxes remain checked while switching Mapping selection and closing/reopening its window; hold/play keys while turning knobs. Test saved settings after application restart. Actual APC simultaneous keybed/knob live-audio performance has not been observed by the agent in this iteration.
- Hardware USB unplug/replug, driver busy states, Spora/DAW coexistence and listening/subjective control response remain real-device checks. Reconnect/re-enable through Audio/MIDI Settings (toggle the affected input off/on if its driver handle is stale); Mapping no longer opens or retries devices. Physical availability is polled on the GUI timer (up to 1s); short hardware outages not exposed by OS/driver enumeration cannot be inferred. Global Panic remains available.


## 0.5.3 APC relative encoder interpretation fix

Date: 2026-09-05

Evidence and cause:

- User reported that APC Key25 keys worked but turning knobs during Learn did nothing. Follow-up established that selecting `MIDIIN2(APC Key 25)` allowed learning, but rotation jumped between extreme values. Keybed reception did not establish that the knob/control port was selected.
- Read the saved mapping and traced the actual JUCE input dispatch, control callback and panel timer. A new visible-panel regression exercised Learn's button callback and automatic timer confirmation; the original 0.5.2 code passed this test. The GUI confirmation path was therefore not demonstrated faulty. Previous tests had called `acceptLearn()` directly and did not cover that UI path.
- With user cooperation, a temporary, device-only JUCE monitor opened the APC MIDIIN2 port, without audio acquisition. It recorded CC48 values: 1/2/3 on one direction and 127/126/125/124 on the other. Example at second 51: 1 x39, 2 x7; at second 52: 125 x1, 126 x5, 127 x40 alongside positive values. Raw evidence remains in ignored `build/apc-cc-monitor.log`. The temporary monitor branch was removed from the test source after capture.
- Root cause of extreme values: 0.5.2 supported only absolute CC, so relative +1 was interpreted as 1/127 of the range and relative -1 (127) as full scale. The actual encoder requires signed increment/decrement interpretation. Manufacturer corroboration: the [APC Key25 mk2 protocol, final page](https://cdn.inmusicbrands.com/akai/attachments/APC%20Key%2025%20mk2%20-%20Communication%20Protocol%20-%20v1.1.pdf) lists the keybed on port 0 and relative CC48-55 knobs on port 1. Runtime capture, rather than an assumption about the user's hardware revision/name, determined this fix.

Implementation status:

- Added an explicit per-binding `Relative (1/127)` mode alongside existing `Absolute / Pickup`. User's current request supersedes the earlier beta exclusion only for this observed relative encoding; other formats, MIDI output/LED and generic routing remain excluded.
- Decode 1-63 as positive steps and 65-127 as negative steps; 0/64 are neutral. Each step is 1/127 of the existing normalised parameter range. Relative mode starts from the current APVTS value without Pickup and retains fractional motion across normal parameter snapping.
- Accumulate every relative event in the callback's fixed per-target state and publish the resulting bounded target in the existing epoch-tagged mailbox. Merely keeping the latest relative CC would discard rotation steps, so coalescing happens after accumulation. Clamp on every step to avoid overshoot debt and allow immediate reverse motion at an endpoint.
- Mouse/preset changes invalidate pending commands and reset the relative starting value. Mode changes detach/reconfigure before accepting further input. Learn's capture event still leaves tone unchanged and preserves the chosen mode when registering a binding.
- Persist the mode as `relativeTwosComplement`, accepting old `pickup` entries without changing parameter IDs, target scope or preset state. Existing assignments default to their saved mode; no guessing or migration based on device names or CC endpoint values. Already learned rows only need their mode changed, not re-learning.
- Added a bounded atomic Last CC snapshot, displayed at the existing 10Hz GUI refresh, to distinguish a selected port with no knob CC from a working control port. No callback logging, heap allocation, additional lock, audio buffer or DSP path was introduced. The generic MIDI receiver still uses only the selected input; it does not acquire another port automatically.
- Changed files: `Source/MidiMapping.h`, `StandaloneMidi.h/.cpp`, `MidiMappingPanel.h`, `StandaloneApp.cpp` (dialog height only), `tests/MidiMappingTests.cpp`, `CMakeLists.txt`, `README.md`, `SPEC.md`, `TESTLOG.md`. No new production classes; one Mode enum added. Version 0.5.3; DSP, performance Note/reset handling, VST3 mapping policy and reported latency remain unchanged.

Build and verification status (agent):

- Debug/Release EXE, VST3, processor regression and MIDI mapping tests built successfully in the existing VS18 2026 x64 tree. Both EXE PE versions verified as 0.5.3. Existing JUCE/Harfbuzz code-page C4819 warnings remain; no new mapping-source compiler errors/warnings.
- Final CTest: Debug 2/2 suites, 122 checks passed (25 processor + 97 mapping); Release 2/2, 120 checks (24 + 96). Zero failures. Tests cover recorded relative directions/acceleration, all five real APVTS ranges, no movement on Learn, accumulated fast rotation, endpoint clamp/reversal, neutral input, external edit invalidation, fractional accumulation, mode persistence, Last CC and existing absolute Pickup/failure/lifecycle cases.
- Real visible-panel test chooses Relative through the ComboBox, invokes Learn's button callback, delivers CC48, allows the actual UI timer to register it, then feeds 1/127. Changes remain within 0.02 normalised units of the starting value instead of jumping to endpoints. A first test assertion incorrectly assumed its starting value was 1 despite the preceding Debug allocation stress test; corrected the fixture to compare with the actual pre-GUI value, with no production change.
- Debug CRT hooks retained zero heap operations in the control callback and existing audio callback coverage. Release control timer test: 100 updates, receive-to-APVTS median 5.465ms, p95 6.590ms, max 7.799ms (no audio/device latency included). Core benchmark: 14.058ms/million absolute events; this is not a whole-application CPU measurement.
- Final Steinberg validator: Debug 47 passed / 0 failed; Release extensive 537 passed / 0 failed.
- Device-free Debug preview captured and visually checked: mode dropdowns, state text and Last CC fit the five-row window. `build/relative-ui.png`; only the application window was captured, and the owned preview was terminated. Logs: `build/relative-{debug,release}-{build,tests,details}.log`, `build/relative-gui-{debug,release}-build.log`, `build/relative-{debug,release}-validator.log`.

User verification pending:

- Run `build/VoxChord_artefacts/Release/Standalone/VoxChord.exe` (0.5.3). In Options -> MIDI Mapping choose `MIDIIN2(APC Key 25)` and set each APC knob's row to `Relative (1/127)`. Existing learned rows do not need Learn again. Keep the separate keybed input enabled in Audio/MIDI Settings.
- Turn right/left slowly, then faster: verify incremental movement and immediate reversal without min/max jumps; Last CC should show the control input's values. Repeat after mouse changes, state load and restart. For positional controllers continue using Absolute / Pickup.
- Actual raw APC reception was observed in this iteration; post-fix live-audio operation, subjective sensitivity, USB hotplug and Spora/DAW coexistence are not established by the automated tests. A request for the user's 0.5.3 knob verification was sent after checking the generated EXE version.
## 0.5.2 Standalone MIDI CC Mapping with Pickup

Date: 2026-09-05

Implementation status:

- User authorised design, implementation, builds and tests. The final target scope is exactly Input Gain (`inputGainDb`), Output (`outputLevel`), Character Amount (`character`), Spread (`spread`) and Dry/Wet (`dryWet`). Glide, switches, choices, Input Source and Panic have no custom assignment. Direction: `directions/0905_1.md` (ignored local working document).
- Added Standalone Options -> MIDI Mapping: device selection, Refresh/Retry, channel/CC, Pickup status, Learn, duplicate-source replacement confirmation and Clear. Closing cancels Learn. VST3 uses DAW mapping. Source inclusion was checked in generated VST3/shared projects: the custom application and mapping implementation are absent.
- Kept AudioDeviceManager as the sole device owner. Existing enabled performance inputs are reused and other inputs preserved. The selected controller's notes still play voices. Only supported Note On/Off and CC120/121/123 enter JUCE's existing performance collector; control CC floods do not fill it.
- Code evidence: JUCE APVTS `ParameterAdapter::LockedListeners::call()` takes a CriticalSection. Accordingly the control callback only performs fixed lookup, Pickup and atomic publication; a 5ms message-thread timer calls the usual parameter setter/gesture notifications. No new audio callback buffer, allocation, lock, file access or per-sample mapping work. JUCE's pre-existing MIDI dispatch/collector locks remain.
- Five latest-value mailboxes bound pending work to five parameter writes per timer tick. Pickup observes each CC before coalescing, retaining rapid crossing-and-return. External APVTS edits invalidate pending values. The generic processor state revision ensures same-value preset loads also re-arm before pending controls apply.
- Review correction: Learn/cancel/clear/reconnect must re-arm against the current APVTS value, including values last written by MIDI. Centralised this snapshot in `configure()` and added a regression that previously would have acquired against an obsolete value.
- Review correction: a shared MIDI input can retain a stale handle after unplug. Detach synchronously before closing/resetting; physical loss closes the stale selected handle, while explicit Retry reopens the selected handle even if a short hotplug gap was missed by polling. No automatic reconnect loop. Port closure/disconnection requests global Panic; this may also release notes held on another keyboard. Audio remains running on MIDI failure.
- Per-user versioned XML lives at `%APPDATA%/VoxChord/midi-mapping.xml`, separate from presets and executable location. Stable device/parameter IDs; maximum 64KiB, 16 profiles, five bindings each; validated channel/CC/mode/duplicates; DTD rejected. Atomic temporary-file replacement reports save failure while retaining live assignments. Concurrent instances do not merge file edits (last successful save wins).
- Standalone reset preserves processor identity so mapping/dialog references stay valid; playback stops during reset. Mapping windows/callbacks are destroyed before processor/device manager. No blanket exception handler, driver-isolation process or additional DSP route was added. Existing parameter IDs/ranges, plugin codes, DSP, and reported latency (0 samples) remain unchanged.
- Added production classes: `mapping::Core`, `StandaloneMidi`, `MidiDevices`/`ManagedMidiDevices`, `MidiMappingPanel`, `MappingWindow`, `StandaloneWindow`, `StandaloneApp`; the Debug preview uses a device-free `PreviewDevices`. The application/window classes adapt JUCE's existing Standalone lifecycle rather than copying JUCE audio/device code.
- Changed files: `CMakeLists.txt`; `Source/PluginProcessor.h/.cpp`; new `Source/MidiMapping.h`, `Source/StandaloneMidi.h/.cpp`, `Source/MidiMappingPanel.h`, `Source/StandaloneApp.cpp`; new `tests/MidiMappingTests.cpp`; `README.md`, `SPEC.md`, `TESTLOG.md`. Version is 0.5.2. Public branding remains VoxChord; existing 0.5.0 ZIPs are not repackaged in this iteration.

Build and verification status (agent):

- Final Debug and Release builds succeeded for VST3, Standalone, processor regression and MIDI mapping tests, using the existing Visual Studio 18 2026 x64 build tree. Both Standalone PE file versions are 0.5.2. Initial module recompilation emitted existing JUCE/Harfbuzz C4819 warnings; final incremental mapping builds emitted no compiler warnings.
- Final CTest: Debug 2/2 suites passed, 100 checks total (25 processor + 75 mapping); Release 2/2 passed, 98 checks (24 processor + 74 mapping). No failures. The two extra Debug checks are current-thread CRT heap hooks.
- Mapping coverage: all 128 CC values for all five real APVTS parameters; endpoints/snapping/direction; Pickup, rapid crossing-and-return and immediate waiting status; wrong channel/invalid events; first Learn event without tone change; duplicate cancel/replace; Learn/cancel after MIDI-written values; same-value preset load; mouse-equivalent APVTS edits; million-CC flood/latest-only delivery; acquisition failure/no reconnect loop; preserving other input and preventing double-open; unplug/shared stale handle/explicit Retry; concurrent flood with rearm/destruction; panel destruction/recreation; restart persistence; invalid/oversized/DTD settings; save failure; supported performance-message filtering; zero reported latency.
- MSVC Debug CRT hook: zero heap operations in 10,000 control callback dispatches. Existing processor regression also retained its zero-allocation audio callback check with long SysEx/chunked MIDI. This does not claim visibility into every OS/driver allocator.
- Final Release core microbenchmark: 1,000,000 events in 17.500ms (17.50ns/event). Earlier runs were approximately 12ns/event; timings are environment-dependent and measure the core, not total device/audio CPU load. Debug final sample: 48.715ms/million.
- Actual JUCE message-loop timer measurement, no hardware, 100 updates: Release receive -> APVTS median 5.486ms, p95 6.569ms, max 7.076ms; Debug median 5.465ms, p95 6.617ms, max 7.057ms. This excludes device/driver transport, audio-block scheduling and existing smoothing; it is not a hard timing guarantee.
- Steinberg VST 3.8.0 validator on final bundles: Debug 47 passed / 0 failed; Release extensive (`-e`) 537 passed / 0 failed. Both report 0.5.2. Debug remains VoxChord_dbg.
- Started the Debug `--midi-mapping-preview` without audio/MIDI acquisition. Captured and visually inspected only the mapping window: all five rows, device/status area, Learn/Clear and explanatory text fit. Artifact: `build/mapping-ui-01.png`. The owned preview process was terminated after inspection. Panel recreation is also tested; interactive hardware Learn/dialog operation still needs the following manual pass.
- Logs: `build/midi-final-{debug,release}-{build,tests,details}.log`, `build/midi-fixture-{debug,release}-build.log`, `build/midi-{debug,release}-validator.log`.
- Final Release SHA-256: exe `DFE2BEDD40D307BD691EE558255AE93C1B56BC8C5A51471CB3CA4852829B1069`; plugin binary inside bundle `4BF166EA4BAE966C3FA36C62E32750A3C7C4B078EF39B419683E82817E5A0A93`.

User verification pending:

- Launch Release Standalone with the APC Key25 and UR22C/Yamaha Steinberg USB Driver. Options -> MIDI Mapping: select the APC, Learn each of the five controls and verify that registration itself leaves the sound unchanged, then cross the current value to acquire Pickup. Confirm the displayed channel/CC and Clear.
- Assign a used channel/CC to another row: Cancel must retain both existing assignments; Replace must leave just the new target. Close/reopen the window while Learn or the confirmation is active; no delayed confirmation should change a later assignment.
- Move a mouse control and load/reset a preset; Pickup should wait again, including loading the same preset. Quit/restart and verify mappings restore independently from tone presets. Confirm notes, Note Off, Panic and CC reset behaviour while mapping is active.
- Unplug/reconnect the APC while sustaining notes. Audio should continue, notes should clear, assignments should remain, and Retry should reconnect without applying pre-disconnect controls. Repeat a quick unplug/replug then explicit Retry. Repeat while Learn is pending and while closing the application.
- Run Spora and DAW alongside Standalone in both launch orders, then close one application. Where the driver is exclusive, unavailable MIDI is an acceptable visible state; audio/settings must stay usable. Driver sharing and driver-internal hangs/crashes cannot be guaranteed by this application.
- Confirm live sound, parameter smoothing/clicks, total CPU load and controller feel during simultaneous microphone audio and dense MIDI at 64/128 samples. Automated tests and device-free preview do not establish these real-device results.
- Public Stolon rename, sister-project UI unification and final beta release packaging/publication remain subsequent work.
## 0.5.1 Pre-publication stability fixes and small refactor

Date: 2026-09-05

Scope: User-authorized autonomous critical-issue investigation, fixes, regression verification, then a small refactor. No UI redesign or Stolon rename in this iteration. Existing parameter IDs, plugin/manufacturer codes, APVTS state tag, engine selection and reported latency (0 samples) are preserved.

Evidence and fixes:

- Added `VoxChordProcessorTests`, which links the real shared plugin processor. Before changing production code, all five initial checks failed: short host blocks in Classic and PSOLA, oversized dry blocks, in-block short-note audibility, and MIDI timestamps vs explicitly split reference callbacks. The two short-block waveform errors were 0.127418980 and 0.139464423; both became exactly 0 after the fix.
- `PluginProcessor::processAudioRange` renders non-owning views of the actual interval length, splitting oversized callbacks by existing scratch capacity. Previously the engine consumed the full prepared size on short/zero callbacks, while oversized callbacks lost audio and passed an invalid length into the peak meter. Buffer allocation remains in prepare; a zero preparation hint provisions one sample. Zero-sample callbacks do not advance DSP.
- Supported MIDI is applied at its sample offset after rendering preceding audio. This preserves short notes whose Note On and Note Off occur inside one host callback. SysEx/unrelated MIDI is filtered using the non-owning metadata before `getMessage()`, eliminating the long-message malloc/free path. Existing channel-agnostic allocation, controller resets and envelope-based note release/Panic remain intact.
- Added host `reset()` for note state, DSP/filter/delay history, meters and published snapshots; release additionally frees processor scratch buffers. Reset and reprepare no longer leave stale GUI pitch snapshots.
- Non-finite input samples are replaced with zero once at the processor input boundary, preventing NaN/Inf from contaminating dry output and persistent DSP history. Normal finite audio is not limited or clipped by this change; this is an input validity check, not an output limiter.
- Saturated detector timeout/confirmation counters at their decision thresholds. The previous signed sample counter could overflow after about 12.4 hours of unaccepted input at 48 kHz; MIDI allocation ages now use unsigned 64-bit storage. This is a code-level overflow fix, not a 12-hour soak-test claim.
- Final artifact inspection found stale Windows file-version resources (0.5.0 despite generated metadata 0.5.1). The local JUCE CMake rule omitted its Info.txt dependency. Added that dependency in this project, without editing JUCE, so incremental builds regenerate product/version resources.
- Steinberg validator initially found 46 passes / 1 failure: the processor advertised one program but returned an empty name. That existing program now returns `Default`; no preset system was added.

Refactor (after the initial fix passed regression tests):

- Moved offline self-tests and spectral diagnostic helpers to `Source/SimpleChoirDiagnostics.cpp`, retaining the existing class methods. `SimpleChoirEngine.cpp` shrank from 2191 to 1566 lines. No new production class or DSP algorithm was introduced.
- Extracted `publishPitchSnapshot()` from the callback and reused it for lifecycle updates. Audio rendering uses the audio-owned MIDI snapshot directly; GUI communication still uses atomics.
- Updated the stale SPEC version/branch header and documented interval processing/lifecycle/tests. Public version is 0.5.1; the existing 0.5.0 release ZIPs were not replaced.

Verification (agent):

- Final Debug and Release builds succeeded for VST3, Standalone and `VoxChordProcessorTests`, using the existing Visual Studio 18 2026 x64 build tree. Existing shifter/offline diagnostic targets also built in Release.
- CTest: Debug and Release each passed 1/1 suite. The suite reports 25 checks in MSVC Debug and 24 in Release (the extra Debug check monitors CRT heap activity).
- Regression coverage: short/oversized/zero blocks; zero preparation hint; MIDI timestamp equivalence; CC 120/121/123; velocity-zero Note On; voice stealing/limit reduction; Panic; host reset and release/reprepare; removal of old audio history; NaN/Inf audio; state round-trip and malformed state; mono/stereo, 44.1/48/96/192 kHz, both engines, 8 voices, extreme notes and all Character modes.
- MSVC Debug CRT hook: zero application heap operations during 32 callbacks containing 4096-byte SysEx, clock and timed Note On/Off, with host blocks exceeding scratch capacity. This checks the current thread's CRT allocation/free path, not every possible host allocation API.
- Steinberg VST 3.8.0 validator: final Debug standard suite 47 passed / 0 failed; final Release extensive (`-e`) suite 537 passed / 0 failed. Both report version 0.5.1; Debug remains VoxChord_dbg.
- Windows PE file versions of Debug/Release Standalone and the generated plugin resource are 0.5.1; validators were rerun successfully after the resource relink.
- Existing build warnings remain: JUCE/Harfbuzz C4819 (code-page warnings) and diagnostic-only C4100/C4189 (unused parameters/locals; moved with their existing code).
- DSP diagnostic comparison: rebuilt pre-change HEAD in `build/baseline-verify` using the same compiler; baseline engine and harness source hashes match Git. All diagnostic output matches the final build exactly and in order, excluding the five CPU benchmark measurements. The pre-existing diagnostic exe differed at Retune 50% (68.5 ms vs 63.9 ms); rebuilding the old source also gives 63.9 ms, so the old exe was not a reliable regression baseline.

User verification pending:

- Real microphone + MIDI keyboard listening at 64/128 samples: note attacks/releases, Panic, both harmony engines, Character and Auto Tune.
- DAW playback/stop/reset, old-session restore, automation and offline export; sustained live CPU/load/long-run testing.
- Standalone device opening/reconnection and real audio I/O. The generated exe was built; no interactive Standalone session was launched in this task.
- UI alignment with Spora, public Stolon rename and final website package preparation remain separate work.

## 0.5.0 GUI quality pass: LookAndFeel, shadow-based depth, melatonin modules

Date: 2026-07-10

Scope: `main`. GUI + build-system only; no DSP changes and no parameter IDs added, renamed or removed. Adds the two melatonin modules as dependencies and reworks the editor around a single LookAndFeel. VERSION `0.4.3` -> `0.5.0` (beta).

Dependencies:

- `melatonin_blur` and `melatonin_inspector` are now cloned as siblings of the project (alongside `JUCE`) and wired in `CMakeLists.txt`. Both are MIT; notices added in the new `THIRD_PARTY_NOTICES.md`. `awesome-juce` was consulted but contributes no code.
- Two problems in the initial dependency wiring were found and fixed before any GUI work: (1) a stray `)` after `VoxChord_DEBUG_PLUGIN_NAME=1` made `target_compile_definitions` unterminated, so **CMake configure failed outright**; (2) `melatonin_blur` was added with a bare `juce_add_module`, which skips the module's own `MELATONIN_BLUR_USE_DIRECT2D` definition and silently disables the Windows Direct2D path — switched to `add_subdirectory`, as the upstream repo documents.
- `melatonin_inspector` links into Debug builds only (`$<$<CONFIG:Debug>:melatonin_inspector>` plus a `VoxChord_ENABLE_INSPECTOR` define) and is toggled with `F12`. Verified by build output: `melatonin_inspector.cpp` compiles in Debug and not in Release.

Changes:

- **New `Source/VoxChordLookAndFeel.h/.cpp`**: palette (`voxchord::ui`) and drawing for rotary knobs, linear sliders, combo boxes, toggles and buttons. Toggle metrics deliberately mirror `LookAndFeel_V4` so the header text-edge alignment from 0.4.2 still holds.
- **Depth discipline**: section cards lost their teal borders and are now raised with cached drop shadows plus a hairline; the Character group, meter wells, keyboard bed and value fields are sunk with inner shadows.
- **Accent discipline**: teal now appears only on value arcs, slider fills, toggle ticks, held keys, section-title marks and meter fills. Meter frames are a hairline until clipping, which turns them red.
- **Typography**: three tiers, with letterspaced uppercase section titles preceded by an accent tick.
- **Hierarchy**: Dry/Wet is drawn larger than the supporting Spread knob.
- Dropdown outlines strengthened (white 10% -> 30%, 1.4 px) so `Input` / `Voices` / `Glide` / `Character Type` read as fields.
- Held black keys now use the same accent as white keys.
- Performance: all shadows are members; the background gradient and card paths are built in `resized()`. `paint()` allocates nothing.

Verification (agent, `vst-ui` capture loop, 3 captures):

- Debug and Release built (VST3 + Standalone), exit 0, no new warnings.
- Release capture confirms: cards read as raised, wells as sunken, no clipping/overlap, dropdown outlines clearly visible, hairline meter frames, typography tiers legible, header alignment preserved.
- Final proposal images kept in `directions/ui-preview/` (git-ignored).

Not verifiable from a static capture (user verification pending):

1. Held-note colour on the mini keyboard (needs MIDI input): black and white keys should now light in the same accent.
2. Knob drag feel and hover states; `F12` inspector toggle in a Debug build.
3. Idle CPU with the new shadows (expected unchanged: everything is cached), and DAW-hosted rendering/scaling.

## 0.4.3 Remove tooltips

Date: 2026-07-10

Scope: Branch `exp/d3-psola`. GUI-only. User testing of 0.4.2 found that tooltips appeared for the header toggles (Auto Tune / Mono Out / High Quality) but not for the Harmony controls (knobs and dropdowns). Rather than chase the cause, the feature was dropped. VERSION `0.4.2` -> `0.4.3`.

Changes: removed the `TooltipWindow` member, all `setTooltip()` calls, and the `SettableTooltipClient` base from `VerticalMeter`. Everything else from 0.4.2 (header alignment, Input/PANIC sizing, Voices/Glide dropdowns) is unchanged.

Verification (agent): plugin Debug + Release built (VST3 + Standalone), exit 0, only pre-existing warnings. Release capture (`ui-check-09-release.png`) confirms the layout is identical to 0.4.2 apart from the version string.

## 0.4.2 UI pass 2: tooltips, header alignment, Voices/Glide dropdowns

Date: 2026-07-10

Scope: Branch `exp/d3-psola`. GUI-only iteration (no DSP changes, no parameter IDs added/changed) via the `vst-ui` capture loop. VERSION `0.4.1` -> `0.4.2`.

Changes (`PluginEditor.h/.cpp`):

- **Tooltips**: added a `TooltipWindow` (600 ms delay) and hover text for every knob, dropdown, toggle, PANIC and the three meters. `VerticalMeter` now derives from `SettableTooltipClient`.
- **Header alignment**: the gain sliders + Auto Tune / Mono Out / High Quality now form one block that sits left of a fixed right-hand column. The logo column shrank 200 -> 176 px and the utility column grew 316 -> 358 px, so the block moved left without narrowing the gain sliders much. The "High Quality" toggle is sized to `tick + 10 + textWidth` (matching `LookAndFeel_V4::drawToggleButton`) and positioned so its **text right edge lands exactly on the left edge of the "Input" text**; the `Input` label's default 5 px `Label` border was zeroed so its x really is the text's left edge.
- **Input Source box and PANIC**: both are now 88 x 26 and right-aligned in the same column, so they share size and x.
- **Voices / Glide are dropdowns**, stacked vertically in one column; the knob slot they freed becomes symmetric margin on both sides of the Harmony row (Dry/Wet keeps a fixed cell so it stays centred). Voices uses a normal `ComboBoxAttachment` (8 items map exactly onto the `1..8` int parameter). **Glide has no attachment**: `glide` stays a continuous `0.0-1.0` float for ID/state compatibility, so the box writes `0.0 / 0.15 / 0.50` on change and, on the editor timer, displays the nearest entry to the current parameter value without writing back (host automation can still set intermediate values).
- Removed the now-unused `voiceCountValueLabel` / `glideValueLabel` numeric entry boxes and their slider attachments.

Verification (agent, `vst-ui` capture loop):

- Release capture pass 1 (`ui-check-05`): layout correct, but "High Quality" text stopped ~6 px short of "Input" (the `Label` border) and Dry/Wet absorbed the leftover row width.
- Release capture pass 2 (`ui-check-06`, final): text edges coincide; Input box and PANIC match in size and x; Voices/Glide stacked; Harmony row margins symmetric; no clipping or overlap.
- Debug capture (`ui-check-08`): same header, D1 row and MIDI counters still Debug-only, nothing regressed.
- Plugin Debug + Release built (VST3 + Standalone), exit 0, only pre-existing warnings.

Investigated and cleared (not a regression): the Standalone showed `Auto Tune` unchecked after this change although the 0.4.1 capture showed it checked. Rebuilding **0.4.1 from a stash** reproduced the unchecked state with the same settings file (`ui-check-07`), proving the Standalone's saved session had changed between runs, not the code. Nothing in this diff writes `leadTuneEnabled`.

Not verifiable from a static capture (user verification pending):

1. Tooltip text appears on hover, is readable and not clipped, in both Standalone and a DAW.
2. Voices dropdown changes the voice count; Glide dropdown applies 0% / 15% / 50%; automating `glide` to an intermediate value shows the nearest entry without snapping the parameter.
3. Header alignment at DAW/OS display scalings other than the captured one.
4. Existing sessions restore correctly now that Voices/Glide are dropdowns (parameter IDs are unchanged, so they should).

## 0.4.1 UI pass: Release cleanup, better level meters, usability tweaks

Date: 2026-07-10

Scope: Branch `exp/d3-psola`. GUI-only iteration (no DSP, no parameter changes) using the `vst-ui` capture loop. VERSION `0.4.0` -> `0.4.1`.

Changes (`PluginEditor.h/.cpp`):

- **Release cleanup**: the MIDI delivery counter row below the mini keyboard (`midiStatusLabel`) is now Debug-only (component not added, text not built in Release). The empty D1 band above the keyboard is also gone in Release. The mini keyboard now fills the remaining MIDI card height, so the panel reads as a keyboard rather than a debug console.
- **Level meters**: added ballistics (instant attack, ~250 ms release) and a 1.5 s peak-hold marker that then decays, replacing the raw per-block peak that flickered. The fill now uses a fixed level-mapped gradient over the whole `-60..0 dB` range (green to about -15 dB, amber near -8 dB, red at 0 dB) instead of a gradient that rescaled with the level, so a given bar height always has the same colour. Clipping draws a red cap + red outline and swaps the dB readout for `CLIP`. The `-6/-12` scale ticks are brightened relative to `-24/-48`.
- **Usability** (no CPU cost): double-clicking any knob or header slider returns it to its parameter default; clicking any meter clears the latched clip flags (previously only PANIC did).

CPU: all meter state updates happen in `setLevel()` on the existing 30 Hz editor timer (a few float ops per meter); `paint()` adds one clipped rounded-rect fill, one 2 px line and, when clipped, one small rect. No audio-thread work was touched.

Verification (agent, `vst-ui` capture loop, 3 captures):

- Debug capture: v0.4.1 subtitle, D1 row and MIDI counters still present (Debug-only behaviour intact), meters show gradient + peak-hold markers.
- Release capture (first pass): MIDI counters and D1 band gone, keyboard enlarged, no clipping/overlap, subtitle `VoxChord v0.4.1` fits. Meter gradient turned amber-ish too early (~-23 dB).
- Release capture (second pass, after moving the gradient stops to 0.75/0.88): bar reads saturated green at -40 dB, peak-hold markers visible. All checks pass: intended changes present, no overflow/overlap, alignment and contrast fine, no layout regressions elsewhere.
- Final capture: `scratchpad/ui-check-04-release.png` (see also `ui-check-01.png` = before, `ui-check-02-debug.png`).
- Plugin Debug + Release built (VST3 + Standalone), exit 0, only pre-existing warnings.

Also noted (not a defect): the Standalone restores its saved session, so its `Retune` showed `200 ms` (stored value) rather than the new `1 ms` default; APVTS defaults apply to new instances only.

Not verifiable from a static capture (user verification pending):

1. Meter ballistics and peak-hold decay in motion with real audio; whether the release time feels right.
2. Clip behaviour: drive the input to clipping, confirm the red cap + `CLIP` text, then click a meter to clear it.
3. Double-click reset on each knob returns the expected default.
4. DAW-hosted rendering (scaling, resizing) of the new meter and the Release MIDI panel.

## 0.4.0 Beta freeze: High Quality (PSOLA) as the default engine (directions/0709_1)

Date: 2026-07-09

Scope: Branch `exp/d3-psola`. D6 integration / beta freeze. Following the listening gate, the user decided: (1) present PSOLA as **"High Quality"** and make it the default engine, (2) **accept the Classic/PSOLA wet level difference as specified behaviour** (no level matching), (3) **keep the Classic window engine** — unchecking High Quality selects it. No DSP logic changed. VERSION `0.3.12` -> `0.4.0` (beta, mirroring the `0.2.0` beta-initial convention).

Changes:

- `VoxChordParameters.cpp`: `psolaEnabled` display name `PSOLA Engine` -> `High Quality`, default `false` -> `true`. **Parameter ID unchanged** (`psolaEnabled`), so saved states stay compatible.
- `PluginEditor.h/.cpp`: toggle label `PSOLA` -> `High Quality`. `resized()` reallocates the header: `logoArea` 220 -> 200 px, `utilityArea` 296 -> 316 px (the gain column width is untouched); bottom utility row re-split to `PANIC 86 / High Quality 116 / Mono Out (remainder)` so the longer label fits.
- SPEC: Engine Modes section is no longer marked experimental; default is High Quality; the ~7 dB Classic-vs-PSOLA wet level difference is documented as accepted behaviour; both engines are retained.

Verification (agent):

- Plugin Debug + Release built (VST3 + Standalone), all exit 0; only pre-existing warnings. Debug VST3 still reports `VoxChord_dbg`.
- Harness rerun: all probes identical to 0.3.11 (D4 noise passthrough 0.986, vowel f0 -1.9 c; retune step response 193.9 / 63.9 / 31.4 / 26.7 ms) — confirms the DSP paths were untouched and only the default/labels moved.

Not verified by agent:

- **GUI layout was changed but not visually inspected** (the agent cannot see the rendered editor). The `High Quality` label at 116 px and `Mono Out` in the remaining width are calculated to fit, but overlap/clipping must be confirmed on screen. In Debug builds the subtitle (`VoxChord v0.4.0 | Build: lead-retune-001`) may now clip in the narrower 200 px logo column; Release subtitle (`VoxChord v0.4.0`) should fit.

User verification pending:

1. Screenshot / visual check of the header row: `High Quality` and `Mono Out` labels not clipped or overlapping `PANIC`.
2. A fresh instance defaults to High Quality checked; unchecking it audibly switches to the Classic engine with no glitch.
3. Existing saved sessions keep their stored `psolaEnabled` value (APVTS defaults apply to new instances only).
4. General beta pass: Panic, note on/off, Character modes, Spread, Lead Tune, Standalone startup.

## 0.3.12 Retune default 100%, no Retune knob (user decision)

Date: 2026-07-09

Scope: Branch `exp/d3-psola`. User confirmed the 0.3.11 Auto Tune rework behaves as intended, and decided **not** to add a Retune knob — exposing it would violate the project's one-screen / simple-UI principle. Retune instead defaults to full hard-tune. No DSP logic changed. VERSION `0.3.11` -> `0.3.12`.

Changes:

- `VoxChordParameters.cpp`: `tune` (display name `Retune`) default `0.80` -> `1.00` = instant snap (~1 ms retune smoothing; total retune-to-note still floored by the ~27 ms YIN detection latency). Parameter ID unchanged.
- `PluginEditor.cpp`: Debug readout fallback value for `tune` aligned to `1.0` (only used if the parameter lookup fails).
- SPEC: `tune` default and the "no on-screen knob" note reworded from a known limitation to a deliberate design choice (host-automatable only).

Build status:

- Built by agent: harness Release, plugin Debug + Release (VST3/Standalone), all exit 0. Only pre-existing warnings (harfbuzz C4819; existing unused-local/unused-parameter warnings in `PluginProcessor.cpp` / `SimpleChoirEngine.cpp`, none from this change).
- Retune step-response measurements are unchanged from 0.3.11 (the probe drives `tune` explicitly; only the plugin default moved).

User verification pending:

1. Fresh plugin instance defaults to full hard-tune on Lead Tune (previously ~9 ms snap).
2. No clicks on rapid pitch changes at the harder default.
3. Existing saved sessions keep their stored `tune` value (APVTS defaults apply to new instances only) — confirm nothing regressed in an old project.

## 0.3.11 Lead Tune rework: window lead + Retune Speed (directions/0708_9, supersedes 0703_2)

Date: 2026-07-09

Scope: Branch `exp/d3-psola`. User feedback: PSOLA-mode Auto Tune felt less intuitive than the window shifter; wanted the window feel kept but a stronger auto-tune. This iteration makes the tuned lead always use the window shifter (both engine modes) and revives the `tune` parameter as Retune Speed (the long-pending D2 work, `0703_2.md`, now superseded by `0708_9.md`). Harmony voices are unchanged. VERSION `0.3.10` -> `0.3.11`.

Root-cause analysis (4 points): the lead replaces the dry monitor signal, so (1) the PSOLA lead's fixed 23.7 ms latency was felt directly as monitoring delay; (2) PSOLA's formant preservation + AGC made the correction too transparent ("no grip"); (3) the D4 voiced/unvoiced split dropped the lead to dry on consonants/breath; (4) `tune` was DSP-inert so the snap speed was tied to Glide smoothing.

Changes:

- `SimpleChoirEngine`: the tuned lead always uses `renderPitchShiftedSample` (window shifter); removed `psolaLeadShifter` / `psolaLeadHighpassFilter` / `psolaLeadCurrentRatio` and the lead PSOLA processing. `psolaScratch` shrank to `maxVoices + 1` channels. PSOLA bank now covers the 4 harmony voices only.
- Pitch path split: new `PitchState::tunePitchHz` = harmonic-corrected pitch with no median/smoothing (0 when unvoiced), published through a new processor atomic. The display/harmony path (`correctionInputPitchHz`, median + fast-attack) is untouched — verified by diffing `updateStablePitch`/`updateCorrectionInputPitch`/`applyMedianFilter` (unchanged) and by the harness harmony/shift tables being identical to 0.3.10.
- Retune Speed: `getLeadRetuneCoefficient(tune, sr)` gives a per-sample log-domain ratio smoothing coefficient with 90% settle `1 + 199*(1-tune)^2` ms; the lead uses it instead of the Glide-derived coefficient. `tune` is now consumed (was `ignoreUnused`). Lead target now uses `tunePitchHz`.
- GUI/params: `tune` APVTS display name `Tune` -> `Retune` (ID unchanged). Debug line adds a Retune section (effective ms, tune pitch + divergence vs display pitch, lead target note); Debug build id `d3-psola-ab-001` -> `lead-retune-001`.
- Harness: new retune step-response probe (continuous-phase sine steps 212->216 Hz across the G#3/A3 boundary with Lead Tune on; measures 90% settle of the lead output frequency).

Measured (Release harness):

- Retune step response (measured 90% settle vs theoretical retune-only): Retune 0% -> 193.9 ms (200), 50% -> 63.9 ms (51), 80% -> 31.4 ms (9), 100% -> 26.7 ms (1). Slow settings match theory; fast settings floor at ~27 ms = the pitch detector's own latency (YIN 2048 frame + hop). So `tune` controls the snap for gentle-to-medium settings and the retune smoothing itself is 1-9 ms at high settings, but the *total* retune-to-new-note time cannot beat the ~27 ms detection floor. Documented as a known limit; reducing it is a detector change (out of scope).
- No regressions: shifter comparison tables, Character probe, and D4 probe (noise passthrough 0.986, vowel f0 -1.9 c) all unchanged from 0.3.10.
- Latency: PSOLA-mode lead drops from 23.7 ms (removed PSOLA lead) to the window shifter's pitch-synced ~13-20 ms; harmony and dry unchanged.

Scope note (flagged for follow-up): the current editor has **no on-screen Tune/Retune knob** — the `tune` parameter was orphaned (APVTS-only). This iteration makes it functional and renames it, but per the direction's "no GUI layout change" boundary (and because an unverifiable layout edit is risky without visual check) no knob was added. The default `tune = 0.80` already delivers a ~9 ms hard-tune snap, so the improvement lands at the default. Adding a Retune knob to the editor is the recommended next step.

Build status:

- Built by agent: harness Release (measurements above), plugin Debug + Release (VST3/Standalone). Only pre-existing harfbuzz C4819 codepage warnings; no errors.

User verification pending (listening):

1. PSOLA-mode Auto Tune should now feel as "direct" as the window engine (lead is window in both modes) — confirm the improved feel and lower monitoring latency.
2. Retune character: with `tune` at default (~9 ms smoothing, ~27 ms total) vs lowered values, confirm hard-tune vs gentle behaviour (control via host automation until a knob exists).
3. Lead Tune OFF, harmony voices, and Glide must be unchanged from before.
4. Consonants/breath under Lead Tune should no longer drop out oddly (lead no longer follows the harmony D4 split).

## 0.3.10 D4: voiced/unvoiced split on the PSOLA path (directions/0708_8)

Date: 2026-07-08

Scope: Branch `exp/d3-psola`. PLAN-0.3 phase D4. Unvoiced input (consonants, breath) is no longer pitch-shifted on the PSOLA path: the shifters crossfade to a latency-matched dry copy, so consonants stay natural inside the harmony voices. Classic engine path unchanged (deferred until the D6 default-engine decision). VERSION `0.3.9` -> `0.3.10`.

Changes:

- `PsolaShifter::setVoicedAmount()`: per-sample ~15 ms crossfade between the shifted output (with makeup gain) and `inputRing[writePos - latency]` (exact latency-matched dry). Loudness normalization freezes while unvoiced so consonant statistics don't steer the voiced gain.
- `SimpleChoirEngine`: voiced hysteresis from the detector (`pitchState.voiced && confidence > 0.75` to turn on, `!voiced || confidence < 0.55` to turn off) feeding all 5 shifters per block.
- Harness: new D4 probe — alternating 300 ms vowel (196 Hz) / 100 ms white noise through the engine in PSOLA mode (MIDI 62, ratio ~1.5), plus a standalone forced-unvoiced shifter sanity check.

Measured (Release harness):

- Noise segments: wet vs latency-matched dry correlation **0.986** (pass > 0.9, 6 segments); standalone forced-unvoiced shifter: 0.998.
- Vowel segments: f0 293.34 Hz (-1.9 c vs target, sd 0.9 c) — still correctly shifted; detection reported unvoiced on 0/53 noise blocks (mean confidence 0.24), hysteresis behaves.
- Steady-voiced regression: none (all existing sine/vowel tables identical; voicedAmount stays 1 for steady tones).
- Probe debugging notes: two measurement bugs were found and fixed in the harness itself (white noise decorrelates at +/-1 sample -> lag search around L; correlation windows must be aligned to the burst pattern period). The engine/DSP needed no fix.

Build status: harness Release + plugin Debug/Release built by agent, no new warnings.

User verification pending (listening):

1. Sung phrases with consonants/sibilants in PSOLA mode: consonants should now sound natural (not robotic/chopped) inside the harmony; check the voiced<->unvoiced transitions for smoothness.
2. Sustained notes must be unaffected; rapid speech-like input is the stress case (hysteresis chatter would be audible as flutter).
3. Breathy singing: breath noise now passes unshifted — confirm this reads as "natural choir" rather than "dry leakage".

## 0.3.9 PSOLA adaptive loudness + stronger Vowel character (directions/0708_7)

Date: 2026-07-08

Scope: Branch `exp/d3-psola`. User feedback on 0.3.8: high notes simply sound quieter (not interval-dependent); Vowel character could be stronger. Root cause of the former: the 0.3.7 static gain was calibrated on a bright synthetic vowel; real voices have steeply falling spectral envelopes, so upshifted combs sample much less energy — no static curve fits all material. VERSION `0.3.8` -> `0.3.9`.

Changes:

- `PsolaShifter`: built-in slow loudness normalization — block input/output energies smoothed with a ~250 ms time constant, makeup gain steered toward input-RMS parity, clamp 0.5..2.8, gain applied after measurement (open loop, cannot pump). Static per-grain compensation kept as the fast first-order term.
- Harness: new "dark 196" vowel signal (formants 500/1100/2300 Hz with steeply falling gains) reproducing the realistic-envelope case.
- Character Vowel: formant gain x1.6 -> x2.2, LFO sweep +/-12% -> +/-18%, Q 2.2 -> 2.5.

Measured (Release harness):

- PSOLA wet RMS vs unison: all vowel runs (bright, vibrato, dark) now within **-1.0..0.0 dB** (0.3.7: +/-1.8 dB bright-only; dark high targets would have drooped further). Dark vowel +19 semitones: -0.7..-1.0 dB.
- No regressions: f0, HNR, LF-noise, AM, latency all at 0.3.7 levels (dark-vowel runs are near-ideal: HNR ~40 dB, LF < -100 dB — the dark tone is close to a pure low-partial tone).
- Character probe: Vowel now HNR +3.2, RMS +2.9 dB vs baseline (was +2.5/+2.3); band signature unchanged in shape.
- Known/deferred (D6 calibration item): Classic wet sits ~7 dB below PSOLA wet at unison (Classic's fixed 0.45 voice gain vs PSOLA's input-parity AGC). Existed since 0.3.6; engine-to-engine level matching belongs to the D6 integration pass.

Build status: harness Release + plugin Debug/Release built by agent, no new warnings.

User verification pending: high-note loudness with real voice (should now track the input); Vowel character strength (constants easy to trim further).

## 0.3.8 D5-lite: Character mode distinctiveness (directions/0708_6)

Date: 2026-07-08

Scope: Branch `exp/d3-psola`. Per user request ("make the 4 Characters' identities stand out"), each mode was re-tuned around a clear signature within the existing framework (3 biquads + saturation + per-slot detune/gain/delay, blended by amount). Two cheap new primitives: per-slot formant-sweep LFOs (block-rate, Vowel) and a per-voice sample-hold decimator (Digital). Applies in both Classic and PSOLA modes (Character sits after the shifter stage). VERSION `0.3.7` -> `0.3.8`.

Mode changes (`SimpleChoirEngine`):

- **Warm** (dark/thick): HS 3.5 kHz -9 dB, peak 300 Hz +4.5 dB, saturation drive 1+0.6a / mix 0.5a, slot detune x0.4 (was 0).
- **Bright** (hard/airy): HS 6 kHz +7 dB, peak 3.2 kHz +4.5 dB Q1.4, peak 280 Hz -4 dB, no detune.
- **Vowel** (moving mouths): per-slot formant peaks, gain x1.6, Q 1.3 -> 2.2, centers swept +/-12% by free-running per-slot LFOs (0.08-0.22 Hz, advanced per block), slot detune x1.0 (was x0.75).
- **Digital** (robotic/lo-fi): sample-hold decimator (hold 1..10 samples by amount, ~4.4 kHz effective rate at full), saturation drive 1+1.2a, HS 4.5 kHz +6 dB, detune 1.6 -> **0** (hard-locked robot; contrast with Vowel).
- New state: `characterLfoPhases[8]` (engine), `decimatorHoldValue/Counter` (per voice, reset with the voice). `configureCharacterTone` gained an `lfoPhase` parameter. No latency impact (all per-sample filters/hold); amount 0 remains a full bypass.

Character probe (new harness section: vowel 146.83 Hz + chord MIDI 50/54/57/62, Classic engine, amount 1.0 vs amount-0 baseline; band deltas in dB lowmid 200-500 / formant 900-1800 / presence 2.5-5.5k / air 6.5-11k):

- Warm:    +4.5 / -1.4 / -0.1 / **-4.9**  (dark: low up, air down)
- Bright:  -2.7 / +0.1 / +4.4 / **+5.8**  (mirror of Warm)
- Vowel:   +1.2 / -3.2 / +6.2 / +1.9, HNR +2.5 (detune de-phasing + swept formants; the movement itself is time-domain, not captured by static bands)
- Digital: +4.9 / +1.2 / +12.6 / **+20.3**, HNR -1.1 (decimator aliasing = intended lo-fi)
- All four signatures differ in sign pattern; amount-0 output matches the baseline (bypass integrity).

Build status:

- Built by agent: harness Release (probe above; shifter comparison tables unchanged from 0.3.7), plugin Debug + Release (VST3/Standalone), no new warnings.

User verification pending (listening):

1. Whether each mode now has an obviously distinct musical identity at amount 50-100%, and whether the strengths feel right (all values are single constants in `configureCharacterTone`/`applyCharacterTone`, easy to trim).
2. Vowel mode: the slow formant movement should read as "choir mouths", not as wobble.
3. Digital mode: decimator harshness at amount 100% (intended lo-fi; reduce the 9-sample max hold if too much).
4. Character modes under PSOLA engine (decimator + PSOLA interaction).
5. No clicks when switching modes or sweeping amount.

## 0.3.7 D3: PSOLA field-feedback fixes: 90 Hz floor, LF noise, loudness (directions/0708_5)

Date: 2026-07-08

Scope: Branch `exp/d3-psola`. Addresses the three issues from the user's 0.3.6 listening test: (1) lower the PSOLA input floor to ~90 Hz accepting more latency, (2) low-frequency noise with real voice + high/polyphonic MIDI, (3) wet level dropping as the MIDI note moves away from the input pitch. Also records the user's direction: keep PSOLA as the "high quality" option alongside the windowed engine. VERSION `0.3.6` -> `0.3.7`.

Changes:

- `psolaMinF0Hz` 110 -> 90 (`SimpleChoirEngine.h`): PSOLA wet delay 19.7 -> **23.7 ms** @44.1 kHz (user-accepted trade).
- `PsolaShifter`: pitch-mark peak search now runs on a ~700 Hz one-pole lowpassed guide ring (formant ripple can no longer pull marks off the glottal cycle); period slew limit +/-8% per block (detector jumps can't modulate mark spacing); **fractional-sample grain placement** (window + linearly interpolated content evaluated at the fractional synthesis position; removes the integer-grid quantization); per-grain loudness compensation `duty^-0.6` (downshift gaps) / `ratio^0.35` (upshift comb thinning), cap +6.8 dB.
- `SimpleChoirEngine`: per-voice tracking highpass at `0.6 * target f0` (RBJ, Q 0.707, clamp 30..1000 Hz) on the PSOLA path only — everything below the output comb's fundamental is artifact energy (mark-reuse sidebands at incommensurate ratios), so it is removed without touching wanted harmonics. New `setHighPassFilter` helper.
- Harness: vibrato vowel signal (196 Hz, +/-30 cents @5 Hz, offsets +19/+16/+12/+7/0) reproducing the reported case; LF-noise metric (band < 0.6*min(f0_in, f0_target) vs broad band); RMS metric (vs dry); mirrored tracking highpass so measurements match the plugin path.
- Tried and **rejected**: OLA-correlation micro phase alignment of grains — it aligns to the *output* periodicity and cancels the pitch shift entirely (output locks to input pitch). Documented here so it is not retried.

Measured (Release harness, agent-run; baseline -> fixed):

- **LF noise (item 2)**: worst reproduced case (vowel 196 vib, +16 semitones, ratio 2.52): psola **-38 -> -59 dB** (engine -56 dB); vib +19: -54 -> -80 dB; all vowel rows now at or better than the engine (-50..-81 dB). Root cause split: mostly mark-reuse phase sidebands below the output fundamental (removed by the tracking highpass), plus robustness from the guide/slew changes.
- **Loudness (item 3)**: B50 wet RMS vs unison across all vowel runs: was 0..-6.0 dB, now within **+/-1.8 dB** (target +/-3 dB).
- No regressions: f0 accuracy/stability, HNR, formant peaks unchanged or better (vowel294 +12 HNR 30.3 -> 32.4 dB); unison reconstruction improved (fractional placement); sine-unison SNR up (psolaA 220 Hz: 38 -> 94 dB).
- Latency: configured values track the new floor; plugin provisioning at 90 Hz = 1044 samples = 23.7 ms; measured (sine unison, envelope xcorr) tracks configured within ~2 ms.
- Known residual: vibrato at ratio ~3 still shows ~11-14% AM (engine: 27%); inherent to grain reuse under pitch movement, acceptable relative to the engine.

Build status:

- Built by agent: harness Release (measurements above), plugin Debug + Release (VST3/Standalone/OfflineTest), all artifacts produced, no new warnings. Note: plugin binaries were rebuilt after the version bump to 0.3.7.

User verification pending:

1. Real-voice retest of the 0.3.6 complaints: high MIDI + polyphony low-frequency noise (should be gone or greatly reduced), and wet loudness consistency across intervals.
2. Low input notes down to ~G2/A2 (new 90 Hz floor) in PSOLA mode.
3. Whether ~23.7 ms wet delay still feels acceptable.

## 0.3.6 D3: PSOLA A/B wiring into the plugin (directions/0708_4)

Date: 2026-07-08

Scope: Branch `exp/d3-psola`. Wires the TD-PSOLA shifter into the plugin behind a new `psolaEnabled` parameter (GUI toggle "PSOLA") so the listening gate (PLAN-0.3 gate 2) can be run. Engine-internal integration: detection, MIDI voices, envelopes, Character tone/gain/pitch, Spread and Lead Tune are shared; only the shifter stage switches. PSOLA config = plan B50 @110 Hz floor (wet delay ~19.7 ms @44.1 kHz; constants in `SimpleChoirEngine.h`, B75 fallback = one constant). VERSION `0.3.5` -> `0.3.6`.

Implementation status:

- `VoxChordParameters`: new `psolaEnabled` AudioParameterBool "PSOLA Engine", default false (Classic). **No existing parameter IDs changed.**
- `PluginProcessor`: raw-pointer + `getPsolaEnabled()` (private) and `isPsolaEnabledForUi()` (public), passed as a new trailing `render()` argument.
- `SimpleChoirEngine`: PSOLA bank members (4 voice shifters + lead, `psolaScratch` buffer, per-slot target/current ratios), prepared/reset with the engine. The bank runs **every block in both modes** (~0.7% CPU) so A/B switching is instant and warm; per-sample source selection is the only mode-dependent code. PSOLA ratio uses a wider clamp (1/16..8, vs classic 0.25..8) computed alongside the classic clamp in the voice-setup loop, so the D1 low-MIDI failure is actually fixed in PSOLA mode (implementation addition vs the direction, which had reused the classic-clamped ratio). Ratio smoothing per block via `1-(1-alpha)^N` compounding. Character per-slot delay offsets are not applied on the PSOLA path (documented limitation).
- `PluginEditor`: "PSOLA" ToggleButton next to Mono Out (visible in Release too); Debug pitch line now prefixed `[PSOLA]`/`[WIN]`; Debug build id -> `d3-psola-ab-001`.
- CMake: `PsolaShifter.cpp/.h` added to the `VoxChord` and `VoxChordOfflineTest` targets (already in `VoxChordShifterCompare`).
- `render()` gained a defaulted `psolaEnabled = false` parameter, so the offline harness and self-tests compile unchanged.

Build status:

- **Not built by agent. User will build** (user took over builds for this iteration):
  - `cmake --build build --config Debug`
  - `cmake --build build --config Release`
  (configure only if the cache is broken; `build/` currently uses the VS 18 2026 generator)

User verification pending (listening gate 2 checklist, from directions/0708_4.md):

1. A/B toggle while playing: no glitch/dropout beyond a momentary waveform jump (no crossfade is applied by design).
2. Low MIDI notes (A2 and below): pitch stability in both modes — PSOLA should hold pitch where Classic jumped an octave.
3. PSOLA warble reduction / voice quality at large shifts.
4. Whether the PSOLA wet delay (~19.7 ms) feels acceptable live.
5. B50 roughness on breathy/clean voices — if rough, set `psolaRightHalfFactor` to `0.75f` and rebuild.
6. Character modes / Spread / Lead Tune sanity in PSOLA mode.
7. Panic, rapid note on/off, no stuck notes; Debug build shows `VoxChord_dbg`, subtitle `Build: d3-psola-ab-001`, and the `[PSOLA]`/`[WIN]` prefix follows the toggle.

## 0.3.5 D3: PSOLA asymmetric grains (plan B) + 4-way comparison (directions/0708_3)

Date: 2026-07-08

Scope: Branch `exp/d3-psola`. Adds `rightHalfWidthFactor` to `PsolaShifter::prepare()` (two-piece Hann, right/future half shortened; factor 1.0 = 0.3.4 behaviour, verified bit-identical metrics). Harness rows reorganized to engine / psolaA (factor 1.0) / psolaB75 / psolaB50 (psolaQ dropped — its ratio<=0.5 defect was established in 0.3.3). Latency `L = Hl + factor*Hl + Pmax/2 + 64`. Plugin DSP untouched. VERSION `0.3.4` -> `0.3.5`.

Results (Release, agent-built and run; 110 Hz-floor plugin provisioning by formula):

- Latency: A' 24.2 ms / B75 21.9 ms / **B50 19.7 ms** — B50 meets the ~20 ms target. Sine-unison measured latencies track configured within ~2 ms.
- Vowel quality vs A': B75 within 0.5 dB HNR / 0.2 pt AM everywhere (on the 294 Hz vowel B75/B50 actually score 1-2.6 dB *better* HNR than A'); B50 worst case -1.2 dB HNR (147 Hz unison 24.5 -> 23.3). Both far inside the <=2 dB / <=2 pt acceptance bar. f0 accuracy/stability unchanged (<=0.1 c).
- Pure-tone cost: sine unison SNR B75 ~= A' (28.6/37.6/45.9 vs 29.0/38.4/45.5 dB); **B50 drops 6-17 dB** (22.8/27.0/28.2). Inaudible in the vowel metrics but suggests mild added roughness on very clean/breathy material — flag for the listening test.
- Side effect: the asymmetric window breaks the exact anti-phase cancellation, so the sine ratio-2.0 pathological case now yields the correct f0 (residual still dominates; spectral-envelope preservation unchanged).
- CPU: unchanged (PSOLA 1.3-2.3 ms/s per voice).

Four-way verdict recorded for the D3 gate (vowel inputs, 110 Hz-floor true transient latency): window engine = lowest latency at high input pitch but 28-30% AM warble, HNR as low as 2-12 dB when shifting, formants scale with ratio, breaks below ratio 0.25; PSOLA A' = cleanest reference, 24.2 ms; B75 = same quality, 21.9 ms; **B50 = recommended live default, 19.7 ms, quality within bar** (fallback to B75 if the ear test hears roughness). Plan A (0.3.3) remains rejected (content-age flaw).

Build status:

- Release `VoxChordShifterCompare` built and run by agent; no new warnings.

User verification pending:

1. Approve B50 (or B75) as the PSOLA configuration to wire into the plugin for the A/B listening gate (PLAN-0.3 gate 2).
2. Listening checks remain impossible until plugin integration (next iteration).

## 0.3.4 D3: PSOLA placement bound P/2 fix (directions/0708_2, plan A')

Date: 2026-07-08

Scope: Branch `exp/d3-psola`. Implements directions/0708_2.md plan A': placement loop bound `newestPlaceable + P` -> `newestPlaceable + P/2` and `latencySamples = 2H + ceil(Pmax/2) + 64`, removing the ~1-period content age introduced in 0.3.3. Buffer latency rises (110 Hz floor: 19.6 -> 24.2 ms) but the *true transient* latency falls (~27 -> ~24 ms) and unison returns to (near-)exact reconstruction. Plugin DSP untouched. VERSION `0.3.3` -> `0.3.4`.

Changes: `Source/PsolaShifter.cpp` (2 spots) + header latency comment. Release harness rebuilt and rerun by agent.

Acceptance criteria vs directions/0708_2:

- sine440 unison SNR: 27.2 -> **29.0/29.1 dB**. Improved as predicted but ~1 dB short of the >=30 dB bar (0.3.2 was 30.7; sine110 similarly 45.5 vs 47.0). Residual gap attributed to integer-sample mark placement (sub-sample mark refinement would be a separate quality item, unrelated to latency). Partially met.
- Measured latency (sine unison, psolaLL): 8.7/16.0/30.5 ms vs configured 8.6/15.7/29.9 ms -> within +/-2 ms. Met. (Vowel-run latency readings remain +/-4 ms noise, as in 0.3.3.)
- Vowel quality at 0.3.2 levels: HNR within +/-0.3 dB, AM within +/-0.2 pt, f0/sd within +/-0.1 c across both vowels. Met.
- Deep downshift: 55 Hz run still -0.0 c / sd 0.2 c. Met.
- 110 Hz floor plugin provisioning: 2*401 + 201 + 64 = 1067 samples = **24.2 ms** configured = true transient latency (content age ~0). Confirmed by formula and by the harness's 88 Hz-headroom run (29.9 ms configured, 30.5 measured).
- CPU back at 0.3.2 levels (engine 58.4/66.5 ms/s incl. detection; PSOLA 1.2-2.0 ms/s per voice), confirming the 0.3.3 CPU spike was background load.

Where this leaves the D3 latency ledger (110 Hz floor, true transient latency): 0.3.2 = ~31 ms -> 0.3.4 = **~24 ms** with quality intact. Reaching ~20 ms still requires plan B (asymmetric grains, ~20 ms, quality re-check) or plan C (min-F0 floor 135 Hz). Engine's own measured latency is 9-23 ms depending on input pitch, so PSOLA at 24 ms costs roughly one 110 Hz period over the engine's low-pitch case.

Build status:

- Release `VoxChordShifterCompare` built and run by agent; no new warnings.

User verification pending:

1. Judge whether ~24 ms wet-path latency (110 Hz floor) is acceptable for live use, or whether plan B/C should be pursued before plugin integration. Recommendation: wire PsolaShifter into the plugin behind an A/B switch next (PLAN-0.3 gate 2 is a listening decision and cannot proceed offline).
2. No listening check possible yet (PsolaShifter still harness-only).

## 0.3.3 D3: PSOLA tight-pipeline scheduling (directions/0708_1, plan A)

Date: 2026-07-08

Scope: Branch `exp/d3-psola`. Implements directions/0708_1.md plan A: `PsolaShifter` scheduling reworked so the constant latency drops from `2H + search + P + 64` to `2H + 64` (at the 110 Hz floor: 31.0 ms -> 19.6 ms configured). Windows, grains and mark refinement are unchanged; plugin DSP untouched (PsolaShifter still harness-only). VERSION `0.3.2` -> `0.3.3`.

Implementation status (all in `Source/PsolaShifter.cpp/.h`):

1. Mark finalization now waits only for the peak-search context (`writePos > guess + searchHalf + 1`); grain extractability is checked at placement.
2. `placeReadyGrains()` uses "placeable" marks (`mark + halfWidth < writePos`); synthesis marks place while `nextSynthMark <= newestPlaceable + P`, choosing the nearest *placeable* mark.
3. `latencySamples = 2 * maxGrainHalfWidth + 64`; header latency comment updated.

Harness re-run vs the 0.3.2 acceptance criteria (Release, agent-built and run):

- Configured latency: all runs shortened as designed (sine110 38.5 -> 24.2 ms with the harness's 0.8*f0 headroom; vowel147 29.2 -> 18.5 ms). Plugin-provisioning formula at exactly the 110 Hz floor: 866 samples = **19.6 ms** (target <= ~20 ms met on paper — but see finding below).
- Measured latency (sine unison, envelope xcorr): 7.3 / 10.9 / 24.7 ms vs configured 7.2 / 12.8 / 24.2 ms -> within +/-2 ms. Vowel-run latency measurements proved unreliable (+/-4 ms; one reading below the configured buffer delay, which is physically impossible), so sine runs are the reference.
- Quality: vowel HNR within +/-1 dB of 0.3.2, AM within +/-1 pt, f0 error/sd within +/-0.3 c, deep-downshift runs (55 Hz) still exact. Only regression: sine 440 unison SNR 30.7 -> 27.2 dB (sine-only metric; vowel HNR stable).
- CPU numbers this run were ~4x higher across the board (engine 220 ms/s vs 56 in 0.3.2) — background machine load during the bench; relative ratios (PSOLA per voice ~1/30 of engine incl. detection) unchanged.

**Structural finding (confirmed by code trace, motivates plan A'):** the eager placement rule makes every synthesis mark use content from ~one input period behind its position at ratio 1.0 (the nearest *placeable* mark is always the previous one). Buffer latency dropped by ~1.25P, but ~1P of *content age* was introduced, so true transient latency (syllable attacks) is ~3P + 64 ~= 27 ms at the 110 Hz floor — the real gain over 0.3.2 is only ~0.25P. Steady tones are unaffected (periodic content is self-similar), which is why sine measurements match the configured value while quality metrics stayed flat. Deriving further: with pitch-synchronous marks the mark-phase quantization adds an unavoidable ~P/2 term, so the true floor of symmetric one-period-grain PSOLA is ~2.5P (~23 ms at 110 Hz), not 2P as 0708_1 assumed. Reaching a true <= 20 ms therefore needs asymmetric grains (plan B) or a higher min-F0 assumption (plan C) on top of a corrected scheduler (plan A': per-grain wait for the nearest extractable mark, L = 2H + P/2 + 64, zero mean content age).

Build status:

- Release `VoxChordShifterCompare` built and run by agent; no new warnings.

User verification pending:

1. Decide the follow-up: accept ~23 ms true latency with plan A' (quality intact), or add plan B (asymmetric grains, ~20 ms, quality to be re-measured), or plan C (raise the min-F0 floor). Draft direction to be proposed.
2. No listening check possible yet (PsolaShifter still not wired into the plugin).

## 0.3.2 D3 experiment: TD-PSOLA shifter + offline A/B comparison (branch exp/d3-psola)

Date: 2026-07-08

Scope: Experimental branch `exp/d3-psola` (off `dev-0.3`). Implements a standalone TD-PSOLA pitch shifter and an offline harness that A/B-compares it against the current windowed dual-tap shifter on quantitative metrics (pitch accuracy/stability, SNR, AM depth, HNR, formant preservation, latency, CPU). **Plugin DSP, parameters, and GUI are unchanged** — `SimpleChoirEngine` is untouched and `PsolaShifter` is not yet wired into the plugin. Project VERSION `0.3.1` -> `0.3.2`.

Implementation status:

- New `Source/PsolaShifter.h/.cpp`: streaming, mono, single-voice TD-PSOLA (analysis marks pitch-synchronous with positive-peak refinement; synthesis marks at outputPeriod spacing; Hann grains OLA'd with window-sum normalization). Allocation-free / lock-free after `prepare()` (realtime-rules compliant), but consumed only by the test harness for now. Constant latency fixed at prepare time: ~2*grainHalfWidth + period + search margin (= ~3.3 input periods in the canonical 1-period-grain mode).
- New CMake console-app target `VoxChordShifterCompare` (`tests/ShifterComparisonMain.cpp`). Drives `SimpleChoirEngine::render()` (1 voice, character off) and two `PsolaShifter` configs from the *same* input and the *same* detected pitch (`getLastDetectedInputFrequencyHz()` feeds PSOLA). Inputs: sines 440/220/110 Hz and a synthetic vowel (impulse train through 700/1200/2600 Hz resonators) at 146.83/293.66 Hz; targets at semitone offsets +12..-36. Latency is measured on dedicated 3 Hz-AM runs by cross-correlating RMS envelopes (waveform cross-correlation is period-ambiguous).
- Both Debug and Release build clean (agent-built); Debug plugin artifacts still produced and unchanged.

Key measured results (Release, 44.1 kHz, block 512; full log in the report):

- **Low-MIDI failure fixed shifter-side**: at ratio 0.125 (440 Hz -> MIDI 33) the engine lands +1197 c (~1 octave high, the D1 ratio clamp); PSOLA lands 55.00 Hz, -0.0 c, sd 0.2 c. PSOLA stays pitch-accurate down to ratio 1/8 with no clamp.
- **Vowel (voice-like) input, the relevant case**: PSOLA beats the engine on every quality metric at shifted notes — AM depth 0.6-2.7% vs 28-30% (engine grain warble), HNR 20-26 dB vs 2-12 dB (147 Hz vowel), pitch sd <=0.2 c vs up to 1.2 c. Dominant spectral peak stays near the input formant (preserved) while the engine scales it by the ratio (chipmunk/monster effect).
- **Sine input caveat**: PSOLA "fails" sines at ratio 2.0 (near-silence + AM) and scores poor sine-fit SNR on downshifts. This is expected spectral-envelope preservation (a sine has no energy at the shifted comb), not a bug; the engine wins all sine SNR comparisons. Sine metrics must not be read as voice quality.
- **Grain-width experiment**: widening grains beyond 1 input period (tried caps 16x, then 2x) re-introduces the source periodicity — at ratio ~0.5 the "quality" config outputs the *input* pitch (+1200 c). Canonical 1-period grains (`grainCap = 1`) are correct at all ratios; adopt that as the PSOLA default.
- **Latency (measured, envelope xcorr)**: engine 9-23 ms depending on input pitch (window-synced taps). PSOLA canonical mode: 10.9 ms @440 Hz input, 20.3 @220, 25.4 @147, 39.2 @110 (≈3.3 input periods; per-run adaptive provisioning). A live worst-case provisioning at the 80 Hz detection floor computes to ~42 ms — above the ~20 ms budget in PLAN-0.3; needs either adaptive latency, a tighter mark-finalization scheme, or a higher min-F0 assumption. This is the main open trade-off for the D3 gate.
- **CPU (Release, per second of audio)**: engine 55.9 ms (1 note) / 62.5 ms (4 notes) — YIN detection dominates; PSOLA 1.2-2.2 ms per voice, i.e. per-voice cost comparable to the windowed shifter's marginal cost (~2.2 ms) and negligible next to detection.

Build status:

- Debug and Release built by agent (VS 18 2026 generator, x64): `VoxChordShifterCompare` both configs, plugin VST3/Standalone Debug rebuilt to confirm no impact. Only pre-existing warnings.

User verification pending:

1. Decide the D3 gate direction from these numbers (PSOLA adoption path vs windowed-engine improvements), especially the latency trade-off above.
2. Optional: run `build/VoxChordShifterCompare_artefacts/Release/VoxChordShifterCompare.exe` to reproduce the tables.
3. No listening check possible yet (PSOLA is not in the plugin); wiring an A/B switch into the engine is the natural next iteration on this branch.

## 0.3.1 D1 diagnostics: offline harness + readable readout

Date: 2026-07-08

Scope: D1 follow-up. Adds an agent-runnable offline harness so the sine + low-MIDI experiment (exp #2) no longer needs a DAW, and relocates the on-screen D1 readout to a legible position. No DSP, parameter, or Release-audio behavior change. Build id `d1-lowpitch-diag-002`; project VERSION `0.3.0` -> `0.3.1`.

Implementation status:

- New CMake console-app target `VoxChordOfflineTest` (`tests/OfflineDiagnosticsMain.cpp` + `Source/SimpleChoirEngine.cpp` + `Source/MidiVoiceState.cpp`, links `juce::juce_audio_basics`). It drives `SimpleChoirEngine::render()` headlessly with a steady 440 Hz sine + one held MIDI note (A5/A4/A3/A2/A0 by MIDI 81/69/57/45/33) at 44.1 kHz / block 512, settles 2 s, then prints the D1 `PitchState` per note. Tooling only; does not touch the plugin build output or any DSP path.
- GUI (Debug only): moved `pitchDebugLabel` out of the cramped 16 px bottom slot (where it was illegible) into the empty band above the mini keyboard, font 12 -> 13.5 bold. Readout reformatted to front-load Ratio (raw->clamped) / Per/Win / Wet Hz (cents), then Note / Grain / Clamp#. Release layout unchanged (band stays empty).
- `SimpleChoirEngine` / detection / shifter / clamp logic unchanged; harness and readout are read-only observers.

Agent build + offline result (this iteration):

- Built Debug and Release (VS 18 2026 generator, x64) — both succeeded, all artifacts produced. Debug VST3 metadata still `VoxChord_dbg`.
- `VoxChordOfflineTest.exe` output (input sine 440 Hz fixed; target = held MIDI note):
  - MIDI 81 (880 Hz): ratio 2.000->2.000, Per/Win 0.08, clamp# 0, wetHz 879.5 (-1 c)
  - MIDI 69 (440 Hz): ratio 1.000->1.000, Per/Win 0.17, clamp# 0, wetHz 440.0 (0 c)
  - MIDI 57 (220 Hz): ratio 0.500->0.500, Per/Win 0.33, clamp# 0, wetHz 219.8 (-2 c)
  - MIDI 45 (110 Hz): ratio 0.250->0.250, Per/Win 0.67, clamp# 172, wetHz 109.8 (-4 c)
  - MIDI 33 (55 Hz): ratio **0.125->0.250 (clamped)**, Per/Win 1.33, clamp# 172, wetHz 109.8 (**+1196 c**, ~1 octave high)

Preliminary reading (sine case only):

- With a fixed 440 Hz input, detection is rock-steady (detIn 440.0) at every target, so for the *low-MIDI-note* scenario the failure is **shifter-side, specifically the ratio clamp**: below ratio 0.25 (targets >2 octaves under the input, e.g. 440->55) the output is clamped and lands ~an octave high. Downward shifts within 0.25..1.0 track to within a few cents. Per/Win climbs monotonically as the target drops (0.08 -> 1.33) and passes 0.67 exactly where the clamp starts biting.
- Caveat: this isolates the shifter (input pitch is trivial to detect). It does **not** exercise low-*input*-pitch detection instability — that is still experiment #3 (real low voice) and remains user-verified.

User verification pending:

1. Confirm the Debug D1 readout is now legible in the band above the mini keyboard (Ratio / Per/Win / Wet visible without clipping), and subtitle shows `Build: d1-lowpitch-diag-002`.
2. Confirm Release GUI is unchanged (no readout, no reserved space) and Release still identifies as `VoxChord`.
3. Real voice + low MIDI (exp #3): sing/hum into the Debug build with descending notes; report where instability begins and the readout values there — to confirm whether real-world low-pitch trouble is the same shifter clamp or adds a detection component.

## 0.3.0 D1 low-pitch instability diagnostics

Date: 2026-07-03

Implementation status:

- Started the `dev-0.3` branch iteration (see `directions/PLAN-0.3.md`); bumped project VERSION to `0.3.0`.
- Extended the Debug pitch-detector self-test (`SimpleChoirEngine::runPitchDetectorSelfTest`) with a second pass covering `50 / 60 / 65 / 70 / 80 / 90 / 100 / 110 / 130 Hz`, run with harmonic correction enabled so activation (`raw/2`, `raw/3`, `raw*2`, `raw*3`, or `none`) is visible per frequency. The original 12-frequency, correction-OFF pass is unchanged.
- Added shifter/window diagnostics to `PitchState`: `windowPitchHz`, the representative (lowest-target active) voice's MIDI note, its current grain window length in samples (`representativeGrainWindowSamples`), its pitch ratio before and after clamping (`representativePitchRatioRaw` / `representativePitchRatioClamped`), and `outputPeriodToWindowRatio = (sampleRate / targetHz) / windowLengthSamples`.
- Added a cumulative `ratioClampHitCount` (atomic on `SimpleChoirEngine`, counts how often a voice's unclamped input-to-target pitch ratio would fall outside `0.25-8.0`). Resets to 0 on Panic (`VoxChordAudioProcessor::processBlock`'s panic branch now calls `choirEngine.resetRatioClampHitCount()`) and on engine `reset()`.
- Added a lightweight positive-going zero-crossing frequency estimator (`updateWetZeroCrossing`) applied to the representative voice's post-Character wet sample each block, exposed as `wetZeroCrossingHz` plus `wetZeroCrossingCentsDeviation` against that voice's MIDI target frequency. Allocation-free; intended to be accurate for the sine-wave self test, not for real vocal input.
- All new diagnostic fields flow through the existing PitchState -> per-field atomic -> `getPitchState()` publishing pattern already used for the other pitch/character diagnostics (no new synchronization primitives beyond the one new atomic counter).
- GUI: split the existing 32px MIDI debug row into two 16px lines. Line 1 keeps the existing MIDI counters unchanged; line 2 is the previously-unused `pitchDebugLabel`, now shown only in Debug builds (`#if JUCE_DEBUG`) with the new diagnostics (`D1 | Note: ... | Win: ... | Grain: ...smp | Ratio: raw->clamped | Per/Win: ... | Clamp#: ... | WetHz: ... (Nc)`). Both labels' font reduced to 12pt to fit the tighter row height.
- Debug subtitle now appends `| Build: d1-lowpitch-diag-001` (Debug builds only); Release subtitle is unchanged (`VoxChord v<version>`).
- Explicitly did not change: pitch detection, harmonic correction logic, grain-window computation, pitch-ratio clamping behavior, or any other DSP path. All new computations are read-only observations recorded alongside the existing (unmodified) logic.

Known discrepancy found during this work (not fixed, flagging for D3):

- `SimplePitchDetector::minFrequencyHz` in code is `80.0f`, not the `70 Hz` nominal floor stated in SPEC.md / AGENTS.md. This means the low-frequency self-test's 70 Hz case (and anything below it) is already below the coded detection floor, which should be accounted for when reading the self-test results.

Build status:

- Not built by agent. User will build.

User verification pending:

1. Low-frequency self-test: enable `enableDebugStartupSelfTests` in `PluginProcessor.cpp` (or otherwise trigger `SimpleChoirEngine::runPitchDetectorSelfTest()`), run a Debug build, and report the `SelfTest(low) ... Hz -> Raw / Corrected / Stable / Confidence / HarmonicCorrection` lines for all 9 low frequencies from the debugger output window.
2. Sine wave + low MIDI: feed a 440 Hz (or similar) sine wave into a Debug build/Standalone, play MIDI notes A4, A3, A2, A1 in turn, and report the second debug line's `Ratio`, `Per/Win`, and `WetHz (Nc)` values plus perceived pitch stability at each note.
3. Real vocal + low MIDI: sing/hum into the same Debug build with descending MIDI notes and report where instability begins along with the same debug-line values at that point.
4. Confirm the Debug subtitle shows `VoxChord v0.3.0 | Build: d1-lowpitch-diag-001` and the new second debug line is visible without visually clipping or overlapping the MIDI counter line above it.
5. Confirm Release build subtitle is unchanged and the second debug line is not shown/does not take up space in Release.

## 0.2.0 Beta initial fixed version

Date: 2026-05-29

Implementation status:

- Fixed VoxChord project version at `0.2.0`.
- Marked this revision as the first beta baseline.
- Preserved the existing beta feature set and behavior; this update only changes version/release records.
- Debug VST3 naming behavior from `0.1.43` remains unchanged: Debug reports `VoxChord_dbg`, Release reports `VoxChord`.

Build status:

- Not rebuilt after the version-freeze metadata update.
- Previous Debug `ALL_BUILD` completed successfully before the version bump.

User verification pending:

- User rebuilds Debug/Release and confirms the GUI/version metadata shows `0.2.0`.

## 0.1.43 Debug plugin name split build fix

Date: 2026-05-29

Implementation status:

- Fixed the MSBuild path error caused by putting a generator expression into `JUCE_PRODUCT_NAME`.
- Debug shared-code builds now define `VoxChord_DEBUG_PLUGIN_NAME=1`.
- `VoxChordAudioProcessor::getName()` returns `VoxChord_dbg` when that Debug define is present.
- Debug VST3 wrapper and VST3 manifest-helper builds force-include `Source/VoxChordDebugPluginName.h`.
- `VoxChordDebugPluginName.h` undefines JUCE's default `JucePlugin_Name` and `JucePlugin_Desc` macros and redefines them as `VoxChord_dbg` for Debug VST3 wrapper/manifest compilation.
- Non-Debug builds continue to use `VoxChord`.
- VST3 artifact/output path remains `VoxChord.vst3`.
- Plugin code/manufacturer code, MIDI capability declarations, DSP behavior, and APVTS parameter IDs were not changed.

Build status:

- Debug build completed successfully after the fix.
- Verified `build/VoxChord_artefacts/Debug/VST3/VoxChord.vst3/Contents/Resources/moduleinfo.json` reports `Name: VoxChord_dbg`.
- Remaining warnings are existing JUCE/Harfbuzz codepage warnings and one existing unused local warning; no build errors.

User verification pending:

- Debug VST3 appears as `VoxChord_dbg` in the host after rebuild/rescan.
- Release VST3 still appears as `VoxChord`.
- Existing MIDI debug counters remain visible in the Debug build.

## 0.1.41 MIDI debug display focus

Date: 2026-05-29

Implementation status:

- Removed the `Build:` build identifier from the Debug subtitle.
- Debug subtitle now shows only `VoxChord v<version>`.
- Temporarily hid Pitch, Last MIDI event, voice-slot, Character, and pitch-test debug text from the debug row.
- Expanded the MIDI debug counter display to use the debug row width.
- Kept the processBlock-level MIDI counter text visible as `MIDI In: blocks <n> | last <n> | total <n> | nonempty <n>`.
- No MIDI processing, DSP behavior, APVTS parameter IDs, or plugin capability declarations were changed.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Debug subtitle no longer begins with `Build:`.
- MIDI debug row clearly shows only the MIDI input counters.
- Pitch/Character/self-test debug text no longer obscures the MIDI counters.

## 0.1.40 VST3 MIDI input diagnostics

Date: 2026-05-29

Implementation status:

- Confirmed `CMakeLists.txt` has `NEEDS_MIDI_INPUT TRUE`.
- Confirmed `VoxChordAudioProcessor::acceptsMidi()` returns `true`.
- Existing generated Visual Studio project artifacts also show `JucePlugin_WantsMidiInput=1` and `JucePlugin_VSTNumMidiInputs=16`; those artifacts are from an older configured version and will refresh on the user's next CMake/build step.
- Confirmed MIDI handling runs before audio input copy, pitch detection, voiced/unvoiced checks, and choir rendering.
- Confirmed Standalone/VST3 branching is not used for MIDI handling; wrapper branching is only used for audio input source selection.
- Added processBlock-level MIDI counters independent of Note On/Off interpretation.
- Added GUI MIDI debug text: `MIDI In: blocks <n> | last <n> | total <n> | nonempty <n>`.
- Updated Debug build string to `Build: midi-input-debug-001`.
- No DSP pitch-shift behavior, Character behavior, APVTS parameter IDs, or MIDI voice allocation behavior was changed.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- In VST3, `blocks` increments while the plugin is being processed.
- In VST3, `last` becomes greater than `0` on blocks where Waveform sends MIDI events.
- In VST3, `total` and `nonempty` increment when MIDI is delivered to `processBlock()`.
- If `blocks` increments but `total` remains `0`, the plugin is processing audio but MIDI is not reaching VoxChord from the host route.
- If `total` increments but note indicators do not change, the issue is inside VoxChord MIDI interpretation/GUI reflection.

## 0.1.39 GUI balance micro-adjustment

Date: 2026-05-28

Implementation status:

- Centered the `Character` title within the Character subcard.
- Centered the Level meter group horizontally inside the Level panel.
- Kept `OutL` and `OutR` directly adjacent as a connected stereo pair.
- Updated Debug build string to `Build: gui-balance-layout-001`.
- No DSP behavior or APVTS parameter behavior was changed.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Character title appears at the top center of the Character area.
- Output L/R meters sit slightly farther right than before.
- Level area feels closer to left/right symmetric.

## 0.1.38 GUI entry and live layout refinement

Date: 2026-05-28

Implementation status:

- Applied GUI-only layout and direct-entry refinements.
- Kept DSP behavior, APVTS parameter IDs, Character DSP, pitch shifter, Mono Out DSP, and mini keyboard behavior unchanged.
- Changed header utility button labels from `Lead` / `Mono` to `Auto Tune` / `Mono Out`.
- Shortened the right-side `Input Source` dropdown and `PANIC` button and aligned their right edges.
- Added editable value labels for `Voices`, `Glide`, `Spread`, and `Dry/Wet`.
- Kept editable value labels for `Input Gain`, `Output`, and `Amount`.
- `Voices` direct entry is parsed as an integer; `Glide`, `Spread`, `Dry/Wet`, and `Amount` are parsed as percentages.
- Reduced the Character `Type` dropdown height and increased the available `Amount` rotary area.
- Hid the compact MIDI `Notes` count from the top MIDI status row.
- Increased MIDI and Level panel height by reducing the Harmony panel height slightly.
- Brought MIDI and Level panels closer horizontally so MIDI extends farther right and Level starts farther left.
- Made Level meters narrower/taller and placed `OutL` / `OutR` directly adjacent.
- Updated Debug build string to `Build: gui-entry-layout-001`.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Header shows `Auto Tune`, `Input Source`, `Mono Out`, and `PANIC` without overlap.
- `Input Source` and `PANIC` are shorter and their right edges align.
- `Voices`, `Glide`, `Spread`, and `Dry/Wet` accept direct numeric entry.
- Character Amount knob is visibly larger than before.
- MIDI top status row no longer shows the compact input-note count.
- MIDI and Level panels feel taller and less cramped.
- Level meters are narrower/taller, with `OutL` and `OutR` connected horizontally.
- Existing DSP behavior is unchanged.

## 0.1.37 GUI micro layout adjustments

Date: 2026-05-27

Implementation status:

- Applied GUI-only micro-adjustments from `directions/0527_1.md`.
- Kept DSP behavior, APVTS parameter IDs, Character DSP, pitch shifter, Mono Out DSP, and mini keyboard behavior unchanged.
- Rearranged the header utility controls so `Lead` and `Input Source` share the top row, while `Mono` and a wide `PANIC` button share the second row.
- Shortened visible button labels from `Lead Tune` / `Mono Out` to `Lead` / `Mono` for compact live-layout readability.
- Added a visible `Character` title inside the Character subcard.
- Renamed the Character mode label from `Char Type` to `Type`.
- Enlarged the Character subcard and Character Amount knob area.
- Moved level meter dB values below the meter fill area and made the text slightly more readable.
- Slightly increased non-logo GUI label and section title font sizes.
- Updated Debug build string to `Build: gui-micro-layout-001`.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Header upper-right shows `Lead` and `Input Source` naturally on the top row.
- Header upper-right shows `Mono` and wide `PANIC` naturally on the second row.
- `Input Source` dropdown remains visible and usable.
- Character subcard clearly reads as `Character`, with `Type` and `Amount` labels.
- Character Amount knob is visibly larger than before.
- Input/Output meter dB values no longer overlap the meter fill.
- Existing DSP behavior is unchanged.

## 0.1.36 final GUI controls and direct numeric entry

Date: 2026-05-25

Implementation status:

- Corrected GUI layout responsibilities without changing DSP behavior.
- Split the header into `LogoArea`, `GainArea`, and `UtilityArea`.
- Used the center header space as `GainArea` for larger horizontal `Input Gain` and `Output` sliders.
- Added editable value labels for `Input Gain` and `Output`.
- Placed `Input Source`, `Lead Tune`, `Mono Out`, and a large horizontal `PANIC` button in `UtilityArea`.
- Displayed Character as a Harmony subcard that groups Character Type and Character Amount.
- Enlarged the Character Amount control area and added an editable percent value label.
- Direct numeric entry targets `Input Gain`, `Output`, and `Character Amount`.
- dB input accepts numeric text with optional `dB`; percent input accepts numeric text with optional `%`.
- Invalid numeric input reverts to the current APVTS value without changing the parameter.
- Out-of-range numeric input is clamped through the existing APVTS parameter ranges.
- Numeric edits write to the existing APVTS parameters; no parameter IDs were changed.
- Updated Debug build string to `Build: gui-final-controls-001`.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Header is visibly split into LogoArea / GainArea / UtilityArea.
- VoxChord logo right-side center space is used by the larger Input Gain / Output controls.
- Input Gain / Output values are readable and editable directly.
- UtilityArea contains Input Source, Lead Tune, Mono Out, and a large PANIC button.
- Character appears as one subcard containing Type and Amount.
- Character Amount is easier to operate and editable directly.
- Numeric invalid input does not change parameter values.
- Numeric out-of-range input clamps safely.
- Enter / Esc / focus lost do not break editing behavior.
- Existing DSP behavior is unchanged.

## 0.1.35 GUI responsibility and sizing correction

Date: 2026-05-25

Implementation status:

- Corrected GUI layout responsibilities without changing DSP behavior.
- Removed Pitch, Last, and Active/Notes display from the header.
- Moved Pitch, Last, and Notes into the MIDI panel.
- Moved Input Gain and Output Gain from the Level panel into the header controls area.
- Kept Input Source, Lead Tune, Mono Out, and PANIC in the header controls area.
- Enlarged the PANIC button in the header.
- Made the Level panel meter-focused and enlarged the vertical input/output meters.
- Widened the Character sub-area and enlarged the Character Amount control.
- Changed MIDI note count label to `Notes`.
- Updated Debug build string to `Build: gui-responsibility-fix-001`.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Header no longer duplicates Pitch / Last / Notes information.
- MIDI panel clearly shows Pitch, Last, and Notes.
- Header contains Input Gain, Output, Input Source, Lead Tune, Mono Out, and a larger PANIC button.
- Level panel is meter-focused and meters are larger.
- Character Amount is easier to operate than before.
- Existing DSP behavior is unchanged.

## 0.1.34 GUI layout correction

Date: 2026-05-25

Implementation status:

- Corrected the GUI layout without changing DSP behavior.
- Split the header into LogoArea and HeaderControlsArea.
- Moved Input Source, Lead Tune, Mono Out, PANIC, Pitch, Last, and Active note count into the header controls area.
- Removed the previous right-column Input / Lead, Level / Output, and Status panel split from the main layout.
- Expanded Harmony to use the full main width.
- Split the bottom area into a wide MIDI panel and a right-side Level panel.
- Grouped Input Gain, Output Gain, and Input/Output meters in the Level panel.
- Fixed Mini Keyboard black-key drawing so only C#, D#, F#, G#, and A# are drawn, positioned relative to white keys.
- Updated Debug build string to `Build: gui-layout-fix-001`.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- VoxChord logo right-side dead space is now used by controls/status.
- Header shows Lead Tune, Mono Out, PANIC, Pitch, Last, and Active note count.
- Harmony panel uses the horizontal space cleanly.
- Input/Output labels no longer overlap nearby controls.
- Input/Output meters are visible in the Level panel.
- Mini Keyboard no longer shows incorrectly spaced black-key patterns.
- Release UI remains readable.
- Existing DSP behavior is unchanged.

## 0.1.33 GUI layout, Mono Out, and mini MIDI keyboard

Date: 2026-05-25

Implementation status:

- Reorganized the GUI into Header, Harmony, Input / Lead, Level / Output, Status, and bottom MIDI/status areas.
- Grouped Character Type and Character Amount into one Character area.
- Added `monoOutputEnabled` APVTS bool parameter with GUI label `Mono Out`.
- Added final-stage Mono Out DSP: `0.5 * (left + right)` copied to L/R.
- Smoothed Mono Out switching over approximately `12 ms`.
- Expanded meter publishing to input peak plus output L/R peaks.
- Replaced horizontal meters with vertical meters.
- Added stereo output meter display for L/R; Mono Out displays matching L/R mono values after smoothing.
- Added display-only C2-C6 mini MIDI keyboard highlighting active MIDI notes.
- Kept Input Source on the main GUI.
- Did not implement physical output channel selection, output 3/4 routing, keyboard click input, variable keyboard range, or Options-page device settings.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Output meter is fully visible.
- Input and output meters are readable as vertical meters.
- Mono Out Off preserves stereo output.
- Mono Out On makes L/R the same mono signal without a large level jump.
- Mono Out switching does not create an obvious click.
- Mini keyboard highlights active MIDI notes from C2-C6.
- Existing Voice 8, Tuned Lead, Character, Input Gain, and input-synced pitch shifting still behave as before.

## 0.1.32 Character EQ redesign

Date: 2026-05-25

Implementation status:

- Reworked Character DSP from one-pole high/mid difference shaping into lightweight per-voice biquad EQ.
- Added reusable `CharacterBiquad` filter state to each harmony voice.
- Warm: high-shelf cut, low-mid boost, and very light soft saturation.
- Bright: high-shelf boost, presence boost, and low-mid cleanup.
- Vowel: slot-dependent formant-ish peaking EQ with mixed boost/cut centers.
- Digital: high/presence boost plus light soft saturation.
- Character Amount still acts as a clean-to-character blend and remains smoothed over `20 ms`.
- Character Type changes reset per-voice Character filter states.
- Added Debug Character relative delta display as `CharDelta rms/pk/rel`, with `rel` in dB.
- Did not change pitch ratio correction, pitch shifter design, input-synced window behavior, Voice 8, Tuned Lead, or the Character Type list.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Warm 100% sounds rounder/thicker and produces visible non-zero Character delta.
- Bright 100% sounds clearer/forward without excessive harshness.
- Vowel 100% gives a clear formant-ish voice-color change.
- Digital 100% sounds harder/artificial without excessive pitch instability.
- Amount 0% remains effectively Clean for all Character Types.
- Amount 50% is a usable intermediate color.
- Voice 8 + Character 100% does not break the output.
- Tuned Lead + Character 100% does not break the output.
- Character operation does not add obvious clicks.

## 0.1.31 Character Type internal mode mapping

Date: 2026-05-20

Implementation status:

- Fixed Character Type GUI-to-DSP internal mode mapping.
- Confirmed the root cause in JUCE: `ComboBoxParameterAttachment` maps by selected item index, not ComboBox item ID.
- The previous 4-item GUI attached to a 5-choice APVTS parameter produced APVTS values `0`, `1`, `3`, and `4` for Warm, Bright, Vowel, and Digital.
- Changed APVTS `characterMode` choices to the visible 4 choices only: Warm, Bright, Vowel, Digital.
- Added centralized conversion function `voxchord::characterModeGuiIndexToInternalMode()`.
- Internal DSP mapping is now `Warm -> 1`, `Bright -> 2`, `Vowel -> 3`, `Digital -> 4`.
- Updated `SimpleChoirEngine::sanitizeCharacterMode()` to clamp internal modes to `1-4`.
- Updated Debug build string to `Build: character-mode-map-001`.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Debug Character mode display shows `CharMode internal/safe` as Warm `1/1`, Bright `2/2`, Vowel `3/3`, Digital `4/4`.
- Warm at Amount `100%` produces non-zero `CharDelta` while MIDI harmony voices are sounding.
- Bright enters the intended Bright tone path, `applyCharacterTone()` `case 2`.

## 0.1.30 Compact Character debug display

Date: 2026-05-20

Implementation status:

- Hid Debug GUI pitch runtime detail fields by default.
- Added `showDebugPitchRuntimeDetails = false` in `PluginEditor.cpp` as the restore point.
- Hidden pitch fields: RMS, Raw, Corr, Disp, RatioIn, Conf, Voiced, Fix, RatioSmooth.
- Character diagnostics remain visible in the Debug subtitle.
- Self-test summary display remains hidden by default.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Debug subtitle is no longer filled by Raw/Corr and related pitch diagnostic fields.
- Character diagnostic fields are visible without being pushed out of view.
- `showDebugPitchRuntimeDetails = true` restores the pitch runtime details if needed later.

## 0.1.29 Debug self-test quiet mode

Date: 2026-05-20

Implementation status:

- Disabled Debug startup execution of `runPitchDetectorSelfTest()` and `runPitchShifterSelfTest()` by default.
- Left both self-test functions in the codebase for future restoration.
- Added `enableDebugStartupSelfTests = false` in `PluginProcessor.cpp` as the restore point.
- Disabled Debug GUI display of the Pitch Shifter SelfTest summary by default.
- Added `showDebugSelfTestSummary = false` in `PluginEditor.cpp` as the restore point.
- Runtime pitch and Character diagnostics remain visible in Debug builds.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Debug Standalone/VST3 startup no longer runs the PitchDetector/PitchShifter self-test DBG spam.
- Debug GUI subtitle no longer shows the Pitch Shifter SelfTest summary.
- Runtime pitch and Character diagnostics remain visible.

## 0.1.28 Character signal-path diagnostics

Date: 2026-05-20

Implementation status:

- Added Debug GUI diagnostics for Character signal-path verification.
- Debug subtitle now shows `CharMode raw/safe`, `CharAmt raw/sm`, and `CharDelta rms/pk`.
- `CharAmt raw` comes from APVTS parameter ID `character`.
- `CharAmt sm` is the processor-smoothed value passed to `SimpleChoirEngine`.
- `CharMode raw` comes from APVTS parameter ID `characterMode`.
- `CharMode safe` is the sanitized internal mode used by DSP.
- `CharDelta rms/pk` measures the difference between pre-character and post-character harmony voice samples inside the wet harmony render path.
- Character is currently specified to affect harmony voices only; it does not process Dry or Tuned Lead.

Build status:

- Not built by agent. User will build Debug/Release.

Debug test recommendation:

- Set `Dry/Wet = 100% Wet`.
- Set `Lead Tune = Off`.
- Set `Voice Count = 4` or `8`.
- Set `Character Type = Vowel`.
- Compare `Character Amount = 0%` and `100%`.
- At `0%`, `CharAmt raw/sm` should approach `0.00/0.00`, and `CharDelta rms/pk` should approach zero.
- At `100%`, `CharAmt raw/sm` should approach `1.00/1.00`, and `CharDelta rms/pk` should become non-zero while MIDI harmony voices are sounding.

## 0.1.27 Stronger Character coloration

Date: 2026-05-19

Implementation status:

- Strengthened Character Amount 100% tone coloration for Warm, Bright, Vowel, and Digital.
- Warm now applies stronger high attenuation and low warmth.
- Bright now applies stronger high emphasis.
- Vowel now uses per-slot mid coefficients across 8 voices for clearer variation.
- Digital now applies stronger high and mid emphasis.
- Character Amount tone blend uses `pow(amount, 1.2)` so low values stay controlled and 100% is clearer.
- Pitch detune, pitch ratio behavior, delay offset, and gain variation were not strengthened in this pass.
- Existing Voice 8, Tuned Lead, input-synced window, Glide, and Input Gain behavior are intended to remain unchanged.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Character Amount 0% remains effectively Clean for all Types.
- Character Amount 50% gives usable moderate coloration.
- Character Amount 100% makes Warm / Bright / Vowel / Digital clearly distinguishable.
- Warm 100% sounds rounder/warmer without becoming too muffled.
- Bright 100% sounds clearer/brighter without becoming painfully sharp.
- Vowel 100% makes vowel-like mid coloration easier to perceive.
- Digital 100% sounds more artificial/bright without making pitch feel unstable.
- Amount and Type changes do not add obvious clicks.
- Voice 8 + Character 100% and Tuned Lead + Character 100% do not break existing behavior.

## 0.1.26 Character Type plus Amount

Date: 2026-05-19

Implementation status:

- Split Character control into `Char Type` and `Amount`.
- `Char Type` uses existing `characterMode` with GUI choices: Warm, Bright, Vowel, Digital.
- `Formant-ish` display text was removed and renamed to `Vowel`.
- `Amount` reuses the existing `character` parameter ID; no new `characterAmount` ID was added.
- `Amount` range is `0.0-1.0`, displayed as 0-100%, default `0.0`.
- Amount scales Character pitch detune, per-slot gain variation, delay offset, and tone shaping.
- Amount `0%` should be effectively Clean regardless of selected Character Type.
- Amount is smoothed at the processor level over about `20 ms`.
- Existing input-synced window, Tuned Lead, Voice 8, and MIDI transition de-click behavior are intended to remain unchanged.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Character Type dropdown shows Warm / Bright / Vowel / Digital, with no visible Formant-ish entry.
- Character Amount knob is visible and changes from 0% to 100%.
- Character Amount 0% behaves like Clean.
- Character Amount 50% gives an intermediate coloration.
- Character Amount 100% gives the strongest selected Character Type effect.
- Warm, Bright, Vowel, and Digital all respond to Amount.
- Amount and Type changes do not create obvious clicks.
- Digital and Vowel do not make pitch accuracy feel unstable.
- Voice 8 and Tuned Lead still work together with Character enabled.

## 0.1.25 Priority B tuned lead / 8 voices / character modes

Date: 2026-05-19

Implementation status:

- Added `leadTuneEnabled` parameter and GUI toggle.
- Lead Tune uses nearest chromatic pitch correction from `correctionInputPitchHz`.
- Lead Tune replaces the dry side when enabled; original dry remains the dry side when disabled.
- Lead Tune falls back/crossfades to original dry when input pitch is unvoiced or invalid.
- Lead Tune dry-source switching is smoothed to reduce on/off clicks.
- Extended MIDI harmony voice capacity and `voiceCount` range from 4 to 8 voices.
- Added `characterMode` choice parameter and GUI dropdown: Clean, Warm, Bright, Formant-ish, Digital.
- Existing `character` parameter remains for compatibility but is not the visible primary control.
- Existing input-synced pitch shifter, window continuity, MIDI transition de-click, Input Gain, meters, and self-test summaries are intended to remain unchanged.

Build status:

- Not built by agent. User will build Debug/Release.

User verification pending:

- Standalone/VST3 open without parameter-state issues after adding `leadTuneEnabled` and `characterMode`.
- `Voice Count` can select up to 8 and displays/plays up to 8 MIDI harmony slots.
- `Lead Tune` off: Dry/Wet dry side remains original input.
- `Lead Tune` on and Dry/Wet 0%: dry side becomes chromatically tuned lead.
- `Lead Tune` on with invalid/unvoiced pitch: output safely falls back toward original dry without clicks.
- Character dropdown modes produce audible but lightweight differences without breaking pitch accuracy.
- Fast MIDI note changes remain de-clicked.

VoxChord の各バージョンで確認した動作を記録する。

## 0.1.0 scaffold

日付: 2026-05-17

対象ビルド:

- Debug Standalone: `build-vs18/VoxChord_artefacts/Debug/Standalone/VoxChord.exe`
- Debug VST3: `build-vs18/VoxChord_artefacts/Debug/VST3/VoxChord.vst3`

確認済み:

- Standalone 版で入力音声がスルーされることを確認した。
- Standalone 版で MIDI note indicator が正しく表示されることを確認した。
- Standalone 版で GUI から各パラメータを変更できることを確認した。
- VST3 版でも Standalone 版と同様に、入力音声スルー、MIDI note indicator、GUI パラメータ変更が動作することを確認した。
- 現時点で実際に出力音へ反映されるパラメータは `outputLevel` のみである。

想定通りの未実装:

- `tune` / `glide` / `character` / `spread` / `dryWet` は、まだ DSP に接続されていない。
- `dryWet` は wet engine 未実装のため、音声スルー状態では聴感上の変化を持たない。
- 高品質または簡易の pitch shifter は未実装。

未確認:

- Release Standalone の実行確認。
- Release VST3 の DAW 認識確認。
- Panic / All Notes Off の実機確認。
- MIDI stuck からの復帰確認。
- 長時間動作時の安定性。

## 0.1.1 phase 2 voice-state visibility

日付: 2026-05-17

対象ビルド:

- Debug Standalone: `build-vs18/VoxChord_artefacts/Debug/Standalone/VoxChord.exe`
- Debug VST3: `build-vs18/VoxChord_artefacts/Debug/VST3/VoxChord.vst3`
- Release Standalone: `build-vs18/VoxChord_artefacts/Release/Standalone/VoxChord.exe`
- Release VST3: `build-vs18/VoxChord_artefacts/Release/VST3/VoxChord.vst3`

実装済み:

- GUI に voice slot 表示を追加した。
- `voiceCount` によって無効化される slot を `off` として表示するようにした。
- 最後に受信した MIDI 関連イベントを `Last:` として表示するようにした。
- Panic button 押下時に `Last: Panic` が表示されるようにした。
- MIDI の Note On / Note Off / All Notes Off / All Sound Off / Reset Controllers を表示・処理対象にした。
- `outputLevel` に 20 ms の smoothing を追加し、音量変更時のクリックを減らす準備をした。

ビルド確認:

- Debug build 成功。
- Release build 成功。
- Debug VST3 生成成功。
- Debug Standalone 生成成功。
- Release VST3 生成成功。
- Release Standalone 生成成功。

ユーザー確認済み:

- Standalone / VST3 版で voice slot 表示が Note On / Note Off に追従することを確認した。
- Standalone / VST3 版で `voiceCount` を下げたとき、余剰 slot が `off` 表示になり、余剰 note が消えることを確認した。
- Standalone / VST3 版で Panic button 押下後に active note / slot が解除されることを確認した。

ユーザー確認待ち:

- Standalone 版で MIDI All Notes Off を受けたとき、`Last: All Notes Off` と表示され、active note / slot が解除されること。
- `outputLevel` 変更時に以前より音量変化が滑らかに感じられること。

想定通りの未実装:

- wet engine は未実装。
- `tune` / `glide` / `character` / `spread` / `dryWet` は、まだ出力音には反映されない。

## 0.1.2 phase 3A MIDI-gated wet bus

日付: 2026-05-17

対象ビルド:

- Debug Standalone: ユーザー確認予定。
- Debug VST3: ユーザー確認予定。
- Release Standalone: ユーザー確認予定。
- Release VST3: ユーザー確認予定。

実装済み:

- `SimpleChoirEngine` を追加した。
- wet bus 用の `dryBuffer` / `wetBuffer` を `prepareToPlay()` で事前確保するようにした。
- MIDI active slot があるときだけ wet voice を生成するようにした。
- 最初の wet voice はピッチシフトなしの入力音声コピーとして実装した。
- `dryWet` を実際の dry/wet mix に接続した。
- `spread` を wet voice の左右配置に接続した。
- `voiceCount` / Note Off / Panic による active slot 解除が wet voice 停止にも反映される構成にした。
- 追加 latency は 0 samples のまま。

ユーザー確認済み:

- MIDI note がない状態で `dryWet = 100%` にすると wet が無音になることを確認した。
- MIDI note がある状態で `dryWet = 100%` にすると入力音声コピーの wet が鳴ることを確認した。
- `dryWet = 0%` で従来通り dry のみになることを確認した。
- Note Off / Panic で wet voice が止まることを確認した。

ユーザー確認結果メモ:

- `dryWet` の中間値による混ざり方は、現状 dry と wet が同じ入力音声コピーのため聴感上は判別できなかった。
- `spread` による左右配置の変化は、現状 dry と wet が同じ入力音声コピーのため聴感上は判別できなかった。
- `voiceCount` による wet voice 数の変化は、現状 dry と wet が同じ入力音声コピーのため聴感上は判別できなかった。

想定通りの未実装:

- MIDI note の音程に合わせた pitch shift は未実装。
- `tune` / `glide` / `character` は、まだ出力音には反映されない。

## 0.1.3 phase 3B simple pitch shifter

日付: 2026-05-17

対象ビルド:

- Debug Standalone: ユーザー確認済み。
- Debug VST3: ユーザー確認済み。
- Release Standalone: ユーザー確認済み。
- Release VST3: ユーザー確認済み。

実装済み:

- `SimpleChoirEngine` に短い delay buffer と dual-window 読み出しによる簡易 pitch shift を追加した。
- 入力 pitch detection はまだ使わず、固定基準 pitch を C4 とした。
- MIDI note 周波数 / C4 を pitch ratio として wet voice の読み出しに反映した。
- pitch ratio は 0.25x - 4.0x に制限した。
- voice ごとに pitch ratio を 30 ms smoothing するようにした。
- `dryWet = 100%` で pitch shifted wet のみを確認できる構成にした。
- `spread` は引き続き wet voice の左右配置に反映される。
- Note Off / Panic による wet voice 停止は維持した。
- ホストへ報告する latency は 0 samples のまま。

ユーザー確認済み:

- MIDI note がない状態で `dryWet = 100%` にすると wet が無音になることを確認した。
- MIDI note がある状態で `dryWet = 100%` にすると pitch shifted wet が鳴ることを確認した。
- C4 付近の MIDI note で、wet が入力音に近い高さに聞こえることを確認した。
- C3 付近の MIDI note で、wet が低く聞こえることを確認した。
- C5 付近の MIDI note で、wet が高く聞こえることを確認した。
- 複数 MIDI note で複数 pitch の wet が重なることを確認した。
- `spread` を上げると複数 wet voice の左右配置が広がることを確認した。
- Note Off / Panic で wet voice が止まることを確認した。

想定される制限:

- まだ入力 pitch detection がないため、入力ボーカルの実際の音高には追従しない。
- 音質は確認用であり、クリック、金属感、グレイン感、濁りが出る可能性がある。
- pitch shift の内部 window により wet はわずかに遅れて聞こえる可能性があるが、ホスト報告 latency は 0 samples のまま。
- `tune` / `glide` / `character` は、まだ出力音には反映されない。

## 0.1.4 phase 3C pitch control parameters

日付: 2026-05-17

対象ビルド:

- Debug Standalone: ユーザー確認予定
- Debug VST3: ユーザー確認予定
- Release Standalone: ユーザー確認予定
- Release VST3: ユーザー確認予定

実装済み:

- `tune` を簡易 pitch shift の MIDI note 追従量に接続した。
- `glide` を voice ごとの pitch ratio smoothing に接続した。
- `character` を voice ごとの微小 detune / gain 差に接続した。
- 既存の `voiceCount` / `spread` / `dryWet` / `outputLevel` / Note Off / Panic の構造は維持した。
- 入力 pitch detection はまだ使わず、引き続き C4 固定基準の簡易 pitch shift とした。
- ホストへ報告する latency は 0 samples のままとした。

ユーザー確認待ち:

- `character = 0%` にしたうえで、`tune = 0%` では wet の pitch shift 量が小さくなること。
- `tune = 100%` で MIDI note に応じた pitch shift 量が強くなること。
- `voiceCount = 1` で前の note を押したまま次の note を押したとき、`glide` を上げるほど pitch 移動が遅くなること。
- `character = 0%` と `character = 100%` で、複数 voice の揺れ・厚み・音量差が変わること。
- 既存確認済みの dry/wet、spread、voiceCount、Note Off、Panic が破綻していないこと。

想定される制限:

- まだ入力 vocal の実 pitch には追従しない。
- pitch shifter は確認用の簡易方式であり、クリック、金属感、grain 感が残る可能性がある。
- glide は同一 voice slot の note 変更で最も分かりやすいため、確認時は `voiceCount = 1` の legato 操作を推奨する。

## 0.1.5 phase 3D stronger character spread

日付: 2026-05-17

対象ビルド:

- Debug Standalone: ユーザー確認予定
- Debug VST3: ユーザー確認予定
- Release Standalone: ユーザー確認予定
- Release VST3: ユーザー確認予定

実装済み:

- `character` の voice ごとの detune 幅を増やした。
- `character` に voice ごとの追加 delay offset を接続した。
- 追加 delay offset は既存の delay buffer 読み出し位置をずらす方式とし、新規バッファは追加していない。
- ホストへ報告する latency は 0 samples のままとした。
- `tune` / `glide` / `spread` / `dryWet` / `voiceCount` の既存接続は維持した。

ユーザー確認待ち:

- 複数 MIDI note / 複数 voice で `character = 0%` と `character = 100%` の差が以前より分かりやすいこと。
- `character = 100%` で wet に軽い厚み、ズレ、揺れ、濁りが加わること。
- `character` を上げても音量が極端に上がらないこと。
- Note Off / Panic で character 付き wet voice も停止すること。

想定される制限:

- `character` は自然な声質変換ではなく、現段階では detune / delay による個体差の付与である。
- `character` を上げると意図的に濁りや位相差が増えるため、設定によっては rough に聞こえる可能性がある。

ユーザー確認済み:

- `character` による voice ごとの delay offset / detune 増量が正しく動作することを確認した。
- `tune` / `glide` の正常な変化、およびその他パラメータへの追従が維持されていることを確認した。

追加観測:

- C5 より上の MIDI note が入力されたとき、note 表示は入力 MIDI 通りだが、実際の wet 出力音高が C5 相当で頭打ちになる現象を確認した。
- 現行実装では C4 固定基準に対して pitch ratio を 0.25x - 4.0x に制限しているため、少なくとも C5 より上も変化する想定であり、この頭打ちは仕様ではなく簡易 pitch shifter の制限または不具合として扱う。

次に確認 / 修正すべきこと:

- MIDI note から計算した pitch ratio と実際の聴感上の pitch が C5 以上で一致しているかを切り分ける。
- 現行 dual-window delay 読み出し方式が高い pitch ratio で破綻または折り返していないか確認する。
- 必要に応じて一時的に pitch ratio の安全上限を C5 相当に制限するか、高音域でも追従する方式へ差し替える。

調査結果:

- GUI の note 表示は `juce::MidiMessage::getMidiNoteName(note, true, true, 3)` を使っているため、MIDI note 60 が `C3` と表示される。
- DSP の neutral 基準 `referenceFrequencyHz = 261.625565f` は MIDI note 60 の周波数であり、GUI 表示上は `C3` に対応する。
- したがって「wet 音が入力と同じ音高になるのが C3」という観測は、DSP 基準と GUI 表示の対応として正しい。
- GUI 表示上の `C5` は MIDI note 84 で、MIDI note 60 の 4 倍周波数に相当する。
- 現行実装は `maxPitchRatio = 4.0f` で上限 clamp しているため、GUI 表示上の C5 より上が C5 相当に頭打ちになる。
- 原因は pitch shifter の偶発的な破綻ではなく、octave 表示規約と `maxPitchRatio` 上限の組み合わせである可能性が高い。

修正候補:

- GUI / ドキュメント上は「C3 表示 = MIDI note 60」を明記し、現行の有効上限を GUI 表示 C5 までとする。
- あるいは `maxPitchRatio` を 8.0f まで拡張し、GUI 表示 C6 まで追従できるか検証する。ただし高い pitch ratio ほど簡易 pitch shifter の音質劣化リスクが高い。
- より根本的には、固定基準ではなく入力 pitch detection を入れて、入力 vocal pitch から MIDI target への比率を計算する。

## 0.1.6 phase 3E pitch reference and detector entry

日付: 2026-05-18

対象ビルド:

- Debug Standalone: ユーザー確認予定
- Debug VST3: ユーザー確認予定
- Release Standalone: ユーザー確認予定
- Release VST3: ユーザー確認予定

実装済み:

- GUI subtitle に `C3 = MIDI 60` を表示し、現行の octave 表示基準を明示した。
- `maxPitchRatio` を `4.0x` から `8.0x` に拡張した。
- `SimpleChoirEngine` に簡易 pitch detector の入口を追加した。
- pitch detector は Schmitt trigger 風の zero-crossing 検出で、入力 mono signal の概算 frequency を block ごとに更新する。
- 入力 pitch を検出できた場合は `MIDI target frequency / detected input frequency` を pitch ratio として使う。
- 入力 pitch を検出できない場合は従来通り MIDI note 60 / 261.625565 Hz を fallback reference として使う。
- 追加のファイル I/O、processBlock 内の動的メモリ確保、ホスト報告 latency の変更は行っていない。

ユーザー確認待ち:

- GUI subtitle に `C3 = MIDI 60` が表示されること。
- C5 より上の MIDI note で wet pitch が以前より上へ追従すること。
- 入力 vocal の音高を変えたとき、同じ MIDI note でも wet の変換量が変わること。
- 無音時または pitch 検出不能時に、従来の C3 表示基準 fallback として動作すること。
- `tune` / `glide` / `character` / `spread` / `dryWet` / `voiceCount` / Panic が破綻していないこと。

想定される制限:

- pitch detector は現段階では確認用の簡易方式であり、息成分、倍音、ビブラート、子音、ノイズで誤検出する可能性がある。
- 高音域は `maxPitchRatio = 8.0x` まで許可したが、簡易 pitch shifter の音質劣化や grain 感が増える可能性がある。
- 検出 pitch は GUI にはまだ表示していない。

## 0.1.7 phase 3F pitch debug visibility

日付: 2026-05-18

対象ビルド:

- Debug Standalone: ユーザー確認予定
- Debug VST3: ユーザー確認予定
- Release Standalone: ユーザー確認予定
- Release VST3: ユーザー確認予定

ユーザー確認結果:

- C5 より上の MIDI note では、引き続き C5 相当の wet pitch が出力される。
- 入力 vocal pitch に対して wet pitch が追従している様子は確認できなかった。

再確認した実装状態:

- コード上の `maxPitchRatio` は `8.0f` に拡張済みであり、計算上は GUI 表示 C5 より上も許可している。
- pitch ratio 計算は、検出 pitch が 0 より大きい場合 `targetFrequency / detectedInputFrequency` を使う。
- 検出 pitch が 0 の場合は、従来通り MIDI note 60 / 261.625565 Hz を fallback reference として使う。
- したがって、実測どおり変化しない場合は、pitch detector が 0 のまま、または簡易 pitch shifter が高 ratio を聴感上正しく出せていない可能性が高い。

実装済み:

- GUI に `Pitch: --` / `Pitch: xxx.x Hz` の debug 表示を追加した。
- `SimpleChoirEngine` の検出 pitch を `PluginProcessor` 経由で atomic publish し、GUI timer から読み出すようにした。
- pitch detector の zero-crossing threshold を下げ、低めの入力レベルでも検出しやすくした。

ユーザー確認待ち:

- 入力音を入れたとき `Pitch: --` から Hz 表示へ変わるか。
- 声の音高を上下させたとき、表示 Hz が追従するか。
- Hz 表示が出ている状態で、同じ MIDI note に対する wet pitch の変換量が入力 pitch に応じて変わるか。
- C5 より上の MIDI note で、Hz 表示の有無によって頭打ち挙動が変わるか。

## 0.1.8 phase 3G visible pitch debug label

日付: 2026-05-18

対象ビルド:

- Debug Standalone: ユーザー確認予定
- Debug VST3: ユーザー確認予定
- Release Standalone: ユーザー確認予定
- Release VST3: ユーザー確認予定

ユーザー確認結果:

- 0.1.7 では GUI に `Pitch: --` / `Pitch: xxx.x Hz` が表示されないことを確認した。

再確認した実装状態:

- `pitchDebugLabel` 自体は作成され `addAndMakeVisible()` されていた。
- ただし top status row 内の右側メーター群に混ぜていたため、表示位置が分かりにくい、またはレイアウト上で見落とされる可能性があった。

実装済み:

- `Pitch` debug 表示を top row から event row の右側へ移動した。
- 既存の `MIDI:` 行にも `| Pitch: --` / `| Pitch: xxx.x Hz` を追加表示するようにした。
- subtitle にも `Pitch` debug 表示を重複表示し、少なくとも 1 箇所では確認できるようにした。
- バージョンを `0.1.8` に更新した。

ユーザー確認待ち:

- GUI 上で `Pitch: --` が見えること。
- 入力音を入れたとき、`Pitch: xxx.x Hz` に変わること。
- MIDI row / event row / subtitle のいずれかで Pitch 表示が確認できること。

## 0.1.9 phase 3H YIN pitch detector stabilization

日付: 2026-05-18

対象ビルド:

- Debug Standalone: ユーザー確認予定
- Debug VST3: ユーザー確認予定
- Release Standalone: ユーザー確認予定
- Release VST3: ユーザー確認予定

実装方針:

- `DIRECTION0518.md` に従い、zero crossing ベースの pitch detector を廃止した。
- 既存の 4 voice choir / MIDI 制御 / 基本 UI 構造は維持した。
- 音質改善や新機能追加ではなく、入力 pitch 検出パイプラインの安定化を目的とした。

採用したアルゴリズム:

- YIN / CMNDF
- `frameLength = 2048 samples`
- `hopSize = 512 samples`
- `pitchRange = 70-1000 Hz`
- `rmsGateDb = -45.0 dBFS`
- `confidence = 1.0 - cmndfValue`
- `confidenceThreshold = 0.75`
- `smoothingAlpha = 0.2`
- `holdTimeMs = 100 ms`

実装済み:

- 入力音声を detector 内部の ring buffer に蓄積し、512 samples ごとに 2048 samples frame を解析するようにした。
- frame RMS を計算し、RMS gate 未満では raw pitch / confidence / voiced を無効化するようにした。
- YIN の difference function と cumulative mean normalized difference function を実装した。
- confidence が低い raw pitch を `stablePitchHz` に即反映しないようにした。
- `rawPitchHz`, `stablePitchHz`, `confidence`, `voiced`, `inputRmsDb` を持つ `PitchState` を追加した。
- ハーモニー生成側は raw pitch ではなく `stablePitchHz` を参照するようにした。
- octave 誤検出対策として、前回 stable pitch に近い `raw`, `raw / 2`, `raw * 2` を候補にする補正を追加した。
- 100 ms の hold を追加し、一瞬の検出失敗で stable pitch が即 0 にならないようにした。
- GUI subtitle に `Build: pitch-yin-001`, RMS, Raw Pitch, Stable Pitch, Confidence, Voiced を表示するようにした。

ユーザー確認待ち:

- 無音時に Raw Pitch / Stable Pitch が暴れないこと。
- Input RMS dB が GUI で確認できること。
- 持続母音で Stable Pitch が大きく暴れないこと。
- 子音やノイズでランダムな pitch が出にくいこと。
- Raw Pitch が多少揺れても Stable Pitch がなめらかになること。
- Confidence が低いときに `stablePitchHz` へ反映されにくいこと。
- ハーモニー生成が `stablePitchHz` に基づいて動くこと。
- subtitle の `Build: pitch-yin-001` により新しいビルドであることを確認できること。

## 0.1.24 focused live GUI layout

Date: 2026-05-19

Target builds:

- Debug Standalone: user verification pending
- Debug VST3: user verification pending
- Release Standalone: user verification pending
- Release VST3: user verification pending

Implemented:

- Removed the unused Tune knob from the visible GUI.
- Kept the `tune` APVTS parameter for compatibility.
- Moved Input Source selection to the upper-right area.
- Moved Input Gain, Output Gain, and PANIC to the upper-right area.
- Changed Input Gain and Output Gain to smaller horizontal controls.
- Changed the main performance knob row to `Voices`, `Glide`, `Character`, `Spread`, and `Dry/Wet`.
- Replaced text-only input/output meter labels with horizontal bar-style meter components.
- Moved input/output bar meters to the lower-right area.
- GUI Debug build string updated to `Build: gui-layout-001`.
- CMake project version updated to `0.1.24`.

Not changed:

- No parameter ID was removed or renamed.
- No DSP, pitch detector, input-synced window, or MIDI de-click behavior was changed.

Verification pending:

- Confirm Tune knob is no longer visible.
- Confirm Input Source, Input Gain, Output Gain, and PANIC are grouped in the upper-right area.
- Confirm input/output levels are visually readable as bar meters in the lower-right area.
- Confirm existing parameter automation/state compatibility is preserved.

## 0.1.23 priority A live usability pass

Date: 2026-05-19

Target builds:

- Debug Standalone: user verification pending
- Debug VST3: user verification pending
- Release Standalone: user verification pending
- Release VST3: user verification pending

Implementation request:

- Follow `directions/0519_1.md` priority A items.
- Do not change PitchDetector, input-synced window pitch shifter, ASIO/Standalone/VST3 basics, or existing parameter IDs.

Implemented:

- Release build top debug subtitle now shows only `VoxChord v<version>`.
- Debug build keeps detailed self-test, pitch, RMS, confidence, voiced, harmonic correction, ratio smoothing, and build tag display.
- Added `inputGainDb` APVTS parameter: `-24.0 dB` to `+24.0 dB`, default `0.0 dB`, step `0.1 dB`.
- Added GUI Input Gain knob.
- Input Gain is applied after Input Source selection and before Pitch Detector / Harmony / dry path / Input Meter.
- Input Gain uses `20 ms` smoothing.
- Changed wet voice gain from active-count-normalized gain to constant voice-level style gain with `baseVoiceGain = 0.45`.
- Changed voice stealing assignment to prefer the active voice with the nearest MIDI note to the incoming note, using oldest age as a tie breaker.
- GUI Debug build string updated to `Build: priority-a-001`.
- CMake project version updated to `0.1.23`.

Not changed:

- No empirical ratio correction coefficient was added.
- PitchDetector behavior was not changed.
- Input-synced window and MIDI de-click behavior remain in place.
- No new pitch shifter, reverb, Tuned Lead, Voice 8, PSOLA, or formant shifter was added.

Verification pending:

- Release build top display shows version only.
- Debug build still shows detailed debug status.
- Input Gain `-12 / 0 / +12 dB` changes input level, input meter, pitch detector input, and harmony input consistently.
- Voice Count `1 / 2 / 4` keeps per-voice loudness more consistent, while total wet level may rise naturally.
- Fast chord movement such as `C-E-G -> D-F-A` maps closer notes together more naturally.

## 0.1.22 phase 3T MIDI note transition de-click

Date: 2026-05-19

Target builds:

- Debug Standalone: user verification pending
- Debug VST3: user verification pending
- Release Standalone: user verification pending
- Release VST3: user verification pending

User finding:

- Input-synced window made harmony muddiness almost negligible.
- Click/pop artifacts from window changes were greatly reduced.
- Occasional clicks remain when MIDI input changes quickly.

Implemented:

- Kept the input-synced window pitch shifter path.
- Added per-voice attack/release envelope for MIDI note transitions.
- New voices fade in over approximately `8 ms`.
- Released voices fade out over approximately `12 ms` and continue rendering during release.
- MIDI target ratio changes now use short log-domain smoothing when Glide is off.
- Existing slot note changes preserve `phaseA`, `phaseB`, and active `windowSamplesA/B`.
- Active grains still do not change window length mid-grain.
- GUI debug build string updated to `Build: midi-declick-001`.
- CMake project version updated to `0.1.22`.

Not changed:

- No empirical ratio correction coefficient was added.
- PitchDetector behavior was not changed.
- The input-synced window continuity behavior remains in place.

Verification pending:

- User build of Debug/Release targets.
- Confirm existing pitch shifter self test PASS behavior is unchanged.
- Confirm fast MIDI note changes produce fewer clicks.
- Confirm Note Off release does not feel too sluggish for live playing.

## 0.1.21 phase 3S input-synced window continuity

Date: 2026-05-19

Target builds:

- Debug Standalone: user verification pending
- Debug VST3: user verification pending
- Release Standalone: user verification pending
- Release VST3: user verification pending

User finding:

- Input-synced window significantly improved pitch accuracy.
- In real use, short click/pop artifacts can occur.
- The likely cause is not CPU dropout, but delay/readPosition discontinuity from dynamic `pitchWindowSamples` changes.

Implemented:

- Separated pitch-ratio input and window-length input.
- `correctionInputPitchHz` remains the source for MIDI pitch ratio.
- Added slower-smoothed `windowPitchHz` for input-synced window calculation.
- Added per-voice `windowSamplesA` and `windowSamplesB`.
- `delayA` and `delayB` now use each read window's own window length.
- Target window length is no longer applied immediately to currently playing grains.
- Each A/B window adopts a new window length only at its own phase wrap.
- Per-wrap window length changes are limited by `maxWindowChangeRatioPerGrain` and `maxWindowChangeSamplesPerGrain`.
- GUI debug build string updated to `Build: input-synced-window-continuity-001`.
- CMake project version updated to `0.1.21`.

Not changed:

- No empirical ratio correction coefficient was added.
- PitchDetector behavior was not changed.
- Input-synced window remains the render-path default candidate.

Verification pending:

- User build of Debug/Release targets.
- Confirm pitch accuracy remains close to the input-synced window build.
- Confirm click/pop artifacts during vocal pitch changes are reduced.
- Confirm abrupt pitch changes do not create stuck or unstable grains.

## 0.1.20 phase 3R separated self test summaries and expanded input-sync tests

Date: 2026-05-19

Target builds:

- Debug Standalone: user verification pending
- Debug VST3: user verification pending
- Release Standalone: user verification pending
- Release VST3: user verification pending

Context:

- User confirmed that the input-synced window direction is effective.
- Next diagnostic need: fixed-window and input-synced-window self test summaries must be separated so fixed failures do not obscure input-synced results.
- Low input frequencies can produce long windows, so window tuning values should be easy to adjust.

Implemented:

- Split `PitchShifterSelfTestSummary` into separate `fixedWindow` and `inputSyncedWindow` mode summaries.
- GUI debug subtitle now reports fixed and input-synced self test PASS/FAIL independently.
- Input-synced window is now the render-path default candidate via `useInputSyncedPitchWindowByDefault = true`.
- Window constants are grouped for tuning: `fixedPitchWindowSeconds`, `inputSyncedPitchWindowCycles`, `inputSyncedMinWindowSamples`, `inputSyncedMaxWindowSamples`.
- Input-synced self test coverage was expanded to inputs `100/150/220/330/440/660/880 Hz` and ratios `0.5/0.75/1.0/1.5/2.0`.
- Fixed-window representative cases remain for regression comparison.
- GUI debug build string updated to `Build: input-synced-window-002`.
- CMake project version updated to `0.1.20`.

Not changed:

- No empirical ratio correction coefficient was added.
- PitchDetector behavior was not changed.
- The delay-window pitch shifter structure was not replaced.

Verification pending:

- User build of Debug/Release targets.
- Confirm the GUI shows separate `Fixed` and `InputSync` self test summaries.
- Confirm DBG output includes the expanded input-synced test range.
- Check whether low-frequency cases such as `100 Hz * 0.5` remain acceptable with the current max window clamp.

## 0.1.19 phase 3Q input-synced pitch window prototype

Date: 2026-05-19

Target builds:

- Debug Standalone: user verification pending
- Debug VST3: user verification pending
- Release Standalone: user verification pending
- Release VST3: user verification pending

Context:

- Previous PitchShifterSelfTest results indicated that read speed, phaseDelta, delayStep, and phaseWrap behaved according to theory.
- Spectral diagnostics showed that the dominant output peak could still shift away from the expected frequency.
- Current hypothesis: the fixed-window delay shifter's non-input-synchronous crossfade/grain length may create sidebands or an effective spectral peak offset.

Implemented:

- Added an experimental input-F0-synced pitch window mode without empirical ratio correction.
- Active window formula: `periodSamples = sampleRate / correctionInputPitchHz`.
- Active window formula: `windowSamples = clamp(round(6.0 * periodSamples), 256, 4096)`.
- Invalid or missing `correctionInputPitchHz` falls back to the existing fixed `18 ms` window.
- `renderPitchShiftedSample()` now receives the active `windowSamples` explicitly and keeps the theoretical relation `phaseDelta = (1 - ratio) / windowSamples`.
- Delay buffer allocation now reserves for the maximum 4096-sample window.
- PitchShifterSelfTest now keeps fixed-window cases and adds input-synced comparison cases for `440/660/880 Hz * 0.5` and `440 Hz * 2.0`.
- SelfTest DBG output now includes `windowMode`, active `pitchWindowSamples`, `fixedPitchWindowSamples`, `inputPeriodSamples`, and `inputSyncedWindowCycles`.
- GUI debug build string updated to `Build: input-synced-window-001`.
- CMake project version updated to `0.1.19`.

Not changed:

- No empirical ratio correction coefficient was added.
- PitchDetector behavior was not changed.
- The pitch shifter algorithm was not replaced.

Verification pending:

- User build of Debug/Release targets.
- Compare DBG output for fixed vs input-synced window cases, especially ratio `0.5`.
- Check whether the top spectral peak moves closer to expected frequencies for `220/330/440 Hz` expected outputs.

## 0.1.18 phase 3P pitch shifter spectral diagnostics

日付: 2026-05-19

対象ビルド:

- Debug Standalone: ユーザー確認待ち
- Debug VST3: ユーザー確認待ち
- Release Standalone: ユーザー確認待ち
- Release VST3: ユーザー確認待ち

実装方針:

- pitch shifter の ratio 補正や音質変更は行わない。
- PitchShifterSelfTest の出力波形に対して、expected/measured 付近と sideband を確認するためのスペクトル診断ログを追加する。

実装済み:

- 指定4ケースに `PitchShifterSpectrum` DBG 行を追加した。
- 対象ケースは `440 Hz * 0.5 -> 220 Hz`, `660 Hz * 0.5 -> 330 Hz`, `880 Hz * 0.5 -> 440 Hz`, `440 Hz * 2.0 -> 880 Hz`。
- top 5 spectral peaks を frequency / magnitude で表示するようにした。
- expected frequency bin magnitude を表示するようにした。
- measured frequency bin magnitude を表示するようにした。
- measured result に使っている周波数源を `zeroCrossMeasured` と明記した。
- スペクトル解析は self test output の tail に対して Hann window + Goertzel scan で行う。
- GUI debug 表示を `Build: pitch-shifter-spectrum-001` に更新した。
- CMake project version を `0.1.18` に更新した。
- `SPEC.md` に spectral diagnostics 仕様を追記した。

未確認:

- ユーザー環境での Debug / Release ビルド。
- expected frequency 付近に強い peak があるか。
- zero-cross measured frequency 付近に別の強い peak があるか。
- window/crossfade 由来の sideband が top 5 に出るか。
- ratio `0.5`, expected `330 Hz` 周辺の peak 構造。

次に確認すべきこと:

- Debug Standalone を起動し、`PitchShifterSpectrum` 行を確認すること。
- top 5 peak と expectedBin / measuredBin の magnitude を比較すること。
- expectedBin が最大 peak なのか、zero-cross measured 付近や sideband が強いのかを確認すること。

## 0.1.17 phase 3O pitch shifter phase wrap diagnostics

日付: 2026-05-19

対象ビルド:

- Debug Standalone: ユーザー確認待ち
- Debug VST3: ユーザー確認待ち
- Release Standalone: ユーザー確認待ち
- Release VST3: ユーザー確認待ち

ユーザー確認済みの 0.1.16 self test 傾向:

- ratio `1.0` は完全一致。
- target ratio `2.0` -> actual ratio `2.01008`
- target ratio `1.5` -> actual ratio `1.50505`
- target ratio `0.5` -> actual ratio `0.49495`
- ratio が `1.0` から離れる方向に実効 ratio が約 `1.010` 倍過剰に動いている。

実装方針:

- 経験的な ratio 補正係数は追加しない。
- pitch shifter の音を変えず、phase / delay / read position / window wrap の実測診断ログだけを追加する。

実装済み:

- PitchShifterSelfTest の各ケースで phaseA / phaseB の wrap interval samples を計測するようにした。
- `measuredDelayStepA/B avg/min/max/count` を DBG に追加した。
- `measuredReadStepA/B avg/min/max/count` を DBG に追加した。
- `phaseWrapA/B count/avg/min/max` を DBG に追加した。
- read position step は delay buffer wrap の影響で巨大差分にならないよう circular delta として計測する。
- GUI debug 表示を `Build: pitch-shifter-wrap-diagnostics-001` に更新した。
- CMake project version を `0.1.17` に更新した。
- `SPEC.md` に phase wrap / delay step / read step 診断仕様を追記した。

コード再確認メモ:

- `renderPitchShiftedSample()` は delayA/delayB と gainA/gainB を現在の phaseA/phaseB から計算し、`readDelayLine()` 後に phaseA/phaseB を更新する。
- `readDelayLine()` は `readPosition = writeIndex - delaySamples` 相当の計算を行い、circular buffer 内に wrap した後、`index0=floor(readPosition)`, `index1=index0+1`, `fraction=readPosition-index0` で線形補間する。
- ratio `2.0` では理論上 delay step は `-1.0 sample/output sample`、read step は `2.0 sample/output sample`。
- ratio `0.5` では理論上 delay step は `+0.5 sample/output sample`、read step は `0.5 sample/output sample`。
- `pitchWindowSamples=864` で ratio `2.0` の場合、phase wrap interval は理論上 `864 samples`。

未確認:

- ユーザー環境での Debug / Release ビルド。
- phaseWrapA/B の actual wrap interval が `pitchWindowSamples` と一致するか。
- measuredDelayStepA/B が理論 delay step と一致するか。
- measuredReadStepA/B が theoreticalReadSpeed と一致するか。
- これらが一致する場合、次の疑いを window crossfade / effective window length / 測定窓へ進めること。

次に確認すべきこと:

- Debug Standalone を起動し、ratio `2.0`, `1.5`, `0.5` の `measuredDelayStep`, `measuredReadStep`, `phaseWrap` を確認すること。
- phase wrap interval が約 `855 samples` ではなく `864 samples` か確認すること。
- delay/read step が理論値と一致するか確認すること。

## 0.1.16 phase 3N pitch shifter ratio diagnostics

日付: 2026-05-19

対象ビルド:

- Debug Standalone: ユーザー確認待ち
- Debug VST3: ユーザー確認待ち
- Release Standalone: ユーザー確認待ち
- Release VST3: ユーザー確認待ち

ユーザー確認済みの 0.1.15 self test 傾向:

- ratio `2.0` は約 `+8.70 cents`
- ratio `1.5` は約 `+5.82 cents`
- ratio `0.5` は約 `-17.56` から `-17.59 cents`
- 実効 ratio は target ratio からランダムではなく系統的にずれている可能性がある。

実装方針:

- 経験的な ratio 補正係数は追加しない。
- pitch detector 改善、choir 音質改善、新 pitch shifter 追加は行わない。
- まず ratio 1.0 と phase/delay/read speed の診断ログを追加し、原因が phaseDelta / delay / readPosition / interpolation / measurement のどこにあるか切り分ける。

実装済み:

- PitchShifterSelfTest に ratio `1.0` ケースを追加した。
- 追加ケースは `440 Hz * 1.0 -> 440 Hz`, `660 Hz * 1.0 -> 660 Hz`, `880 Hz * 1.0 -> 880 Hz`。
- 各ケースの debug output に `actual ratio`, `actual/target`, `phaseDelta`, `delayStep`, `theoreticalReadSpeed` を追加した。
- GUI summary に worst case の actual ratio を追加した。
- GUI debug 表示を `Build: pitch-shifter-diagnostics-001` に更新した。
- CMake project version を `0.1.16` に更新した。
- `SPEC.md` に ratio 1.0 追加ケースと診断ログ仕様を追記した。

コード再確認メモ:

- 現在の phase 更新順序は、delay/read 計算後に `phaseA` / `phaseB` を更新する形。
- `readDelayLine()` は `readPosition = writeIndex - delaySamples` を circular buffer 内へ wrap し、`index0=floor(readPosition)`, `index1=index0+1`, `fraction=readPosition-index0` で線形補間している。
- 式だけを見ると `delay = baseDelay + phase * pitchWindowSamples`, `phaseDelta = (1 - ratio) / pitchWindowSamples` なので、`delayStep = 1 - ratio`, `readPositionStep = 1 - delayStep = ratio` となる。
- したがって、現段階では数学式上の read speed は target ratio と一致する想定であり、残る切り分け対象は window wrap/crossfade, window 有効長, interpolation, self test measurement である。

未確認:

- ユーザー環境での Debug / Release ビルド。
- ratio `1.0` の measured frequency と error cents。
- ratio `1.0` の誤差が十分小さいか。
- actual/target が ratio 依存で同じ傾向を示すか。
- GUI summary と DBG 詳細ログが一致するか。

次に確認すべきこと:

- Debug Standalone を起動し、ratio `1.0` 3ケースの `PitchShifterSelfTest` 詳細ログを確認すること。
- 各ケースの `actual ratio`, `actual/target`, `phaseDelta`, `delayStep`, `theoreticalReadSpeed` を確認すること。
- ratio `1.0` でも誤差が出る場合は measurement / readDelayLine / delay tap 側を優先して疑うこと。
- ratio `1.0` が正確で ratio != 1 だけずれる場合は window wrap/crossfade または phase window 有効長を優先して疑うこと。

## 0.1.15 phase 3M pitch shifter self test GUI summary

日付: 2026-05-19

対象ビルド:

- Debug Standalone: ユーザー確認待ち
- Debug VST3: ユーザー確認待ち
- Release Standalone: ユーザー確認待ち
- Release VST3: ユーザー確認待ち

実装方針:

- PitchShifterSelfTest の詳細ログは `DBG()` のまま残し、GUI debug 欄にも成否要約を表示する。
- pitch shifter 本体、pitch detector、MIDI 処理、choir 音質は変更しない。

実装済み:

- `PitchShifterSelfTestSummary` を追加した。
- `SimpleChoirEngine::runPitchShifterSelfTest()` が max error cents と worst case を保存するようにした。
- `SimpleChoirEngine::getPitchShifterSelfTestSummary()` と `VoxChordAudioProcessor::getPitchShifterSelfTestSummary()` を追加した。
- GUI debug subtitle に `Pitch Shifter SelfTest: PASS / FAIL`, max error cents, worst case input Hz, worst case ratio, worst case measured Hz を表示するようにした。
- self test 未実行時は `Pitch Shifter SelfTest: NOT RUN` と表示するようにした。
- GUI debug 表示を `Build: pitch-shifter-selftest-gui-001` に更新した。
- CMake project version を `0.1.15` に更新した。
- `SPEC.md` に GUI summary 仕様を追記した。

未確認:

- ユーザー環境での Debug / Release ビルド。
- Debug Standalone 起動時に GUI debug 欄で PASS/FAIL が見えること。
- GUI の max error cents / worst input / worst ratio / worst measured が `DBG()` 詳細ログと一致すること。
- Release など self test 未実行時に `NOT RUN` と表示されること。

次に確認すべきこと:

- Debug Standalone を起動し、GUI 上で `Pitch Shifter SelfTest: PASS` または `FAIL` が表示されること。
- FAIL の場合は GUI の worst case と `DBG()` の該当行を照合すること。

## 0.1.14 phase 3L pitch shifter self test

日付: 2026-05-19

対象ビルド:

- Debug Standalone: ユーザー確認待ち
- Debug VST3: ユーザー確認待ち
- Release Standalone: ユーザー確認待ち
- Release VST3: ユーザー確認待ち

実装方針:

- ユーザー指示に従い、高域 ratio 補正などの経験的ハックは行わず、既存 delay-window pitch shifter 単体の固定 ratio 精度を検証する debug self test のみ追加した。
- PitchDetector 改善、choir 音質改善、新 pitch shifter 追加、MIDI voice 仕様変更は行っていない。
- 通常の `processBlock()` では self test を実行しない。

実装済み:

- `SimpleChoirEngine::runPitchShifterSelfTest()` を追加した。
- Debug ビルド時に processor 生成時だけ、PitchDetector self test とは別に pitch shifter self test を実行するようにした。
- self test は内部サイン波を delay buffer に書き込み、固定 ratio の `renderPitchShiftedSample()` に直接通す。
- Character=0 相当、delay offset `0`、Voice Count=1 相当、Glide 無効として実行する。
- ratio smoothing/glide は、`currentPitchRatio` と `targetPitchRatio` を固定 ratio に揃え、`renderPitchShiftedSample()` に `glideCoefficient=1.0f` を渡すことで完全に無効化した。
- 出力信号の周波数は、初期 transient を skip した後の正方向ゼロクロスから測定する。
- Debug output に expected frequency, measured frequency, error cents, +/-10 cents 判定, `pitchWindowSamples`, `minimumDelaySamples`, ratio smoothing/glide disabled を出力する。
- GUI debug 表示を `Build: pitch-shifter-selftest-001` に更新した。
- CMake project version を `0.1.14` に更新した。
- `SPEC.md` に pitch shifter self test 仕様を追記した。

Self test cases:

- input `220 Hz`, ratio `2.0`, expected `440 Hz`
- input `440 Hz`, ratio `2.0`, expected `880 Hz`
- input `440 Hz`, ratio `1.5`, expected `660 Hz`
- input `440 Hz`, ratio `0.5`, expected `220 Hz`
- input `660 Hz`, ratio `0.5`, expected `330 Hz`
- input `880 Hz`, ratio `0.5`, expected `440 Hz`

未確認:

- ユーザー環境での Debug / Release ビルド。
- Debug output に PitchShifterSelfTest の各ケース結果が表示されること。
- 各ケースが pitch shifter 単体で +/-10 cents 以内に収まること。
- `pitchWindowSamples` / `minimumDelaySamples` が debug output に表示されること。

次に確認すべきこと:

- Debug Standalone または Debug VST3 を起動し、Output window の `PitchShifterSelfTest` 行を確認すること。
- measured frequency と error cents を共有して、問題が pitch shifter 本体か、それ以前の pitch tracking / ratio generation かを切り分けること。

## 0.1.13 phase 5A standalone input source

日付: 2026-05-19

対象ビルド:

- Debug Standalone: ユーザー確認待ち
- Debug VST3: ユーザー確認待ち
- Release Standalone: ユーザー確認待ち
- Release VST3: ユーザー確認待ち

実装方針:

- `directions/0518_5.md` に従い、音質系 DSP / pitch detector / MIDI voice 仕様は変更せず、入力チャンネル選択と mono 化処理だけを対象にした。
- Standalone では物理入力の `Input 1`, `Input 2`, `Mix 1+2`, `Auto` を選べるようにした。
- VST3 では DAW ルーティングを尊重し、常に ch0/L を VoxChord の vocal input として扱う。

実装済み:

- APVTS に `inputSource` choice parameter を追加した。選択肢は `Auto`, `Input 1`, `Input 2`, `Mix 1+2`、default は `Auto`。
- GUI event row に最小限の Input Source ComboBox を追加した。
- `copyInputToDryBuffer()` で、Standalone のみ `inputSource` に従って mono input を選択し、dry buffer の L/R 両方へ同じ信号を書き込むようにした。
- `Input 2` は ch1 が存在する場合 ch1、存在しない場合 ch0 fallback とした。
- `Mix 1+2` は ch1 が存在する場合 `0.5 * (ch0 + ch1)`、存在しない場合 ch0 とした。
- `Auto` は block ごとの ch0/ch1 peak を比較し、大きい方を選択する。ch1 が存在しない場合は ch0。
- VST3 では `inputSource` に関係なく ch0/L 固定で処理するようにした。
- input meter は選択後 mono input の level を表示するようにした。
- GUI debug 表示を `Build: input-source-standalone-001` に更新した。
- CMake project version を `0.1.13` に更新した。
- `SPEC.md` に input source 仕様、Standalone/VST3 の分岐、既知制限を追記した。

未確認:

- ユーザー環境での Debug / Release ビルド。
- ASIO Standalone / UR22C / Input 1 / Dry/Wet=0 で音が出ること。
- ASIO Standalone / UR22C / Input 2 / Dry/Wet=0 で音が出ること。
- ASIO Standalone / UR22C / Mix 1+2 / Dry/Wet=0 で音が出ること。
- ASIO Standalone / UR22C / Auto で Input 1 または Input 2 を選べること。
- VST3 で stereo input 時に L/ch0 のみが vocal input として使われること。

次に確認すべきこと:

- Standalone で Input Source ComboBox が表示され、選択できること。
- Dry/Wet=0 でも選択した input source が dry through されること。
- PitchDetector と wet choir も選択した input source に追従すること。
- VST3 では inputSource による物理入力選択を期待せず、DAW 側の routing で入力を選ぶこと。

## 0.1.12 phase 3K hard tune tracking

日付: 2026-05-18

対象ビルド:

- Debug Standalone: ユーザー確認待ち
- Debug VST3: ユーザー確認待ち
- Release Standalone: ユーザー確認待ち
- Release VST3: ユーザー確認待ち

実装方針:

- `directions/0518_4.md` に従い、新しい 2 段 pitch shift は追加せず、既存の 1 段 pitch shift の pitch ratio 計算に使う入力ピッチ追従を改善した。
- GUI 表示用の安定ピッチと、実際の `targetMidiHz / inputPitchHz` に使う補正用ピッチを分離した。
- UI デザイン、MIDI 制御、4 Voice Choir の基本構造は変更していない。

実装済み:

- `PitchState` に `displayStablePitchHz`, `correctionInputPitchHz`, `ratioSmoothingCoefficient` を追加した。
- `stablePitchHz` は後方互換のため残し、実体としては GUI 表示用の `displayStablePitchHz` と同義にした。
- `harmonyPitchHz` は後方互換のため残し、実体としては pitch ratio 計算用の `correctionInputPitchHz` と同義にした。
- pitch ratio 計算を `targetMidiHz / correctionInputPitchHz` に変更した。
- `correctionInputPitchHz` は confidence が高く voiced な `correctedPitchHz` に log-domain で `0.7` の fast attack 追従を行うようにした。
- 無音または低 confidence が `100 ms` を超えた場合、`correctionInputPitchHz` を無効化して、ランダムな pitch ratio が出ないようにした。
- GUI debug 表示を `Build: hard-tune-tracking-001` に更新し、`Disp` と `RatioIn` と `RatioSmooth` を表示するようにした。
- ratio smoothing 係数を `0.10` から `0.35` に変更し、入力ピッチ変化への追従遅れを軽減した。
- `Tune` ノブは UI 上は残したまま、内部 DSP では hard tune 固定として未使用にした。
- CMake project version を `0.1.12` に更新した。

未確認:

- ユーザー環境での Debug / Release ビルド。
- GUI に `Build: hard-tune-tracking-001` が表示されること。
- A4 付近で入力が `435-445 Hz` 程度に揺れても、出力ハーモニーの音程が MIDI 目標に安定すること。
- `Disp` は見た目用に滑らかで、`RatioIn` は入力 pitch へより速く追従すること。
- `Tune` ノブが現段階で音に影響しないこと。

次に確認すべきこと:

- `Raw`, `Corr`, `Disp`, `RatioIn` のうち、実音声でどこが不安定になるか確認すること。
- 無音時または子音時に `RatioIn` が短時間 hold 後に無効化され、wet pitch が暴れないこと。
- MIDI note 変更時の Glide と、入力 pitch tracking が混ざって不自然に遅れないこと。

## 0.1.11 phase 3J pitch range 900 self test

日付: 2026-05-18

対象ビルド:

- Debug Standalone: ユーザー確認待ち
- Debug VST3: ユーザー確認待ち
- Release Standalone: ユーザー確認待ち
- Release VST3: ユーザー確認待ち

実装方針:

- `directions/0518_3.md` に従い、PitchDetector 本体の検出範囲と 600 Hz 超えの octave-down 誤検出切り分けを優先した。
- UI デザイン、MIDI 制御、Voice Choir の基本構造、新規エフェクト追加は行っていない。
- 通常の audio thread 内では self test を実行せず、Debug ビルドの processor 生成時に一度だけ実行する形にした。

実装済み:

- pitch range を `80-900 Hz` に変更した。
- lag 範囲計算を `floor(sampleRate / maxFrequencyHz)` / `ceil(sampleRate / minFrequencyHz)` に変更した。
- YIN の lag 選択を、threshold 到達後の局所最小を優先し、fallback 時は近いスコアなら短い lag 側を優先する形に調整した。
- harmonic correction を内部フラグ `harmonicCorrectionEnabled` で OFF にできるようにした。
- harmonic correction は raw/2, raw/3, raw*2, raw*3 候補を持つが、前回 stable への過剰ロックを避けるため、高 confidence の raw が継続している場合は raw 側へ戻れるようにした。
- correction 候補は 1 frame だけでは採用せず、同じ補正候補が連続した場合のみ採用するようにした。
- Debug self test として、内部サイン波 `100 / 150 / 220 / 261.63 / 329.63 / 440 / 523.25 / 600 / 659.25 / 700 / 800 / 880 Hz` を PitchDetector に直接入力する処理を追加した。
- GUI debug 表示を `Build: pitch-range-900-selftest-001` に更新した。
- CMake project version を `0.1.11` に更新した。

未確認:

- ユーザー環境での Debug / Release ビルド。
- Debug 出力に self test 結果が表示されること。
- harmonic correction OFF の self test で 700 Hz が 350 Hz、800 Hz が 400 Hz、880 Hz が 440 Hz に落ちないこと。
- 実音声で 600 Hz 超えの Raw Pitch が半分に落ちにくくなること。
- harmonic correction ON の通常動作で、高音 Raw Pitch が raw/2 へ過剰補正されないこと。

次に確認すべきこと:

- GUI の `Build: pitch-range-900-selftest-001` が表示されること。
- GUI の Raw / Corrected / Stable / Harmony のどの段階で誤差が出るかを確認すること。
- 連続母音で 700-880 Hz 付近を入力し、Raw Pitch が追従するか確認すること。

## 0.1.10 phase 3I pitch stability correction

日付: 2026-05-18

対象ビルド:

- Debug Standalone: ユーザー確認予定
- Debug VST3: ユーザー確認予定
- Release Standalone: ユーザー確認予定
- Release VST3: ユーザー確認予定

実装方針:

- `directions/0518_2.md` に従い、既存 YIN detector の後段安定化を行った。
- UI デザイン、4 Voice Choir、MIDI 制御、基本パラメータ構造は変更していない。
- raw pitch をハーモニー生成へ直接使わない方針を徹底した。

実装済み:

- `PitchState` に `correctedPitchHz`, `harmonyPitchHz`, `harmonicCorrectionMode` を追加した。
- `rawPitchHz`, `rawPitchHz / 2`, `rawPitchHz / 3`, `rawPitchHz * 2` の候補から、前回 stable pitch に cent 差で最も近い値を選ぶ harmonic correction を追加した。
- pitch range を `70-600 Hz` に変更した。
- `correctedPitchHz` から `stablePitchHz` を作る前に、log2 周波数上の median filter を追加した。
- `maxJumpCents = 350.0f` による外れ値判定を追加した。
- confidence が非常に高く、かつ大ジャンプが連続した場合のみ新しい pitch へ移れるようにした。
- `stablePitchHz` の smoothing を log 周波数上で行うようにした。
- `harmonyPitchHz` を追加し、`stablePitchHz` からさらに `harmonySmoothingAlpha = 0.1f` で平滑化するようにした。
- ハーモニー生成側の pitch ratio は `targetFrequencyHz / harmonyPitchHz` を使うようにした。
- `harmonyPitchHz <= 0.0f` の場合は固定 C3 fallback ではなく、pitch ratio を 1.0 にして無効 pitch から比率計算しないようにした。
- voice ごとの pitch ratio 変化に最低限 `ratioSmoothingAlpha = 0.1f` を適用するようにした。
- GUI debug 表示を `Build: pitch-stability-002` に更新し、Raw / Corrected / Stable / Harmony / Confidence / Voiced / Harmonic Correction を表示するようにした。

ユーザー確認待ち:

- 持続母音で `rawPitchHz` が一瞬 3 倍に飛んでも `correctedPitchHz` または `stablePitchHz` が追従しにくいこと。
- `stablePitchHz` が大きく octave / 3 倍ジャンプしないこと。
- `harmonyPitchHz` が `stablePitchHz` よりさらに滑らかに変化すること。
- pitch ratio が瞬間的に大きく変わりにくいこと。
- 子音、息、無音でハーモニーが暴れにくいこと。
- GUI で Raw / Corrected / Stable / Harmony Pitch の違いを確認できること。
- `Build: pitch-stability-002` が表示され、新しいビルドであることを確認できること。
