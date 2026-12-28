# Building

Needs CMake 3.22 and a C++20 compiler: Xcode 15 or later on macOS, Visual Studio 2022 on Windows, GCC 13 on Linux. JUCE 8.0.15 is downloaded for you.

    cmake -S . -B build
    cmake --build build --config Release --target NamKnobProX_All
    cmake --build build --config Release --target NkTests

Mac builds are universal (arm64 + x86_64). Then `BuildScripts/package-mac.sh` makes the DMG and `Installers/windows.iss` (Inno Setup 6) makes the Windows installer. GitHub Actions does all of this on every push to main and puts the files on the Releases page.

`NkTests --shots DIR` renders the interface to PNG files.

## Signing
Add these repository secrets to sign and notarise the Mac build: MACOS_CERTIFICATE_P12 (base64), MACOS_CERTIFICATE_PASSWORD, MACOS_SIGN_APP, MACOS_SIGN_INSTALLER, APPLE_ID, APPLE_APP_PASSWORD, APPLE_TEAM_ID.

## Layout
| Folder | Holds |
|---|---|
| Source/NAMEngine | Model loading, analysis, alignment, morphing, parametric controls |
| Source/DSP | Cab, tone, leveler, EQ, delay, pedals, Gravewake, tuner |
| Source/Plugin | Parameters, signal chain, presets |
| Source/GUI | Interface |
| Tests | Automated tests and reference data |
| third_party | NAM engine, resampler, Eigen, with licences |

## Compatibility
- macOS 10.15 is the oldest that the engine's C++ filesystem code runs on. A 2015 Mac can run it.
- The engine is built for AVX2 + FMA on Intel. The plugin checks for them and shows a message on older processors.
- No AAX (Pro Tools) build: that needs Avid's own SDK and signing.
