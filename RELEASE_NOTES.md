# Stolon 0.6.0 beta

Windows x64 VST3 and Standalone. Public name changed from VoxChord to Stolon.

- Fixed stuck-note recovery for enabled keyboards that have never been selected in MIDI Mapping.
- An observed input loss requests global Panic at the existing one-second device poll. Other inputs remain enabled; play held notes again after recovery.
- Includes Standalone MIDI Mapping: five continuous controls, Absolute Pickup and relative two's-complement CC, multiple active controllers and separate user settings.
- Existing plugin and parameter IDs, preset state and internal VoxChord settings location remain compatible. Replace the old VST3 installation rather than installing both names together.
- Mid-grey UI with reduced brightness, based on the distribution site, sky-blue value accents and clear outlines. Control positions and sizes are unchanged; MIDI Mapping shares the same palette.
- No DSP or audio-latency changes in this release.

## Installation

Standalone: extract the ZIP and run Stolon.exe. In Options -> Audio/MIDI Settings select the audio device and enable the MIDI inputs used by keys and knobs. Open Options -> MIDI Mapping to Learn controls.

VST3: copy the complete Stolon.vst3 folder to C:\Program Files\Common Files\VST3, then rescan in the DAW. Route vocal audio and MIDI notes to the effect. Mapping is handled by the DAW.

## Known limitations and verification

- Experimental monophonic vocal pitch processing; not a finished studio-grade processor.
- High Quality wet harmony has approximately 23.7 ms algorithmic delay; the dry path is not delayed. Reported host latency remains zero.
- Classic and High Quality wet levels differ; rebalance Dry/Wet and Output after changing engines.
- Relative mapping supports the documented two's-complement format only. Match the controller's mode.
- Binaries are unsigned. See README.md for usage and LICENSE / THIRD_PARTY_NOTICES.md for licensing.
- Automated regressions and VST3 validation do not replace device-specific testing. USB reconnect, ASIO/DAW coexistence, high-DPI host UI and long-session live use remain hardware acceptance checks.
