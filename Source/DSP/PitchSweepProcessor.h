#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace zapfx
{

/**
 * Downward exponential pitch-sweep engine offering:
 *  1) Real-time INPUT transformation: cubic-interpolated dual-tap Hann-windowed
 *     variable-rate pitch shifter feeding a series zero-delay-feedback downward-
 *     swept resonant SVF (strictly zero internal oscillator bleed in INPUT mode).
 *  2) Internal SYNTH zap core: pitch-swept harmonic sine + FM snap + filtered
 *     micro-click burst for razor-sharp EDM pre-snare zaps.
 */
class PitchSweepProcessor
{
public:
    static constexpr float kPi    = 3.14159265358979323846f;
    static constexpr float kTwoPi = 6.28318530717958647692f;

    void prepare (double sampleRate)
    {
        sr = std::max (8000.0, sampleRate);

        // Power-of-two ring buffer covering at least 250 ms
        size_t minSamples = static_cast<size_t> (sr * 0.25) + 64;
        size_t bufSize = 1024;
        while (bufSize < minSamples)
            bufSize <<= 1;

        ringMask = bufSize - 1;
        bufL.assign (bufSize, 0.0f);
        bufR.assign (bufSize, 0.0f);

        // Compact 10 ms grain keeps live transients ultra-tight and responsive
        grainSize = static_cast<float> (std::clamp (sr * 0.010, 96.0, 1536.0));

        // Short safety offset from write head (~0.5 ms) so live audio enters fast
        minDelay = std::max (12.0f, static_cast<float> (sr * 0.0005));

        reset();
    }

    void reset()
    {
        std::fill (bufL.begin(), bufL.end(), 0.0f);
        std::fill (bufR.begin(), bufR.end(), 0.0f);
        writePos = 0;

        tapPhase[0] = 0.04f;
        tapPhase[1] = 0.54f;

        svfL = {};
        svfR = {};
        svf2L = {};
        svf2R = {};
        clickLp = 0.0f;

        oscPhase = 0.0f;
        subPhase = 0.0f;
        rngState = 0x9E3779B9u;
        sweepTimeSec = 10.0f;
        synthBaseFreqHz = 165.0f; // E3 -> classic pre-snare zap target
    }

    void trigger (float midiNoteFreqHz = -1.0f)
    {
        sweepTimeSec = 0.0f;

        // Place tap 0 right behind write pointer for immediate transient capture
        tapPhase[0] = 0.04f;
        tapPhase[1] = 0.54f;

        // Reset synth phase near zero for maximum repeatable punch
        oscPhase = 0.0f;
        subPhase = 0.0f;

        // Clear filter state so every zap sweeps cleanly from the top
        svfL = {};
        svfR = {};
        svf2L = {};
        svf2R = {};
        clickLp = 0.0f;

        if (midiNoteFreqHz > 20.0f)
            synthBaseFreqHz = std::clamp (midiNoteFreqHz, 40.0f, 1800.0f);
        else
            synthBaseFreqHz = 165.0f;
    }

    /** Advances internal sweep clock by one sample. */
    void advance() noexcept
    {
        sweepTimeSec += static_cast<float> (1.0 / sr);
        if (sweepTimeSec > 10.0f)
            sweepTimeSec = 10.0f;
    }

    /**
     * Pure static pitch-offset evaluator (semitones relative to target/original pitch).
     * Shared by DSP and UI visualizer.
     */
    static float evaluatePitchSemitones (float tMs,
                                         float sweepDepthSt,
                                         float sweepSpeedMs,
                                         float endPitchSt,
                                         float zapMacro01) noexcept
    {
        const float z = std::clamp (zapMacro01, 0.0f, 1.0f);
        const float depth = std::clamp (sweepDepthSt, 0.0f, 48.0f) * (0.20f + 0.80f * z);
        const float endP  = std::clamp (endPitchSt, -24.0f, 0.0f) * (0.35f + 0.65f * z);
        const float effSpeedMs = std::clamp (sweepSpeedMs * (1.15f - 0.50f * z), 1.0f, 30.0f);

        // tau = speed/3 => reaches ~95% of drop right at effSpeedMs
        const float tauMs = std::max (0.35f, effSpeedMs / 3.0f);
        const float expDrop = std::exp (-std::max (0.0f, tMs) / tauMs);

        return endP + depth * expDrop;
    }

    /** Returns instantaneous pitch ratio (e.g. 4.0 = +24 st, 1.0 = unison). */
    float getCurrentPitchRatio (float sweepDepthSt,
                                float sweepSpeedMs,
                                float endPitchSt,
                                float zapMacro01) const noexcept
    {
        const float st = evaluatePitchSemitones (sweepTimeSec * 1000.0f,
                                                 sweepDepthSt,
                                                 sweepSpeedMs,
                                                 endPitchSt,
                                                 zapMacro01);
        const float ratio = std::exp2 (st / 12.0f);
        return std::clamp (ratio, 0.25f, 16.0f);
    }

    /**
     * Transforms incoming stereo audio via cubic-interpolated dual-tap
     * variable-rate pitch shifting routed in series through a cascaded
     * downward-swept resonant ZDF SVF. Strictly zero signal is generated
     * when input is silent.
     */
    void processInput (float inL, float inR,
                       float& outL, float& outR,
                       float sweepDepthSt,
                       float sweepSpeedMs,
                       float endPitchSt,
                       float zapMacro01) noexcept
    {
        bufL[writePos] = inL;
        bufR[writePos] = inR;

        const float z = std::clamp (zapMacro01, 0.0f, 1.0f);
        const float ratio = getCurrentPitchRatio (sweepDepthSt, sweepSpeedMs, endPitchSt, z);

        // Dual-tap Hann-windowed cubic-interpolated pitch shifter
        const float delta = (1.0f - ratio) / grainSize;
        float shiftedL = 0.0f;
        float shiftedR = 0.0f;

        for (int tap = 0; tap < 2; ++tap)
        {
            tapPhase[tap] += delta;
            while (tapPhase[tap] >= 1.0f) tapPhase[tap] -= 1.0f;
            while (tapPhase[tap] < 0.0f)  tapPhase[tap] += 1.0f;

            const float w = 0.5f * (1.0f - std::cos (kTwoPi * tapPhase[tap]));
            const float delay = minDelay + tapPhase[tap] * grainSize;

            shiftedL += w * readCubic (bufL, delay);
            shiftedR += w * readCubic (bufR, delay);
        }

        writePos = (writePos + 1) & ringMask;

        // Combine immediate input transient with pitch-shifted body so attack hits at sample 0
        const float srcL = inL * 0.60f + shiftedL * 0.65f;
        const float srcR = inR * 0.60f + shiftedR * 0.65f;

        // Downward-swept resonant SVF cascade prevents unfiltered noise hiss from leaking into tail
        const float pitchSt = evaluatePitchSemitones (sweepTimeSec * 1000.0f,
                                                      sweepDepthSt,
                                                      sweepSpeedMs,
                                                      endPitchSt,
                                                      z);
        const float baseFilterHz = 290.0f;
        const float cutoffHz = std::clamp (baseFilterHz * std::exp2 (pitchSt / 12.0f),
                                           80.0f,
                                           static_cast<float> (std::min (sr * 0.40, 4200.0)));

        const float depthNorm = std::clamp (sweepDepthSt / 48.0f, 0.0f, 1.0f);
        const float q1 = 2.0f + 6.5f * z + 2.5f * depthNorm;
        const float q2 = 1.4f + 2.8f * z;

        // Stage 1: sharp resonant bandpass focus (laser zap pitch track)
        const float bp1L = processSVF (svfL, srcL, cutoffHz, q1, false);
        const float bp1R = processSVF (svfR, srcR, cutoffHz, q1, false);

        // Stage 2: lowpass slope removes high-frequency tail hiss while boosting sweep punch
        const float lp2L = processSVF (svf2L, bp1L, cutoffHz * 1.15f, q2, true);
        const float lp2R = processSVF (svf2R, bp1R, cutoffHz * 1.15f, q2, true);

        // At low ZAP, keep more of the pitch-shifted raw character; at high ZAP, full razor zap focus
        const float rawKeep = (1.0f - z) * 0.35f;
        outL = shiftedL * rawKeep + (lp2L * 1.85f + bp1L * 0.45f) * (1.0f - rawKeep * 0.5f);
        outR = shiftedR * rawKeep + (lp2R * 1.85f + bp1R * 0.45f) * (1.0f - rawKeep * 0.5f);
    }

    /**
     * Generates the internal punchy EDM zap synth core.
     * Combines a downward pitch-swept sine/harmonic oscillator with a
     * subtle stereo snap and sub-millisecond transient click burst.
     */
    void processSynth (float& outL, float& outR,
                       float sweepDepthSt,
                       float sweepSpeedMs,
                       float endPitchSt,
                       float zapMacro01) noexcept
    {
        const float z = std::clamp (zapMacro01, 0.0f, 1.0f);
        const float pitchSt = evaluatePitchSemitones (sweepTimeSec * 1000.0f,
                                                      sweepDepthSt,
                                                      sweepSpeedMs,
                                                      endPitchSt,
                                                      z);
        const float freqHz = std::clamp (synthBaseFreqHz * std::exp2 (pitchSt / 12.0f),
                                         32.0f,
                                         static_cast<float> (sr * 0.43));

        const float inc = freqHz / static_cast<float> (sr);
        oscPhase += inc;
        if (oscPhase >= 1.0f) oscPhase -= std::floor (oscPhase);

        subPhase += inc * 0.5f;
        if (subPhase >= 1.0f) subPhase -= std::floor (subPhase);

        // Subtle FM harmonic snap during initial sweep for iconic laser bite
        const float fmEnv = std::exp (-sweepTimeSec / 0.0045f);
        const float fmAmt = (0.35f + 1.15f * z) * fmEnv;
        const float mod = std::sin (kTwoPi * oscPhase * 2.0f);

        const float stereoSpread = 0.08f + 0.14f * z;
        const float coreL = std::sin (kTwoPi * oscPhase + fmAmt * mod + stereoSpread * fmEnv);
        const float coreR = std::sin (kTwoPi * oscPhase + fmAmt * mod - stereoSpread * fmEnv);

        // Tight 2nd harmonic warmth + punchy mono sub foundation
        const float harm = std::sin (kTwoPi * oscPhase * 2.0f) * (0.14f + 0.22f * z);
        const float sub  = std::sin (kTwoPi * subPhase) * (0.18f * (1.0f - fmEnv * 0.5f));

        // Ultra-short transient click burst (first ~0.9 ms)
        const float clickEnv = std::exp (-sweepTimeSec / 0.00055f);
        const float rawNoise = nextNoise();
        clickLp = 0.35f * clickLp + 0.65f * rawNoise;
        const float click = clickLp * clickEnv * (0.28f + 0.42f * z);

        outL = (coreL * 0.72f + harm + sub + click);
        outR = (coreR * 0.72f + harm + sub + click);
    }

private:
    struct SVFState
    {
        float ic1eq = 0.0f;
        float ic2eq = 0.0f;
    };

    float processSVF (SVFState& s, float input, float cutoffHz, float q, bool lowpass) noexcept
    {
        // Andrew Simper's zero-delay feedback Cytomic SVF (rock-solid under fast sweeps)
        const float g = std::tan (kPi * std::min (cutoffHz, static_cast<float> (sr * 0.44)) / static_cast<float> (sr));
        const float k = 1.0f / std::max (0.5f, q);
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;

        const float v3 = input - s.ic2eq;
        const float v1 = a1 * s.ic1eq + a2 * v3;
        const float v2 = s.ic2eq + a2 * s.ic1eq + a3 * v3;

        s.ic1eq = 2.0f * v1 - s.ic1eq;
        s.ic2eq = 2.0f * v2 - s.ic2eq;

        return lowpass ? v2 : v1;
    }

    float readCubic (const std::vector<float>& buf, float delaySamples) const noexcept
    {
        const float maxD = static_cast<float> (ringMask - 4);
        const float d = std::clamp (delaySamples, 1.0f, maxD);

        float readPos = static_cast<float> (writePos) - d;
        while (readPos < 0.0f)
            readPos += static_cast<float> (ringMask + 1);

        const size_t i1 = static_cast<size_t> (readPos) & ringMask;
        const size_t i0 = (i1 + ringMask) & ringMask;
        const size_t i2 = (i1 + 1) & ringMask;
        const size_t i3 = (i1 + 2) & ringMask;

        const float frac = readPos - std::floor (readPos);

        const float y0 = buf[i0];
        const float y1 = buf[i1];
        const float y2 = buf[i2];
        const float y3 = buf[i3];

        // Catmull-Rom cubic interpolation for crisp, low-aliasing pitch sweeps
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }

    float nextNoise() noexcept
    {
        uint32_t x = rngState;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        rngState = x;
        return (static_cast<float> (x & 0x00FFFFFFu) / 8388608.0f) - 1.0f;
    }

    double sr = 44100.0;
    size_t ringMask = 16383;
    std::vector<float> bufL, bufR;
    size_t writePos = 0;

    float grainSize = 480.0f;
    float minDelay = 24.0f;
    std::array<float, 2> tapPhase { 0.04f, 0.54f };

    SVFState svfL, svfR;
    SVFState svf2L, svf2R;
    float clickLp = 0.0f;

    float oscPhase = 0.0f;
    float subPhase = 0.0f;
    uint32_t rngState = 0x9E3779B9u;
    float sweepTimeSec = 10.0f;
    float synthBaseFreqHz = 165.0f;
};

} // namespace zapfx
