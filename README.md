# DEEP SPACE · Long Tail

D.A PRODUCTION algorithmic reverb for mono and stereo. The source includes the approved Long Tail reference, clean panel artwork, independent native control drawing, 50 factory presets and user preset files.

## Build

Requires CMake 3.22+, Git and a native C++17 toolchain. Configure with internet access to fetch JUCE 8.0.8, or set DEEP_SPACE_JUCE_DIR to a local JUCE source checkout. Check JUCE licensing before distribution.

Windows with Visual Studio 2022 and Desktop development with C++:

    cmake -S . -B build -G "Visual Studio 17 2022" -A x64
    cmake --build build --config Release --target DeepSpace_VST3

macOS with Xcode:

    cmake -S . -B build -G Xcode '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64' -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
    cmake --build build --config Release --target DeepSpace_AU

Bundles appear under build/DeepSpace_artefacts/Release/VST3 or AU. To build on GitHub, extract the archive to the repository root including .github/workflows and run Build DEEP SPACE in Actions. The resulting archives preserve the plugin bundle structure.

## Signal and controls

Pre-delay feeds an early tap bank and an eight-line modulated feedback network. Early/Late balances those paths. Damping reduces high-frequency persistence and affects the bass decay curve. Distance reduces early presence relative to the late tail, while Mix sets the blend with the dry path. Freeze smoothly reduces input excitation and keeps the existing late network circulating with a bounded loop. A long frozen tail is possible. Output is paired mono or stereo, no sidechain. The dry path has no additional reported latency.

Preset navigation covers 50 starting points in five categories. Save and load use .deepspace state files. Session state stores all parameters and the selected preset slot. Asterisks indicate modified values. Double-click resets continuous controls.

## Artwork

Artwork/Approved-Reference.png is the original approved design. Assets/long-tail-panel.png holds independently created brushstroke and panel art. Source/Plugin.cpp draws the live controls and labels using JUCE. The fader thumb and printed ticks share one 0–100 mapping. Pivots, values and display panes are documented in Specifications. The upper graphics represent the visual identity, the first two panes illustrate the parameter model, and the other two panes display measured wet output.

Tools/Compose.ps1 assembles offline visual previews from the independent graphic and drawing primitives. The upscaled composites are in QA alongside the actual-size reference comparison. Platform-native UI and sounding results require a native build and DAW validation. The bundled presets are parameter starting points that have yet to be auditioned in a DAW.
