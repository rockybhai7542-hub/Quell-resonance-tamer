# Deburr

A dynamic resonance suppressor (VST3, C++17, JUCE 9.0.7).

## Build
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

JUCE is downloaded automatically. To use a local copy add `-DJUCE_DIR=/path/to/JUCE`.
The plugin appears in `build/Deburr_artefacts/Release/VST3/Deburr.vst3`.

- Windows: Visual Studio 2022 with the C++ workload. Copy the .vst3 to `C:\Program Files\Common Files\VST3`.
- Linux: install the X11, FreeType and Fontconfig development packages. Copy to `~/.vst3`.

## Features
Soft and hard modes, sidechain detection, mid/side or left/right, six focus bands (cut slopes 6 to 48 dB/oct, six shapes), band listen, delta, mix, trim, auto gain, A/B, undo, factory presets and your own presets (saved in `Documents/Deburr Presets`).

## Test
    ctest --test-dir build -C Release

## Layout
- `Source/Engine.h` - signal processing, no framework dependency
- `Source/PluginProcessor.*` - parameters, sidechain, latency, saved state
- `Source/PluginEditor.*` - interface
- `Tests/engine_test.cpp` - engine checks

## Status
Built and checked automatically on Windows and Linux, including pluginval. Not yet tried by ear in a DAW.

## Licence note
JUCE has its own licence terms (AGPLv3 or a commercial JUCE licence). Check them before distributing.

## Ready-made builds
Every push builds Windows and Linux versions under the repository's **Actions** tab. Open the latest run and download from **Artifacts**.
