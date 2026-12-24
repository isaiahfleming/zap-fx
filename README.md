# Zap FX — Pre-Snare Transient Zap Plugin (VST3 & Standalone)

**Zap FX** is a standalone and VST3 JUCE 8 audio plugin designed for electronic dance music (EDM) production. It generates and transforms audio into a hard-hitting, ultra-short (5–30 ms) downward-pitching **"zap"** transient built to hit right before a snare.

---

## Features & Controls

| Control | Range | Purpose |
|---|---|---|
| **ZAP** (Center Macro) | `0–100%` | Centerpiece macro scaling sweep depth, sweep snap speed, saturation/punch, envelope tightness, and gate bite together. |
| **LENGTH** | `5.0–30.0 ms` | Ultra-short transient envelope length with sub-millisecond attack (`0.20–0.50 ms`) and fast exponential decay. |
| **SWEEP DEPTH** | `0–48 st` | Downward pitch-drop depth from a high starting pitch down toward the target/end pitch. |
| **SWEEP SPEED** | `1.0–30.0 ms` | Exponential pitch-envelope fall speed for razor-sharp laser character. |
| **END PITCH** | `-24 to 0 st` | Optional sub-drop offset below the original/base pitch. |
| **GATE** | `0–100%` | Progressively truncates the tail with a click-free `0.5 ms` raised-cosine micro-fade. |
| **DRY / WET** | `0–100%` | Equal-power dry/wet mix (`0%` = exact dry bypass). |
| **MODE** | `INPUT` / `HYBRID` / `SYNTH` | `INPUT` transforms external audio only (zero oscillator bleed); `SYNTH` generates the internal EDM zap core; `HYBRID` blends both. |
| **TEMPO SYNC** | `OFF / ON` | Locks envelope/gate windowing to musical subdivisions (`1/64`, `1/128`, `1/256`) inside `5–30 ms`, and enables DAW pre-snare triggering right before beats 2 and 4 when transport is playing (`128 BPM` standalone fallback). |
| **TRIG SENS** | `0–100%` | Sensitivity of the dual-envelope external audio transient detector. |
| **OUTPUT** | `-12 to +6 dB` | Output trim feeding a soft-knee safety limiter (`-0.09 dBFS` ceiling). |
| **TEST ZAP** | Button | Auditions a full-strength zap hit directly from the UI. |

---

## Project Structure

```
zap-fx-vst/
├── CMakeLists.txt
├── README.md
├── DESIGN.md
├── Source/
│   ├── PluginProcessor.h / .cpp
│   ├── PluginEditor.h / .cpp
│   ├── DSP/
│   │   ├── TransientDetector.h
│   │   ├── PitchSweepProcessor.h
│   │   ├── ZapEnvelopeGate.h
│   │   └── ZapDSPChain.h
│   └── UI/
│       ├── ZapLookAndFeel.h / .cpp
│       └── ZapCurveDisplay.h
└── Tests/
    └── ZapDspSmokeTest.cpp
```

---

## Building from Source (CMake)

### Requirements
- CMake `3.22+`
- C++17 compiler (Clang, GCC 11+, or MSVC 2022)
- JUCE `8.0.15` (automatically fetched via `FetchContent` if `-DJUCE_DIR=...` is not supplied)
- **Linux additional system packages** (Debian/Ubuntu):
```bash
sudo apt-get install -y libasound2-dev libfreetype6-dev libfontconfig1-dev \
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev \
    libxext-dev libgl1-mesa-dev libgtk-3-dev pkg-config ninja-build
```

### Linux (Ninja, local or fetched JUCE)
```bash
cmake -B /tmp/zap-fx-build -S /workspace/zap-fx-vst -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DJUCE_DIR=/path/to/JUCE   # optional; omit to auto-fetch JUCE 8.0.15
cmake --build /tmp/zap-fx-build --target ZapDspSmokeTest ZapFX_VST3 ZapFX_Standalone
```

Run the headless DSP smoke test:
```bash
/tmp/zap-fx-build/ZapDspSmokeTest
```

Built artifacts appear at:
- VST3 bundle: `/tmp/zap-fx-build/ZapFX_artefacts/Release/VST3/Zap FX.vst3`
- Standalone binary: `/tmp/zap-fx-build/ZapFX_artefacts/Release/Standalone/Zap FX`

To install the VST3 on Linux:
```bash
mkdir -p ~/.vst3
cp -r "/tmp/zap-fx-build/ZapFX_artefacts/Release/VST3/Zap FX.vst3" ~/.vst3/
```

### macOS (Universal / Apple Silicon)
```bash
cmake -B build -S . -G Xcode \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release --target ZapFX_VST3 ZapFX_Standalone
```
Copy `Zap FX.vst3` to `~/Library/Audio/Plug-Ins/VST3/`.

### Windows (Visual Studio 2022)
```powershell
cmake -B build -S . -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target ZapFX_VST3 ZapFX_Standalone ZapDspSmokeTest
```
Copy `Zap FX.vst3` to `C:\Program Files\Common Files\VST3\`.

### Tests Only (no JUCE required)
```bash
cmake -B build-test -S . -DZAPFX_BUILD_PLUGIN=OFF -DZAPFX_BUILD_TESTS=ON
cmake --build build-test --target ZapDspSmokeTest
./build-test/ZapDspSmokeTest
```

---

## Using Zap FX in a DAW

1. **Insert on a Snare / Clap / Percussion Bus** (`INPUT` or `HYBRID` mode): every incoming hit is caught by the sub-ms transient detector and turned into a tight pre-snare zap.
2. **Pre-Snare Synth Layer** (`SYNTH` mode): trigger with MIDI notes (tracks note pitch) or enable **TEMPO SYNC** to fire automatically right before beats 2 and 4.
3. **Standalone Mode**: click **TEST ZAP** or send MIDI to audition sweeps, adjust `LENGTH`, `GATE`, `SWEEP DEPTH`, and `SWEEP SPEED` while watching the live envelope + pitch curve visualizer.
