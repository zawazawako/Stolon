# Building Stolon

Stolon (internal project name: VoxChord) is a JUCE / C++ / CMake project for Windows x64. It builds a VST3 plugin and a Standalone app.

## Dependencies

Clone these repositories next to the project folder:

```text
C:\dev\VST_Dev\Stolon                # this repository (any folder name works)
C:\dev\VST_Dev\JUCE                  # framework
C:\dev\VST_Dev\melatonin_blur        # blur/shadow module (linked; the current UI draws no shadows)
C:\dev\VST_Dev\melatonin_inspector   # component inspector, Debug builds only (F12)
```

Their licences are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Build

Use Visual Studio 2022 or newer:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
cmake --build build --config Debug
```

Without `-G`, CMake uses the newest Visual Studio installed.

Outputs (in `build/VoxChord_artefacts/<Config>/`):

- `VST3/Stolon.vst3`
- `Standalone/Stolon.exe`

Notes:

- The MSVC runtime is linked statically, so the binaries need no Visual C++ Redistributable.
- Debug builds identify as `Stolon_dbg`, so they can be installed next to a Release build. They also show MIDI and pitch diagnostics in the UI.
- The files under `Source/UI/Theme`, `Source/UI/LookAndFeel`, `Source/UI/Components` and `Source/UI/Assets` are the same in Stolon and Spora. Change both repositories together, then compare them with `.\scripts\check-shared-ui.ps1 -Other <path to the Spora repository>`. The two repositories do not depend on each other at build time.

## Tests

```powershell
ctest --test-dir build -C Release --output-on-failure
```

- `processor-regression` drives the real processor. It covers block sizes, sample rates, MIDI, state, pitch detection and tracking, PSOLA marks and the harmony pitch range.
- `midi-mapping` covers the Standalone MIDI mapping.
- `VoxChordReplay` (not a CTest) replays recorded or synthetic vocals with interference through the processor. It writes output WAVs and per-block traces, and can time CPU use. Run it with `--help` for its options.

## Documents

| File | Contents |
|---|---|
| `README.md` | What users need to install and play Stolon. |
| `SPEC.md` | The current implementation in detail. |
| `TESTLOG.md` | Changes, test results and user checks per version; older entries are in `TESTLOG-archive/`. |
