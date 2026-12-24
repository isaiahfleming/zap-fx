#pragma once

#include <algorithm>
#include <cmath>

namespace zapfx
{

struct TransientEvent
{
    bool triggered = false;
    float strength = 0.0f; // 0..1 normalized hit intensity
};

/**
 * Fast dual-envelope transient detector with high-pass pre-emphasis.
 * Designed to catch snares, claps, rimshots, and synth hits with sub-ms
 * latency while ignoring slow sub-bass rumble and preventing double triggers.
 */
class TransientDetector
{
public:
    void prepare (double sampleRate)
    {
        sr = std::max (8000.0, sampleRate);

        // ~250 Hz 1-pole HPF pre-emphasis so sub rumble doesn't misfire
        const float fc = 250.0f;
        hpCoeff = std::exp (-2.0f * 3.14159265358979323846f * fc / static_cast<float> (sr));

        // Fast follower: ~0.12 ms attack, ~4.5 ms release
        fastAtt = std::exp (-1.0f / static_cast<float> (sr * 0.00012));
        fastRel = std::exp (-1.0f / static_cast<float> (sr * 0.0045));

        // Slow follower: ~18 ms attack, ~65 ms release
        slowAtt = std::exp (-1.0f / static_cast<float> (sr * 0.018));
        slowRel = std::exp (-1.0f / static_cast<float> (sr * 0.065));

        reset();
    }

    void reset()
    {
        prevX = 0.0f;
        hpY = 0.0f;
        fastEnv = 0.0f;
        slowEnv = 0.0f;
        cooldownSamples = 0;
    }

    TransientEvent process (float left, float right, float sensitivity01, float refractoryMs)
    {
        TransientEvent ev;

        const float mono = 0.5f * (left + right);
        const float hp = hpCoeff * (hpY + mono - prevX);
        prevX = mono;
        hpY = hp;

        // Combine peak of raw stereo and pre-emphasized HP signal so both
        // bright claps and mid-heavy kicks/snares trigger reliably.
        const float rawPeak = std::max (std::abs (left), std::abs (right));
        const float hpAbs = std::abs (hp);
        const float level = std::max (hpAbs, rawPeak * 0.55f);

        fastEnv = (level > fastEnv)
                      ? (fastAtt * fastEnv + (1.0f - fastAtt) * level)
                      : (fastRel * fastEnv + (1.0f - fastRel) * level);

        slowEnv = (level > slowEnv)
                      ? (slowAtt * slowEnv + (1.0f - slowAtt) * level)
                      : (slowRel * slowEnv + (1.0f - slowRel) * level);

        if (cooldownSamples > 0)
        {
            --cooldownSamples;
            return ev;
        }

        const float sens = std::clamp (sensitivity01, 0.0f, 1.0f);

        // Threshold maps inversely with sensitivity
        const float absThresh   = 0.22f * std::pow (0.06f, sens);   // 0.22 .. 0.013
        const float ratioThresh = 2.60f - 1.25f * sens;             // 2.60 .. 1.35
        const float deltaThresh = 0.11f * std::pow (0.10f, sens);   // 0.11 .. 0.011

        const float ratio = fastEnv / (slowEnv + 0.004f);
        const float delta = fastEnv - slowEnv;

        if (fastEnv > absThresh && ratio > ratioThresh && delta > deltaThresh)
        {
            ev.triggered = true;
            const float norm = std::clamp ((fastEnv - absThresh) * 2.2f + 0.45f, 0.35f, 1.0f);
            ev.strength = norm;

            const float safeRefractMs = std::clamp (refractoryMs, 10.0f, 150.0f);
            cooldownSamples = static_cast<int> (sr * safeRefractMs * 0.001);
        }

        return ev;
    }

private:
    double sr = 44100.0;
    float hpCoeff = 0.96f;
    float fastAtt = 0.8f, fastRel = 0.99f;
    float slowAtt = 0.998f, slowRel = 0.9995f;

    float prevX = 0.0f;
    float hpY = 0.0f;
    float fastEnv = 0.0f;
    float slowEnv = 0.0f;
    int cooldownSamples = 0;
};

} // namespace zapfx
