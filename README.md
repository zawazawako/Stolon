# Stolon

Stolon is a digital choir generator built for live performance. It turns a mono vocal input into electronic harmonies that follow the notes you play over MIDI. It runs on Windows as a Standalone app or a VST3 plugin.

Demo video: https://youtu.be/ppXFUsPrM2E

## Status and requirements

- Public beta, version `0.7.0`.
- Windows 10 or 11, 64-bit.
- An audio interface is recommended for input and output.

## Install

- **Standalone:** extract the ZIP and run `Stolon.exe`. The app is not code-signed, so Windows may show "Windows protected your PC" the first time. Choose **More info**, then **Run anyway**.
- **VST3:** copy the whole `Stolon.vst3` folder to `C:\Program Files\Common Files\VST3`, then rescan plugins in your DAW.

## Getting started

### Standalone

- In **Options -> Audio/MIDI Settings**, choose your audio device and enable your MIDI keyboard.
- Choose the microphone with the `Source` selector.

### VST3

- Insert Stolon as an effect on an audio track, and set the track's input to the microphone's mono input.
  - Stolon listens to the track's left channel only.
  - If the track takes a stereo input pair and the microphone is on the right side, Stolon hears nothing.
- Send MIDI to Stolon from your keyboard or a MIDI track. In most DAWs, you route a MIDI track's output to the plugin.

## Controls

| Control | What it does |
|---|---|
| Mode | Single (1 voice, last-note priority) or Poly (up to 8 harmony voices) |
| Glide | How smoothly the harmony moves between notes: None, Weak or Strong |
| Character / Character Amount | Colour of the harmony voices (Warm, Bright, Vowel, Digital) and how strongly it is applied |
| Spread | Stereo width of the harmony voices |
| Dry/Wet | Balance between your voice and the harmony |
| Input / Output | Input and output level |
| Auto Tune | Replaces your voice with a version snapped to the nearest semitone |
| Mono Out | Sums the output to mono |
| Panic | Stops all harmony voices and stuck notes |
| Source (Standalone only) | Which audio input to use: Auto, Input 1, Input 2 or Mix 1+2 |

Double-click a knob or slider to reset it. Click its number to type a value.

## MIDI mapping (Standalone)

1. Enable the controller in **Options -> Audio/MIDI Settings**.
2. Open **Options -> MIDI Mapping** and select the controller's port.
3. Choose **Absolute** for a normal knob or **Relative** for an endless encoder, press **Learn** beside a control, and turn the knob.
4. **Clear** removes an assignment.

Input Gain, Output, Character Amount, Spread and Dry/Wet can be mapped. In the VST3, use your DAW's MIDI mapping.

## Limitations

- One voice at a time: Stolon expects a single sung line, not chords or instruments.
- Supported vocal range is A1 to A4 (110-880 Hz). Outside it, the harmony may jump an octave or stop.
- Pitch detection may fail when the surrounding sound is loud.
- This is a beta: expect rough edges.

## Tested environments

| OS | Host | Audio interface | Settings |
|---|---|---|---|
| Windows 10 (64-bit) | Ableton Live 12 (VST3) | Steinberg UR22C (ASIO) | 44.1 kHz, 128 samples |
| Windows 11 (64-bit) | Standalone; Tracktion Waveform (VST3) | Steinberg UR22C (ASIO) | 44.1 kHz, 128 samples |

## License

Stolon is released under the GNU Affero General Public License v3.0 and comes with no warranty. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Building from source

See [BUILDING.md](BUILDING.md) in the source repository: https://github.com/zawazawako/Stolon
