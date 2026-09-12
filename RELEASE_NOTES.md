# Stolon 0.6.1 beta

Windows x64 VST3 and Standalone. Public name changed from VoxChord to Stolon in 0.6.0.

- New UI design system: a very pale blue-gray ground, hairline panel borders, a single muted teal accent used only for values and active states, and a small product mark showing one voice separating into four. No shadows, gradients or glow.
- Window is now 960 x 588 (previously 860 x 540). The extra width goes to the Harmony row; the MIDI and Level areas are only as tall as their content. Control grouping is unchanged: Header, Harmony, MIDI, Level.
- Spread and Dry/Wet are drawn at the same size; Character Amount is the only smaller dial.
- Level meters are segmented and the meters and keyboard only redraw when what they show actually changes, so an idle or sustained state costs no repaints.
- MIDI Mapping and the Standalone window chrome share the same palette.
- 0.6.0 carried over: stuck-note recovery for enabled keyboards never selected in MIDI Mapping, global Panic on an observed input loss at the existing one-second device poll, and Standalone MIDI Mapping with five continuous controls, Absolute Pickup and relative two's-complement CC.
- Existing plugin and parameter IDs, preset state and the internal VoxChord settings location remain compatible. Replace the old VST3 installation rather than installing both names together.
- No DSP or audio-latency changes in this release.

## Installation

Standalone: extract the ZIP and run Stolon.exe. In Options -> Audio/MIDI Settings select the audio device and enable the MIDI inputs used by keys and knobs. Open Options -> MIDI Mapping to Learn controls.

VST3: copy the complete Stolon.vst3 folder to C:\Program Files\Common Files\VST3, then rescan in the DAW. Route vocal audio and MIDI notes to the effect. Mapping is handled by the DAW.

## Known limitations and verification

- Experimental monophonic vocal pitch processing; not a finished studio-grade processor.
- High Quality wet harmony has approximately 23.7 ms algorithmic delay; the dry path is not delayed. Reported host latency remains zero.
- Classic and High Quality wet levels differ; rebalance Dry/Wet and Output after changing engines.
- Relative mapping supports the documented two's-complement format only. Match the controller's mode.
- The larger 960 x 588 window has not been checked on a high-DPI DAW host or a small screen.
- The Standalone app opens its audio and MIDI devices before showing its window. With ASIO drivers installed, startup is typically one to two seconds, most of it spent loading the drivers; the VST3 is unaffected.
- Binaries are unsigned. See README.md for usage and LICENSE / THIRD_PARTY_NOTICES.md for licensing.
- Automated regressions and VST3 validation do not replace device-specific testing. USB reconnect, ASIO/DAW coexistence, high-DPI host UI and long-session live use remain hardware acceptance checks.
