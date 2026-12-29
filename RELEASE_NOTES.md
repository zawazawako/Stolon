# Unreleased

Changed:

- New user interface, shared with Spora: a light, quiet window with larger text
  and thinner lines. The sound, the parameters and saved projects are unchanged.
- Mode (Single / Poly), Glide and Character are chosen with one click instead
  of from a menu. Single mode limits harmony to one voice with last-note
  priority; Poly mode allows up to 8 voices (default). The `voiceCount`
  parameter ID and range (1-8) stay compatible with saved projects.
- The meters have a dB scale.
- `Tab` moves between the controls, and the arrow keys move within a row of
  cells.
- The Standalone's dialogs and title bar match the plug-in window.

# Stolon 0.7.0 beta

First public beta of Stolon: a live choir effect that turns one sung line into harmony voices played from a MIDI keyboard.

- Formats: VST3 plugin and Standalone app for Windows 10 / 11 (64-bit).
- Installation and use: see `README.md`.
- The binaries are not code-signed; Windows may ask for confirmation the first time the Standalone app runs.

Known limitations:

- A single sung line only, with a vocal range of A1 to A4 (110-880 Hz).
- Pitch detection may fail when the surrounding sound is loud.
