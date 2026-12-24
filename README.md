# Deburr

A dynamic resonance suppressor (VST3, C++17, JUCE 9.0.7).

## Build
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

JUCE is downloaded automatically. To use a local copy add `-DJUCE_DIR=/path/to/JUCE`.
The plugin appears in `build/Deburr_artefacts/Release/VST3/Deburr.vst3`.

- Windows: Visual Studio 2022 with the C++ workload. Copy the .vst3 to `C:\Program Files\Common Files\VST3`.
- macOS: Xcode. Copy to `~/Library/Audio/Plug-Ins/VST3`.
- Linux: install the X11, FreeType and Fontconfig development packages. Copy to `~/.vst3`.

## Test
    ctest --test-dir build -C Release

## Layout
- `Source/Engine.h` - signal processing, no framework dependency
- `Source/PluginProcessor.*` - parameters, sidechain, latency, saved state
- `Source/PluginEditor.*` - interface
- `Tests/engine_test.cpp` - engine checks

## Status
Compiled on Linux x86_64. Not yet built on Windows or macOS, and not yet loaded in a DAW.

## Licence note
JUCE has its own licence terms (AGPLv3 or a commercial JUCE licence). Check them before distributing.

## Ready-made builds
Every push builds Windows and macOS versions under the repository's **Actions** tab. Open the latest run and download from **Artifacts**.
The macOS build is not signed or notarised, so macOS may block it.
