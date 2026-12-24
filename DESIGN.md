# Zap FX — DSP & UI Design Notes

## 1. Concept & Signal Flow

Zap FX is an independent, zero-allocation (on audio thread) C++17 DSP engine wrapped in JUCE 8. Every sample passes through the following chain:

```
Stereo Input ──┬──► [TransientDetector] (250 Hz HPF + Fast/Slow Envelope) ──┐
               │                                                             ▼
Host BPM/PPQ ──┼──► [BeatSync Pre-Snare Grid] (optional, beats 2 & 4) ──► Trigger
MIDI Note-On ──┼────────────────────────────────────────────────────────────►│
UI TEST ZAP  ──┘                                                             │
                                                                             ▼
               ┌─── INPUT:  [Dual-Tap Cubic Pitch Shifter] ─► [ZDF Swept SVF]│
               │                                                             │
               ├─── SYNTH:  [Phase-Reset FM Sine Core + Sub + Micro-Click]   │
               │                                                             │
               └─── HYBRID: Blend(INPUT * 0.68, SYNTH * (0.55 + 0.25*ZAP))   │
                                     │
                                     ▼
                    [ZapEnvelopeGate] (5-30 ms attack/decay + gate micro-fade)
                                     │
                                     ▼
                    [Transient Drive] tanh(x * drive) / tanh(drive) * makeup
                                     │
                                     ▼
                    [Equal-Power Dry/Wet Mix] ─► [Output Trim] ─► [Soft Limiter]
```

## 2. Fast Dual-Envelope Transient Detector (`TransientDetector.h`)

- **Pre-emphasis:** 1-pole high-pass filter at `~250 Hz` prevents low-end kick bleed/sub rumble from false-triggering.
- **Level measure:** `max(|hp(mono)|, 0.55 * max(|L|, |R|))` catches both bright claps and punchy mid-heavy snares.
- **Dual followers:**
  - Fast envelope: `0.12 ms` attack, `4.5 ms` release
  - Slow envelope: `18 ms` attack, `65 ms` release
- **Trigger rule:** fires when `fastEnv > absThresh`, `fastEnv / (slowEnv + 0.004) > ratioThresh`, and `fastEnv - slowEnv > deltaThresh`, all continuously scaled by `TRIG SENS`.
- **Refractory cooldown:** `max(10 ms, 0.65 * effectiveLengthMs)` prevents double-trigger machine-gunning while allowing tight 1/32 and 1/16 hits.

## 3. Exponential Downward Pitch Sweep (`PitchSweepProcessor.h`)

Both the live input transformer and the internal synth core share one static evaluator:

```
effDepthSt = sweepDepthSt * (0.20 + 0.80 * zapMacro)
effEndSt   = endPitchSt   * (0.35 + 0.65 * zapMacro)
effSpeedMs = clamp(sweepSpeedMs * (1.15 - 0.50 * zapMacro), 1.0, 30.0)
tauMs      = max(0.35, effSpeedMs / 3.0)
pitchSt(t) = effEndSt + effDepthSt * exp(-t / tauMs)
ratio(t)   = clamp(2^(pitchSt(t) / 12), 0.25, 16.0)
```

Because `tau = effSpeedMs / 3`, the pitch completes ~95% of its drop right at `effSpeedMs`, giving an authentic exponential EDM laser snap.

### Live `INPUT` Mode Transformation (Zero Oscillator Bleed)
- **Dual-Tap Variable-Rate Cubic Pitch Shifter:** power-of-two ring buffer (~250 ms) with two Hann-windowed taps offset by `0.5` phase (`w0 + w1 == 1`) and a compact `14 ms` grain window. Catmull-Rom cubic interpolation keeps steep sweeps smooth and low-aliasing.
- **Zero-Latency Input-Excited Resonant SVF:** Andrew Simper's zero-delay-feedback Cytomic state-variable filter (`260 Hz * 2^(pitchSt/12)`, Q scaled by `zapMacro` and `sweepDepth`) sweeps downward directly on sample 0 from the incoming transient. Even a 1-sample impulse or unpitched white-noise clap becomes a hard-hitting downward laser zap, while silent input produces **exact zero output**.

### Internal `SYNTH` Core
- Phase-reset sine oscillator with default base pitch `165 Hz` (E3), or live MIDI note tracking (`40–1800 Hz`).
- Decaying 2nd-harmonic FM index (`4.5 ms` decay) adds laser bite at the very front of the sweep.
- Subtle stereo phase spread on the upper harmonic during the initial attack keeps the zap wide while preserving a mono-coherent low body.
- Filtered micro-click noise burst (`~0.55 ms` decay) provides crisp pre-snare transient definition.

## 4. 5–30 ms Envelope & Progressive Gate Chopper (`ZapEnvelopeGate.h`)

- **Attack:** quarter-sine rise from `0.50 ms` down to `0.20 ms` (faster as `ZAP` rises) — ultra-fast without harsh step pops.
- **Decay:** exponential `exp(-(2.4 + 2.8 * zapMacro) * u)` across `lengthMs`.
- **Gate cutoff:**
```
tightness  = 0.72 + 0.18 * zapMacro
gateCutMs  = clamp(lengthMs * (1.0 - tightness * gate), 2.0, lengthMs)
```
- **Click-free micro-fade:** `0.50 ms` raised-cosine taper immediately preceding `gateCutMs`, followed by strict `0.0f`.
- **Single source of truth:** `evaluateCurve()` is static and called by both the audio engine and `ZapCurveDisplay`.

## 5. ZAP Macro Scaling Summary

Turning **ZAP** from `0%` to `100%` simultaneously intensifies:
1. Pitch sweep depth (`20% -> 100%` of `SWEEP DEPTH`)
2. Negative end-pitch drop (`35% -> 100%` of `END PITCH`)
3. Sweep snap speed (`1.15x -> 0.65x` of `SWEEP SPEED`, clamped to `1–30 ms`)
4. Envelope attack sharpness (`0.50 ms -> 0.20 ms`) & decay steepness (`k = 2.4 -> 5.2`)
5. Gate tightness multiplier (`0.72 -> 0.90`)
6. Saturation drive (`1.0 -> 3.8`) with normalized makeup gain (`1.0 -> 1.35`)
7. SVF laser resonance (in `INPUT` / `HYBRID`) and FM bite/click (in `SYNTH` / `HYBRID`)

## 6. Tempo Sync & Pre-Snare Grid

When **TEMPO SYNC** is enabled:
- `lengthMs` snaps to the closest musical fraction inside `5–30 ms` among `{1/256, 1/128, 1/64}` (at `128 BPM`: `1/64 = 29.3 ms`, `1/128 = 14.6 ms`).
- While DAW transport is playing, `updateBeatSync()` triggers right before beats 2 and 4 (`ppq = 1.0 - leadBeats` and `3.0 - leadBeats`) so the zap terminates right on the snare impact.

## 7. Thread Safety & Safety Limiting

- Audio thread never allocates, locks, or touches GUI state.
- Parameters are read via cached `std::atomic<float>*` pointers from `APVTS`.
- UI telemetry (`uiPulse`, `uiPlayheadNorm`, `uiTriggerCount`, `uiCurrentBpm`, `uiInputPeak`) uses relaxed atomics polled at 60 Hz.
- Non-finite samples are clamped to `0.0f` and output passes through a transparent soft-knee limiter capping asymptotically at `0.99` (`-0.09 dBFS`).

## 8. Visual Identity

Zap FX uses a distinct high-voltage obsidian/gunmetal chassis (`#0C0E12` / `#1A1F28`) with electric amber (`#FFB020`), high-voltage gold (`#FFD84D`), and hot-white (`#FFF8E8`) accents. The centerpiece **ZAP** macro knob pulses with a shockwave halo synced to the trigger count, paired with a live `ZapCurveDisplay` plotting the exact DSP envelope, downward pitch sweep, gate cutoff bar, and moving playhead.
