# Stolon 0.8.0 beta

Stolon is a live choir effect that turns one sung line into harmony voices
played from a MIDI keyboard. VST3 plug-in and Standalone app for Windows.

Please report problems through the feedback form on the download page.

## Highlights

- Redesigned user interface.
- Mode replaces Voices. In Single mode, one harmony voice follows the last
  key you pressed. Poly mode plays up to 8 harmony voices.
- Pitch detection copes better with voices whose fundamental is weak, such
  as singing off-axis or away from the mic. The harmony is less likely to
  jump to a higher note.
- The harmony is less likely to cut out mid-note when there is background
  noise.

## Other changes

- Auto Tune is less likely to bounce between two notes when your pitch is
  near the boundary between them.
- Panic now resets the whole plug-in. Before, it only released held notes.
- Fixed an issue where the first note sung after start-up or Panic could
  drop out.

## Compatibility

- Parameter IDs are unchanged, and projects saved in 0.7.0 open as before.
  A Voices setting of 1 opens in Single mode; 2 to 8 opens in Poly mode but
  keeps its saved voice limit until you click Poly.

## Known issues

- Stolon is designed for a single vocal line from A1 to A4 (110-880 Hz).
  Outside this range, the harmony may jump an octave or stop.
- Loud background sound can still interfere with pitch detection.
- On a fast pitch slide (about an octave in 0.3 seconds), you may briefly
  hear the dry vocal in place of the harmony.
- If a bass line or another voice follows your melody an octave or more
  below, the harmony can get stuck on that lower note for up to roughly
  half a second.
- The binaries are not code-signed. Windows may show a warning the first
  time you run the Standalone app.

See README.md for installation and controls.

# Stolon 0.7.0 beta

First public beta of Stolon: a live choir effect that turns one sung line into harmony voices played from a MIDI keyboard.

- Formats: VST3 plugin and Standalone app for Windows 10 / 11 (64-bit).
- Installation and use: see `README.md`.
- The binaries are not code-signed; Windows may ask for confirmation the first time the Standalone app runs.

Known limitations:

- A single sung line only, with a vocal range of A1 to A4 (110-880 Hz).
- Pitch detection may fail when the surrounding sound is loud.
