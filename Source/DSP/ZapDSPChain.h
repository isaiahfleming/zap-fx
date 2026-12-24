#pragma once

#include "PitchSweepProcessor.h"
#include "TransientDetector.h"
#include "ZapEnvelopeGate.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace zapfx
{

enum class ZapMode : int
{
    Input  = 0,
    Hybrid = 1,
    Synth  = 2
};

struct ZapParams
{
    float zapMacro     = 0.75f;  // 0..1
    float lengthMs     = 18.0f;  // 5..30 ms
    float sweepDepthSt = 30.0f;  // 0..48 semitones
    float sweepSpeedMs = 8.0f;   // 1..30 ms
    float gate         = 0.35f;  // 0..1
    float dryWet       = 1.0f;   // 0..1
    float endPitchSt   = -4.0f;  // -24..0 semitones
    float sensitivity  = 0.55f;  // 0..1
    float outputDb     = 0.0f;   // -12..+6 dB
    ZapMode mode       = ZapMode::Hybrid;
    bool tempoSync     = false;
};

struct HostSyncInfo
{
    bool valid      = false;
    bool isPlaying  = false;
    double bpm      = 128.0;
    double ppqPos   = 0.0;
};

/**
 * Complete Zap FX DSP processing chain (framework-agnostic, zero-allocation
 * during processSample). Used identically by the JUCE plugin and headless test.
 */
class ZapDSPChain
{
public:
    static constexpr float kPi = 3.14159265358979323846f;

    void prepare (double sampleRate)
    {
        sr = std::max (8000.0, sampleRate);
        detector.prepare (sr);
        pitch.prepare (sr);
        envGate.prepare (sr);

        // ~8 ms smoothing on macro/mix to prevent zipper clicks
        smoothCoeff = std::exp (-1.0f / static_cast<float> (sr * 0.008));

        reset();
    }

    void reset()
    {
        detector.reset();
        pitch.reset();
        envGate.reset();

        smoothZap = 0.75f;
        smoothDryWet = 1.0f;
        smoothOutGain = 1.0f;
        prevLeadBeatIndex = -1;
        lastTriggerStrength = 0.0f;
        uiPulseVal = 0.0f;
        uiInputPeakVal = 0.0f;
        uiPulse.store (0.0f, std::memory_order_relaxed);
        uiInputPeak.store (0.0f, std::memory_order_relaxed);
        uiPlayheadNorm.store (-1.0f, std::memory_order_relaxed);
    }

    /** Snaps smoothed parameters immediately (useful after preset load or test setup). */
    void snapParameters (const ZapParams& p) noexcept
    {
        smoothZap = std::clamp (p.zapMacro, 0.0f, 1.0f);
        smoothDryWet = std::clamp (p.dryWet, 0.0f, 1.0f);
        smoothOutGain = std::pow (10.0f, std::clamp (p.outputDb, -12.0f, 6.0f) / 20.0f);
    }

    /** Computes effective length in ms (locks to musical subdivision inside 5-30 ms when tempoSync is on). */
    static float computeEffectiveLengthMs (float lengthMs, bool tempoSync, double bpm) noexcept
    {
        const float clamped = std::clamp (lengthMs, 5.0f, 30.0f);
        if (! tempoSync)
            return clamped;

        const double safeBpm = std::clamp (bpm, 40.0, 260.0);
        const float sixtyFourthMs   = static_cast<float> (60000.0 / safeBpm / 16.0);
        const float oneTwentyEighth = sixtyFourthMs * 0.5f;
        const float twoFiftySixth   = sixtyFourthMs * 0.25f;

        const float candidates[3] = {
            std::clamp (twoFiftySixth, 5.0f, 30.0f),
            std::clamp (oneTwentyEighth, 5.0f, 30.0f),
            std::clamp (sixtyFourthMs, 5.0f, 30.0f)
        };

        float best = candidates[0];
        float bestDist = std::abs (clamped - best);
        for (int i = 1; i < 3; ++i)
        {
            const float d = std::abs (clamped - candidates[i]);
            if (d < bestDist)
            {
                bestDist = d;
                best = candidates[i];
            }
        }
        return best;
    }

    /** Trigger a zap immediately (from MIDI note-on, UI Test Zap, or beat grid). */
    void triggerZap (float strength = 1.0f, float midiNoteFreqHz = -1.0f) noexcept
    {
        pitch.trigger (midiNoteFreqHz);
        envGate.trigger (strength);
        lastTriggerStrength = std::clamp (strength, 0.2f, 1.0f);
        uiPulseVal = std::max (uiPulseVal, lastTriggerStrength);
        uiPulse.store (uiPulseVal, std::memory_order_relaxed);
        uiTriggerCount.fetch_add (1, std::memory_order_relaxed);
    }

    /**
     * Checks host beat grid for optional pre-snare triggering (fires right before
     * beats 2 and 4 in a 4/4 bar when tempoSync && host isPlaying).
     */
    void updateBeatSync (const ZapParams& p, const HostSyncInfo& host, int blockSamples) noexcept
    {
        const double bpm = (host.valid && host.bpm >= 40.0) ? host.bpm : 128.0;
        uiCurrentBpm.store (static_cast<float> (bpm), std::memory_order_relaxed);

        if (! p.tempoSync || ! host.valid || ! host.isPlaying)
        {
            prevLeadBeatIndex = -1;
            return;
        }

        const float effLenMs = computeEffectiveLengthMs (p.lengthMs, true, bpm);
        const double leadBeats = (effLenMs * 0.001) * (bpm / 60.0);
        const double blockBeats = (static_cast<double> (blockSamples) / sr) * (bpm / 60.0);

        const double barPosStart = std::fmod (std::max (0.0, host.ppqPos), 4.0);
        const double barPosEnd   = barPosStart + blockBeats;

        // Pre-snare hit points: just before beat 2 (ppq 1.0) and beat 4 (ppq 3.0)
        const double targets[2] = { 1.0 - leadBeats, 3.0 - leadBeats };

        for (int i = 0; i < 2; ++i)
        {
            double t = targets[i];
            if (t < 0.0) t += 4.0;

            const bool crossed = (barPosStart <= t && t < barPosEnd)
                              || (barPosEnd > 4.0 && (t < std::fmod (barPosEnd, 4.0)));

            const int hitKey = static_cast<int> (std::floor (host.ppqPos / 4.0)) * 2 + i;
            if (crossed && hitKey != prevLeadBeatIndex)
            {
                prevLeadBeatIndex = hitKey;
                triggerZap (0.95f, -1.0f);
            }
        }
    }

    /** Process one stereo sample pair. */
    void processSample (float inL, float inR,
                        float& outL, float& outR,
                        const ZapParams& p,
                        double currentBpm = 128.0) noexcept
    {
        if (! std::isfinite (inL)) inL = 0.0f;
        if (! std::isfinite (inR)) inR = 0.0f;

        const float targetOutGain = std::pow (10.0f, std::clamp (p.outputDb, -12.0f, 6.0f) / 20.0f);
        smoothZap     = smoothCoeff * smoothZap     + (1.0f - smoothCoeff) * std::clamp (p.zapMacro, 0.0f, 1.0f);
        smoothDryWet  = smoothCoeff * smoothDryWet  + (1.0f - smoothCoeff) * std::clamp (p.dryWet, 0.0f, 1.0f);
        smoothOutGain = smoothCoeff * smoothOutGain + (1.0f - smoothCoeff) * targetOutGain;

        const float effLengthMs = computeEffectiveLengthMs (p.lengthMs, p.tempoSync, currentBpm);

        // Input peak meter
        const float inPeak = std::max (std::abs (inL), std::abs (inR));
        uiInputPeakVal = std::max (inPeak, uiInputPeakVal * 0.9992f);
        uiInputPeak.store (uiInputPeakVal, std::memory_order_relaxed);

        // Fast dual-envelope transient detection on external input
        const float refractMs = std::max (20.0f, effLengthMs * 1.05f);
        const TransientEvent ev = detector.process (inL, inR, p.sensitivity, refractMs);
        if (ev.triggered)
            triggerZap (ev.strength, -1.0f);

        // Advance pitch sweep clock and ultra-short envelope/gate
        pitch.advance();
        const float envVal = envGate.processSample (effLengthMs, p.gate, smoothZap);

        float procL = 0.0f;
        float procR = 0.0f;

        if (p.mode == ZapMode::Input)
        {
            pitch.processInput (inL, inR, procL, procR,
                                p.sweepDepthSt, p.sweepSpeedMs, p.endPitchSt, smoothZap);
        }
        else if (p.mode == ZapMode::Synth)
        {
            pitch.processSynth (procL, procR,
                                p.sweepDepthSt, p.sweepSpeedMs, p.endPitchSt, smoothZap);
        }
        else // Hybrid
        {
            float inpL = 0.0f, inpR = 0.0f;
            float synL = 0.0f, synR = 0.0f;
            pitch.processInput (inL, inR, inpL, inpR,
                                p.sweepDepthSt, p.sweepSpeedMs, p.endPitchSt, smoothZap);
            pitch.processSynth (synL, synR,
                                p.sweepDepthSt, p.sweepSpeedMs, p.endPitchSt, smoothZap);

            const float synBlend = 0.55f + 0.25f * smoothZap;
            procL = inpL * 0.68f + synL * synBlend;
            procR = inpR * 0.68f + synR * synBlend;
        }

        // Apply 5-30 ms transient envelope + gate tail chopper
        float wetL = procL * envVal;
        float wetR = procR * envVal;

        // Transient punch & soft saturation scaled by ZAP macro
        const float drive = 1.0f + 2.8f * smoothZap;
        const float norm = 1.0f / std::tanh (drive);
        const float makeup = 1.0f + 0.35f * smoothZap;

        wetL = std::tanh (wetL * drive) * norm * makeup;
        wetR = std::tanh (wetR * drive) * norm * makeup;

        // Equal-power dry/wet mix
        const float dryGain = std::cos (smoothDryWet * 0.5f * kPi);
        const float wetGain = std::sin (smoothDryWet * 0.5f * kPi);

        float mixL = (inL * dryGain + wetL * wetGain) * smoothOutGain;
        float mixR = (inR * dryGain + wetR * wetGain) * smoothOutGain;

        outL = softLimit (mixL);
        outR = softLimit (mixR);

        // Smooth visual decay
        uiPulseVal *= 0.99975f;
        uiPulse.store (uiPulseVal, std::memory_order_relaxed);
        uiPlayheadNorm.store (envGate.getPlayheadNorm (effLengthMs), std::memory_order_relaxed);
    }

    // Lock-free telemetry accessors for UI timer
    float getUiPulse() const noexcept            { return uiPulse.load (std::memory_order_relaxed); }
    float getUiInputPeak() const noexcept        { return uiInputPeak.load (std::memory_order_relaxed); }
    float getUiPlayheadNorm() const noexcept     { return uiPlayheadNorm.load (std::memory_order_relaxed); }
    float getUiCurrentBpm() const noexcept       { return uiCurrentBpm.load (std::memory_order_relaxed); }
    uint32_t getUiTriggerCount() const noexcept  { return uiTriggerCount.load (std::memory_order_relaxed); }

    bool isEnvelopeActive() const noexcept       { return envGate.isActive(); }

private:
    static float softLimit (float x) noexcept
    {
        if (! std::isfinite (x))
            return 0.0f;

        const float absX = std::abs (x);
        if (absX <= 0.85f)
            return x;

        const float sign = (x >= 0.0f) ? 1.0f : -1.0f;
        const float excess = absX - 0.85f;
        return sign * (0.85f + 0.14f * std::tanh (excess / 0.14f));
    }

    double sr = 44100.0;
    float smoothCoeff = 0.997f;

    TransientDetector detector;
    PitchSweepProcessor pitch;
    ZapEnvelopeGate envGate;

    float smoothZap = 0.75f;
    float smoothDryWet = 1.0f;
    float smoothOutGain = 1.0f;

    int prevLeadBeatIndex = -1;
    float lastTriggerStrength = 0.0f;
    float uiPulseVal = 0.0f;
    float uiInputPeakVal = 0.0f;

    std::atomic<float> uiPulse        { 0.0f };
    std::atomic<float> uiInputPeak    { 0.0f };
    std::atomic<float> uiPlayheadNorm { -1.0f };
    std::atomic<float> uiCurrentBpm   { 128.0f };
    std::atomic<uint32_t> uiTriggerCount { 0 };
};

} // namespace zapfx
