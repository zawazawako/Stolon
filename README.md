# Stolon

Stolon is a Windows VST3 / Standalone digital choir plugin for live vocal performance.

It takes a monophonic vocal input, listens to incoming MIDI notes, and generates playable harmony voices in real time. The goal is not to be a full vocal production suite, but a lightweight instrument-like effect that can be performed from a MIDI keyboard.

Current version: `0.6.10` beta.

## What It Does

- Converts a single vocal input into MIDI-controlled harmony voices.
- Runs as both VST3 and Standalone.
- Provides up to 8 harmony voice slots, selected with the `Voices` dropdown.
- Two selectable harmony engines: **High Quality** (TD-PSOLA, default) and Classic (windowed shifter).
- Optional `Auto Tune` lead that snaps the dry vocal to the nearest chromatic note.
- Offers live controls for Glide, Character, Spread, Dry/Wet, Input Gain, Output, Mono Out, and Panic.
- Shows MIDI note status and input/output levels on one screen.
- Keeps processing low-latency and lightweight for live use.

## Current Status

`0.6.10` is a beta. The plugin is usable for testing and performance experiments, but pitch detection and pitch shifting are still lightweight/experimental and should not be treated as finished studio-grade processing.

Known practical notes:

- Monophonic vocal input is assumed. Polyphonic audio input is not supported.
- VST3: choose the vocal input in your DAW. The VST3 editor has no `Input` selector, and Stolon always reads the left channel of the track signal. Set the track's input to the mono input your microphone is plugged into (in Ableton Live: `Ext. In`, then `1` or `2`). Live copies a mono input to both left and right, so this works whichever physical input the microphone uses. If the track input is a stereo pair (`1/2`) and the microphone is on input 2 (the right side), Stolon reads only the left side and will not hear the voice.
- Standalone: the `Input` selector chooses Auto, Input 1, Input 2, or Mix 1+2.
- The two engines do not match in wet level: Classic sits roughly 7 dB below High Quality. This is expected — rebalance with `Dry/Wet` and `Output` when switching.
- The `Retune` parameter (Lead Tune snap speed) has no on-screen knob by design. It defaults to instant hard-tune and is reachable through host automation.

## Basic Use

1. Insert Stolon as an audio effect on a vocal track, or launch the Standalone app.
2. Route a monophonic vocal signal into the plugin.
3. Send MIDI notes to Stolon from a MIDI keyboard or MIDI track.
4. Raise `Dry/Wet` to hear the generated choir voices.
5. Adjust `Voices`, `Glide`, `Character`, `Spread`, `Input Gain`, and `Output` for the performance.
6. Use `PANIC` if MIDI notes become stuck or the harmony state needs to be reset.

## Main Controls

- `Voices`: Number of active harmony voices (1-8).
- `Glide`: Pitch glide between MIDI notes: `None`, `Weak`, or `Strong`.
- `Character Type`: Selects the harmony voice colour: Warm, Bright, Vowel, or Digital.
- `Character Amount`: Controls how strongly the selected Character is applied.
- `Spread`: Sets stereo width for multiple harmony voices.
- `Dry/Wet`: Mixes the dry (or tuned lead) signal with the harmony output.
- `Input Gain`: Adjusts input level before detection and harmony generation.
- `Output`: Adjusts final output level.
- `Auto Tune`: Replaces the dry side with a chromatically tuned lead.
- `High Quality`: Selects the PSOLA harmony engine (on by default). Turn it off for the lighter Classic shifter.
- `Mono Out`: Sums final stereo output to mono.
- `PANIC`: Clears active MIDI voices, stuck notes, and clip indicators.

Knobs and the header sliders return to their default on double-click. Clicking a level meter clears its clip indicator.

## Standalone MIDI Mapping

1. In **Options -> Audio/MIDI Settings**, check every input you want to use under **Active MIDI Inputs**.
2. Open **Options -> MIDI Mapping** and select the port whose assignments you want to edit or Learn. This selection never changes the input checkboxes.
3. Choose **Absolute** for a positional knob or **Relative** for an incremental encoder, then press **Learn** beside the target.
4. Turn the controller knob. If the same channel/CC on this port is already assigned, confirm replacement.
5. Absolute knobs must cross the current value to pick it up. Relative encoders change the current value immediately. **Clear** removes an assignment.

Only Input Gain, Output, Character Amount, Spread and Dry/Wet support mapping. Both modes use 7-bit CC;
Glide, switches, choices and Panic have no custom assignment. Learning a CC does
not change the sound. Mouse edits and preset loads re-arm absolute Pickup and reset the relative starting value.

For the tested APC, select **MIDIIN2(APC Key 25)** for knobs and **Relative** on each mapped row. The keybed uses a separate input; retain its
selection in Audio/MIDI Settings. Existing assignments can change mode without
re-learning. Hover over a mode selector for guidance. Choose the mode configured
on your controller; a mismatch may cause incorrect operation. Relative mode interprets 1/2/3 as +1/+2/+3 and 127/126/125 as -1/-2/-3,
at 1/127 of the parameter range per step. Mode is explicit, not guessed from
extreme CC values or a device name. Other relative formats are unsupported.

All enabled inputs keep their saved mappings active, regardless of the displayed
port or whether the mapping window is open. Different ports may map the same
channel/CC to the same parameter. Relative motion is accumulated into one shared
value. When another controller changes a value, absolute knobs wait for Pickup
again; their old positions cannot overwrite the new value immediately.

Notes from enabled MIDI keyboards still play harmony voices, including notes
from the mapping controller. Existing Audio/MIDI Settings remain available.
CC120/121/123 retain their performance reset behaviour; mapping uses CC0-119.
VST3 uses the DAW's MIDI mapping and has no custom mapping screen.

Assignments are saved per controller in `%APPDATA%\VoxChord\midi-mapping.xml`,
separately from sound presets. The internal VoxChord settings directory is retained for compatibility. A missing/busy device leaves audio running and
retains assignments. Reconnect and re-enable it in **Audio/MIDI Settings**; Mapping
Refresh only updates the displayed availability and never opens a device. Saving errors appear in
the mapping window; current-session controls remain usable.

## Meters And MIDI Display

- The Level area shows segmented input and stereo output meters, with a peak-hold marker and a latching clip indicator that replaces the dB readout with `CLIP`.
- The MIDI area shows active MIDI notes and a display-only mini keyboard (labelled C1 to C5).
- Debug builds additionally show MIDI delivery counters and pitch diagnostics; Release builds show neither.

## Latency

- The dry path is never delayed.
- With `High Quality` enabled, the wet harmony voices are delayed by a constant ~23.7 ms at 44.1 kHz. Classic adds only its own window delay (~9-23 ms depending on input pitch).
- The tuned lead always uses the low-latency windowed shifter, regardless of the engine setting.
- No latency is reported to the host: this is a live-first design, and the wet choir layer does not need phase alignment with the dry signal.

## Dependencies

Stolon expects these repositories as siblings of the project folder:

```text
C:\dev\VST_Dev\VoxChord
C:\dev\VST_Dev\JUCE                  # framework
C:\dev\VST_Dev\melatonin_blur        # shadow/blur module, still linked; the current UI draws no shadows
C:\dev\VST_Dev\melatonin_inspector   # component inspector (Debug builds only)
```

Clone them into the parent directory before building. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for their licences.

## Build Notes

Stolon uses JUCE and CMake. Configure and build with Visual Studio on Windows:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Debug
cmake --build build --config Release
```

Any Visual Studio 2022 or newer generator works; omitting `-G` uses the newest one installed. 0.6.1 was built with Visual Studio 2026.

The CMake project builds both VST3 and Standalone targets.

Debug VST3 builds identify as `Stolon_dbg`, while Release builds identify as `Stolon`. `melatonin_inspector` is linked into Debug builds only and is toggled with `F12`.

## Documentation Split

- `README.md`: User-facing overview, basic operation, and build notes.
- `SPEC.md`: Current implementation details for developers.
- `TESTLOG.md`: Version-by-version changes, test results, and user verification history (older entries are in `TESTLOG-archive/`).

## Limitations

- Pitch detection is still experimental for real vocal material.
- Supported vocal range: A1 (110 Hz) to A4 (880 Hz), using the note names of the plugin keyboard and Ableton Live (middle C = C3). Below A1, a very low sustained note (around G1) can occasionally be detected an octave too high, which drops the harmony an octave for a moment. Above A4 the voice is not detected and the harmony is silent.
- The pitch shifter is designed for low latency, not offline/studio-grade transparency.
- Retune-to-a-new-note is floored at roughly 27 ms by the pitch detector's own analysis latency.
- No internal reverb, delay, preset browser, chord detection, scale engine, or AI voice conversion is implemented.
- Standalone uses JUCE audio/device settings persistence and a separate MIDI mapping file. Hardware sharing and hotplug behaviour still require real-device verification.
- The Standalone app opens its audio and MIDI devices before showing its window, so startup takes roughly as long as the audio driver needs. With ASIO drivers installed this is typically one to two seconds, most of it spent loading the drivers themselves; the window appears once the device is ready.

## Licence

Stolon is released under the GNU Affero General Public License v3.0. See [LICENSE](LICENSE), and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for third-party components.

## Demo

Preview demo video: https://youtu.be/ppXFUsPrM2E

## Updating from VoxChord

Stolon retains the existing plugin IDs, parameter IDs and internal settings directory. Replace the previous VoxChord VST3 installation instead of installing both versions together; hosts may treat them as the same plugin. Back up existing projects before replacing a beta build.

Standalone checks all active MIDI inputs once per second. An observed disconnect or disabled input clears all held notes, including notes from other keyboards; their inputs remain enabled. Reconnect/re-enable the input and play the notes again. The PANIC button remains available immediately.
