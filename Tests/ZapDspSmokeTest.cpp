#include "DSP/ZapDSPChain.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

static constexpr double kSampleRate = 48000.0;

static float computeRms (const std::vector<float>& buf, size_t start, size_t end)
{
    if (end <= start || end > buf.size())
        return 0.0f;
    double sum = 0.0;
    for (size_t i = start; i < end; ++i)
        sum += static_cast<double> (buf[i]) * static_cast<double> (buf[i]);
    return static_cast<float> (std::sqrt (sum / static_cast<double> (end - start)));
}

static float computePeak (const std::vector<float>& buf, size_t start, size_t end)
{
    float p = 0.0f;
    for (size_t i = start; i < std::min (end, buf.size()); ++i)
        p = std::max (p, std::abs (buf[i]));
    return p;
}

static float estimateZeroCrossingFreq (const std::vector<float>& buf, size_t start, size_t end, double sr)
{
    int crossings = 0;
    for (size_t i = start + 1; i < std::min (end, buf.size()); ++i)
    {
        if ((buf[i - 1] <= 0.0f && buf[i] > 0.0f) || (buf[i - 1] >= 0.0f && buf[i] < 0.0f))
            ++crossings;
    }
    const double durSec = static_cast<double> (end - start) / sr;
    if (durSec <= 0.0)
        return 0.0f;
    return static_cast<float> (crossings / (2.0 * durSec));
}

static bool allFinite (const std::vector<float>& buf)
{
    for (float x : buf)
        if (! std::isfinite (x))
            return false;
    return true;
}

static void require (bool cond, const char* msg)
{
    if (! cond)
    {
        std::fprintf (stderr, "[FAIL] %s\n", msg);
        std::exit (1);
    }
    std::printf ("[PASS] %s\n", msg);
}

int main()
{
    std::printf ("=== Zap FX DSP Smoke Test (%.0f Hz) ===\n", kSampleRate);

    // 1. Finite / safety test across extreme parameters + hot input
    {
        zapfx::ZapDSPChain dsp;
        dsp.prepare (kSampleRate);
        zapfx::ZapParams p;
        p.zapMacro = 1.0f;
        p.lengthMs = 30.0f;
        p.sweepDepthSt = 48.0f;
        p.sweepSpeedMs = 1.0f;
        p.endPitchSt = -24.0f;
        p.gate = 0.0f;
        p.dryWet = 1.0f;
        p.outputDb = 6.0f;
        p.mode = zapfx::ZapMode::Hybrid;
        dsp.snapParameters (p);
        dsp.triggerZap (1.0f, 180.0f);

        std::vector<float> outL (2048), outR (2048);
        for (size_t i = 0; i < outL.size(); ++i)
        {
            const float hotIn = (i < 64) ? 4.0f * std::sin (0.15f * static_cast<float> (i)) : 0.0f;
            dsp.processSample (hotIn, -hotIn, outL[i], outR[i], p, 128.0);
        }
        require (allFinite (outL) && allFinite (outR), "All outputs finite under extreme +12 dBFS hot stress");
        require (computePeak (outL, 0, outL.size()) <= 1.0f, "Soft limiter caps peak <= 1.0 (0 dBFS)");
    }

    // 2. INPUT mode silence-in => silence-out (zero oscillator bleed)
    {
        zapfx::ZapDSPChain dsp;
        dsp.prepare (kSampleRate);
        zapfx::ZapParams p;
        p.mode = zapfx::ZapMode::Input;
        p.dryWet = 1.0f;
        dsp.snapParameters (p);
        dsp.triggerZap (1.0f);

        std::vector<float> out (1024);
        for (size_t i = 0; i < out.size(); ++i)
        {
            float r = 0.0f;
            dsp.processSample (0.0f, 0.0f, out[i], r, p, 128.0);
        }
        require (computePeak (out, 0, out.size()) == 0.0f, "INPUT mode emits exact silence with silent input");
    }

    // 3. INPUT mode transient transform + downward pitch sweep on synthetic snare burst
    {
        zapfx::ZapDSPChain dsp;
        dsp.prepare (kSampleRate);
        zapfx::ZapParams p;
        p.mode = zapfx::ZapMode::Input;
        p.zapMacro = 0.90f;
        p.lengthMs = 24.0f;
        p.sweepDepthSt = 36.0f;
        p.sweepSpeedMs = 9.0f;
        p.endPitchSt = -6.0f;
        p.gate = 0.0f;
        p.dryWet = 1.0f;
        p.sensitivity = 0.6f;
        dsp.snapParameters (p);

        const size_t N = static_cast<size_t> (kSampleRate * 0.04); // 40 ms
        std::vector<float> out (N, 0.0f);
        uint32_t rng = 0x12345678u;

        // Pre-warm with 2 ms silence
        const size_t hitStart = static_cast<size_t> (kSampleRate * 0.002);
        for (size_t i = 0; i < N; ++i)
        {
            float x = 0.0f;
            if (i >= hitStart)
            {
                const float t = static_cast<float> (i - hitStart) / static_cast<float> (kSampleRate);
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                const float noise = (static_cast<float> (rng & 0xFFFFu) / 32768.0f) - 1.0f;
                const float body = std::sin (2.0f * 3.14159265f * 200.0f * t);
                x = (0.55f * body + 0.45f * noise) * std::exp (-t / 0.018f);
            }
            float r = 0.0f;
            dsp.processSample (x, x, out[i], r, p, 128.0);
        }

        const float rmsHit = computeRms (out, hitStart, hitStart + static_cast<size_t> (kSampleRate * 0.020));
        const float earlyHz = estimateZeroCrossingFreq (out, hitStart, hitStart + static_cast<size_t> (kSampleRate * 0.005), kSampleRate);
        const float lateHz  = estimateZeroCrossingFreq (out, hitStart + static_cast<size_t> (kSampleRate * 0.009),
                                                        hitStart + static_cast<size_t> (kSampleRate * 0.022), kSampleRate);
        std::printf ("       INPUT snare transform: trigCount=%u rms=%.3f earlyHz=%.0f lateHz=%.0f\n",
                     dsp.getUiTriggerCount(), rmsHit, earlyHz, lateHz);

        require (dsp.getUiTriggerCount() >= 1, "INPUT mode auto-triggers on snare transient");
        require (allFinite (out) && rmsHit > 0.05f, "INPUT mode produces strong finite transformed zap");
        require (earlyHz > lateHz * 1.25f, "INPUT mode exhibits clear downward pitch/spectral sweep");
    }

    // 4. SYNTH mode zap generation + downward pitch sweep
    {
        zapfx::ZapDSPChain dsp;
        dsp.prepare (kSampleRate);
        zapfx::ZapParams p;
        p.mode = zapfx::ZapMode::Synth;
        p.zapMacro = 0.85f;
        p.lengthMs = 24.0f;
        p.sweepDepthSt = 36.0f;
        p.sweepSpeedMs = 8.0f;
        p.endPitchSt = -4.0f;
        p.gate = 0.0f;
        p.dryWet = 1.0f;
        dsp.snapParameters (p);
        dsp.triggerZap (1.0f, 165.0f);

        const size_t N = static_cast<size_t> (kSampleRate * 0.035);
        std::vector<float> out (N, 0.0f);
        for (size_t i = 0; i < N; ++i)
        {
            float r = 0.0f;
            dsp.processSample (0.0f, 0.0f, out[i], r, p, 128.0);
        }

        const float earlyHz = estimateZeroCrossingFreq (out, 24, static_cast<size_t> (kSampleRate * 0.005), kSampleRate);
        const float lateHz  = estimateZeroCrossingFreq (out, static_cast<size_t> (kSampleRate * 0.010),
                                                        static_cast<size_t> (kSampleRate * 0.022), kSampleRate);
        const float tailRms = computeRms (out, static_cast<size_t> (kSampleRate * 0.026), N);
        std::printf ("       SYNTH zap: peak=%.3f earlyHz=%.0f lateHz=%.0f postTailRms=%.6f\n",
                     computePeak (out, 0, N), earlyHz, lateHz, tailRms);

        require (allFinite (out) && computePeak (out, 0, N) > 0.35f, "SYNTH mode generates punchy zap transient");
        require (earlyHz > lateHz * 1.6f, "SYNTH mode drops pitch sharply downward");
        require (tailRms < 0.001f, "SYNTH mode decays cleanly to silence after lengthMs");
    }

    // 5. GATE tail truncation comparison
    {
        auto renderWithGate = [] (float gateAmt)
        {
            zapfx::ZapDSPChain dsp;
            dsp.prepare (kSampleRate);
            zapfx::ZapParams p;
            p.mode = zapfx::ZapMode::Synth;
            p.zapMacro = 0.8f;
            p.lengthMs = 28.0f;
            p.sweepDepthSt = 30.0f;
            p.sweepSpeedMs = 10.0f;
            p.gate = gateAmt;
            p.dryWet = 1.0f;
            dsp.snapParameters (p);
            dsp.triggerZap (1.0f, 165.0f);

            const size_t N = static_cast<size_t> (kSampleRate * 0.032);
            std::vector<float> out (N, 0.0f);
            for (size_t i = 0; i < N; ++i)
            {
                float r = 0.0f;
                dsp.processSample (0.0f, 0.0f, out[i], r, p, 128.0);
            }
            return out;
        };

        const auto openOut  = renderWithGate (0.0f);
        const auto gatedOut = renderWithGate (0.95f);

        const size_t tStart = static_cast<size_t> (kSampleRate * 0.010);
        const size_t tEnd   = static_cast<size_t> (kSampleRate * 0.024);
        const float openTailRms  = computeRms (openOut, tStart, tEnd);
        const float gatedTailRms = computeRms (gatedOut, tStart, tEnd);
        std::printf ("       GATE tail RMS (10-24 ms): open=%.5f gated=%.6f\n", openTailRms, gatedTailRms);

        require (openTailRms > 0.02f && gatedTailRms < openTailRms * 0.02f, "GATE sharply truncates tail cleanly");
    }

    // 6. DRY/WET == 0.0 bypass check
    {
        zapfx::ZapDSPChain dsp;
        dsp.prepare (kSampleRate);
        zapfx::ZapParams p;
        p.mode = zapfx::ZapMode::Synth;
        p.dryWet = 0.0f;
        dsp.snapParameters (p);
        dsp.triggerZap (1.0f, 165.0f);

        float maxErr = 0.0f;
        for (int i = 0; i < 1024; ++i)
        {
            const float in = 0.35f * std::sin (0.08f * static_cast<float> (i));
            float outL = 0.0f, outR = 0.0f;
            dsp.processSample (in, in, outL, outR, p, 128.0);
            maxErr = std::max (maxErr, std::abs (outL - in));
        }
        require (maxErr < 1e-5f, "DRY/WET 0% passes input completely unmodified");
    }

    // 7. ZAP macro scaling check (0% vs 100%)
    {
        auto renderWithMacro = [] (float zapAmt)
        {
            zapfx::ZapDSPChain dsp;
            dsp.prepare (kSampleRate);
            zapfx::ZapParams p;
            p.mode = zapfx::ZapMode::Synth;
            p.zapMacro = zapAmt;
            p.lengthMs = 18.0f;
            p.sweepDepthSt = 36.0f;
            p.sweepSpeedMs = 8.0f;
            p.gate = 0.3f;
            p.dryWet = 1.0f;
            dsp.snapParameters (p);
            dsp.triggerZap (1.0f, 165.0f);

            const size_t N = static_cast<size_t> (kSampleRate * 0.020);
            std::vector<float> out (N, 0.0f);
            for (size_t i = 0; i < N; ++i)
            {
                float r = 0.0f;
                dsp.processSample (0.0f, 0.0f, out[i], r, p, 128.0);
            }
            return out;
        };

        const auto lowOut  = renderWithMacro (0.05f);
        const auto highOut = renderWithMacro (1.0f);
        const float lowPeak  = computePeak (lowOut, 0, lowOut.size());
        const float highPeak = computePeak (highOut, 0, highOut.size());
        const float lowStartSt  = zapfx::PitchSweepProcessor::evaluatePitchSemitones (0.0f, 36.0f, 8.0f, -4.0f, 0.0f);
        const float highStartSt = zapfx::PitchSweepProcessor::evaluatePitchSemitones (0.0f, 36.0f, 8.0f, -4.0f, 1.0f);
        std::printf ("       ZAP macro: lowPeak=%.3f highPeak=%.3f lowStartSt=%.1f highStartSt=%.1f\n",
                     lowPeak, highPeak, lowStartSt, highStartSt);

        require (highStartSt > lowStartSt + 20.0f, "ZAP macro scales pitch sweep depth strongly");
        require (highPeak > lowPeak, "ZAP macro boosts transient intensity");
    }

    // 8. TEMPO SYNC subdivision & beat-grid pre-snare trigger
    {
        const float len64 = zapfx::ZapDSPChain::computeEffectiveLengthMs (28.0f, true, 128.0);
        const float len128 = zapfx::ZapDSPChain::computeEffectiveLengthMs (15.0f, true, 128.0);
        std::printf ("       TEMPO SYNC (128 BPM): 1/64=%.2f ms, 1/128=%.2f ms\n", len64, len128);
        require (std::abs (len64 - 29.296875f) < 0.05f && std::abs (len128 - 14.6484f) < 0.05f,
                 "TEMPO SYNC snaps envelope cleanly to 1/64 and 1/128 inside 5-30 ms");

        zapfx::ZapDSPChain dsp;
        dsp.prepare (kSampleRate);
        zapfx::ZapParams p;
        p.mode = zapfx::ZapMode::Synth;
        p.tempoSync = true;
        p.lengthMs = 15.0f;
        dsp.snapParameters (p);

        // Sweep host PPQ across beat 1.9..2.05 (should fire right before beat 2 snare!)
        zapfx::HostSyncInfo host;
        host.valid = true;
        host.isPlaying = true;
        host.bpm = 128.0;
        const int block = 256;
        const double blockBeats = (static_cast<double> (block) / kSampleRate) * (host.bpm / 60.0);
        for (double ppq = 0.80; ppq < 1.05; ppq += blockBeats)
        {
            host.ppqPos = ppq;
            dsp.updateBeatSync (p, host, block);
        }
        require (dsp.getUiTriggerCount() == 1, "TEMPO SYNC triggers once right before beat 2 snare");
    }

    std::printf ("=== ALL ZAP FX DSP TESTS PASSED ===\n");
    return 0;
}
