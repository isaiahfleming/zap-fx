#pragma once

#include <algorithm>
#include <cmath>

namespace zapfx
{

/**
 * Ultra-short 5-30 ms transient envelope with sub-millisecond hard attack,
 * fast exponential decay, and progressive tail gate chopper with a
 * click-free ~0.5 ms raised-cosine micro-fade.
 */
class ZapEnvelopeGate
{
public:
    static constexpr float kMicroFadeMs = 0.50f;
    static constexpr float kMinGateMs   = 2.00f;
    static constexpr float kPi          = 3.14159265358979323846f;

    void prepare (double sampleRate)
    {
        sr = std::max (8000.0, sampleRate);
        reset();
    }

    void reset()
    {
        active = false;
        elapsedSamples = 0;
        hitStrength = 1.0f;
    }

    void trigger (float strength = 1.0f)
    {
        active = true;
        elapsedSamples = 0;
        hitStrength = std::clamp (strength, 0.1f, 1.0f);
    }

    bool isActive() const noexcept { return active; }

    float getElapsedMs() const noexcept
    {
        return static_cast<float> (elapsedSamples / sr * 1000.0);
    }

    /** Computes the effective gate cutoff time in ms for given settings. */
    static float computeGateCutoffMs (float lengthMs, float gate01, float zapMacro01) noexcept
    {
        const float len = std::clamp (lengthMs, 5.0f, 30.0f);
        const float g   = std::clamp (gate01, 0.0f, 1.0f);
        const float z   = std::clamp (zapMacro01, 0.0f, 1.0f);

        // Higher ZAP macro tightens the gate bite slightly further
        const float tightness = 0.72f + 0.18f * z; // max chop = 72%..90%
        const float cutoff = len * (1.0f - tightness * g);
        return std::max (kMinGateMs, std::min (len, cutoff));
    }

    /** Computes the sub-millisecond attack time in ms. */
    static float computeAttackMs (float zapMacro01) noexcept
    {
        const float z = std::clamp (zapMacro01, 0.0f, 1.0f);
        return 0.50f - 0.30f * z; // 0.50 ms -> 0.20 ms
    }

    /**
     * Pure static evaluator shared by both DSP and UI curve visualizer so
     * the displayed shape matches the audio engine sample-for-sample.
     */
    static float evaluateCurve (float tMs, float lengthMs, float gate01, float zapMacro01) noexcept
    {
        const float len = std::clamp (lengthMs, 5.0f, 30.0f);
        const float z   = std::clamp (zapMacro01, 0.0f, 1.0f);

        if (tMs < 0.0f || tMs >= len)
            return 0.0f;

        const float gateCutoffMs = computeGateCutoffMs (len, gate01, z);
        if (tMs >= gateCutoffMs)
            return 0.0f;

        const float attackMs = computeAttackMs (z);
        float env = 0.0f;

        if (tMs < attackMs)
        {
            // Quarter-sine ultra-fast attack for maximum punch without DC click
            const float u = tMs / std::max (0.05f, attackMs);
            env = std::sin (0.5f * kPi * u);
        }
        else
        {
            const float u = (tMs - attackMs) / std::max (0.5f, len - attackMs);
            // Higher ZAP steepens exponential decay for sharper snap
            const float decayK = 2.4f + 2.8f * z;
            env = std::exp (-decayK * u);
        }

        // Smooth micro-fade at the gate cutoff edge (or natural end) to eliminate clicks
        const float fadeStart = std::max (0.0f, gateCutoffMs - kMicroFadeMs);
        if (tMs > fadeStart)
        {
            const float f = std::clamp ((gateCutoffMs - tMs) / std::max (0.05f, gateCutoffMs - fadeStart), 0.0f, 1.0f);
            env *= 0.5f * (1.0f - std::cos (kPi * f));
        }

        return std::clamp (env, 0.0f, 1.0f);
    }

    /** Advances envelope by one sample and returns current amplitude (0..1). */
    float processSample (float lengthMs, float gate01, float zapMacro01) noexcept
    {
        if (! active)
            return 0.0f;

        const float tMs = getElapsedMs();
        const float gateCutoffMs = computeGateCutoffMs (lengthMs, gate01, zapMacro01);

        if (tMs >= gateCutoffMs)
        {
            active = false;
            return 0.0f;
        }

        const float val = evaluateCurve (tMs, lengthMs, gate01, zapMacro01) * hitStrength;
        ++elapsedSamples;
        return val;
    }

    /** Normalized playhead (0..1) relative to lengthMs, or -1 if idle. */
    float getPlayheadNorm (float lengthMs) const noexcept
    {
        if (! active)
            return -1.0f;
        const float len = std::max (5.0f, lengthMs);
        return std::clamp (getElapsedMs() / len, 0.0f, 1.0f);
    }

private:
    double sr = 44100.0;
    bool active = false;
    int64_t elapsedSamples = 0;
    float hitStrength = 1.0f;
};

} // namespace zapfx
