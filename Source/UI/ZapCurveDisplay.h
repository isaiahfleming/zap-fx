#pragma once

#include "../DSP/PitchSweepProcessor.h"
#include "../DSP/ZapDSPChain.h"
#include "../DSP/ZapEnvelopeGate.h"
#include "ZapLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace zapfx
{

/**
 * Live compact Envelope + Pitch Sweep Curve Visualizer.
 * Plots the exact DSP math for:
 *  - 5-30 ms transient amplitude envelope (electric amber gradient fill)
 *  - Gate chop cutoff vertical bar & shaded truncated tail
 *  - Downward exponential pitch sweep curve (hot-white/gold overlay)
 *  - Live moving playhead line & trigger flash LED
 */
class ZapCurveDisplay : public juce::Component
{
public:
    struct State
    {
        float zapMacro     = 0.75f;
        float lengthMs     = 18.0f;
        float sweepDepthSt = 30.0f;
        float sweepSpeedMs = 8.0f;
        float endPitchSt   = -4.0f;
        float gate         = 0.35f;
        bool  tempoSync    = false;
        float bpm          = 128.0f;
        float playheadNorm = -1.0f;
        float pulse        = 0.0f;
    };

    void updateState (const State& newState)
    {
        state = newState;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto outer = getLocalBounds().toFloat();

        // Dark recessed scope panel
        g.setColour (Palette::bgInset);
        g.fillRoundedRectangle (outer, 8.0f);
        g.setColour (Palette::borderSubtle.interpolatedWith (Palette::amber, state.pulse * 0.4f));
        g.drawRoundedRectangle (outer.reduced (0.5f), 8.0f, 1.2f);

        const auto plot = outer.reduced (12.0f, 22.0f).withTrimmedBottom (4.0f);
        const float px = plot.getX();
        const float py = plot.getY();
        const float pw = plot.getWidth();
        const float ph = plot.getHeight();

        // Header legend strip
        g.setFont (juce::FontOptions (10.0f).withStyle ("Bold"));
        g.setColour (Palette::amber);
        g.drawText ("ENV", juce::Rectangle<float> (outer.getX() + 12.0f, outer.getY() + 5.0f, 34.0f, 12.0f),
                    juce::Justification::centredLeft, false);

        g.setColour (Palette::hotWhite.withAlpha (0.85f));
        g.drawText ("PITCH", juce::Rectangle<float> (outer.getX() + 44.0f, outer.getY() + 5.0f, 44.0f, 12.0f),
                    juce::Justification::centredLeft, false);

        const float effLenMs = ZapDSPChain::computeEffectiveLengthMs (state.lengthMs, state.tempoSync, state.bpm);
        const float gateCutMs = ZapEnvelopeGate::computeGateCutoffMs (effLenMs, state.gate, state.zapMacro);

        g.setColour (Palette::textSecondary);
        g.setFont (juce::FontOptions (10.0f));
        const juce::String stats = juce::String (effLenMs, 1) + " ms   |   GATE "
                                 + juce::String (gateCutMs, 1) + " ms";
        g.drawText (stats, juce::Rectangle<float> (outer.getRight() - 180.0f, outer.getY() + 5.0f, 168.0f, 12.0f),
                    juce::Justification::centredRight, false);

        // Background 30 ms time gridlines (0, 5, 10, 15, 20, 25, 30 ms)
        constexpr float kMaxViewMs = 30.0f;
        g.setFont (juce::FontOptions (9.0f));
        for (int ms = 0; ms <= 30; ms += 5)
        {
            const float x = px + (static_cast<float> (ms) / kMaxViewMs) * pw;
            g.setColour (Palette::borderSubtle.withAlpha (ms % 10 == 0 ? 0.55f : 0.28f));
            g.drawVerticalLine (static_cast<int> (std::round (x)), py, py + ph);

            if (ms % 10 == 0)
            {
                g.setColour (Palette::textMuted);
                g.drawText (juce::String (ms) + "ms",
                            juce::Rectangle<float> (x - 16.0f, py + ph + 2.0f, 32.0f, 11.0f),
                            juce::Justification::centred, false);
            }
        }
        g.setColour (Palette::borderSubtle.withAlpha (0.35f));
        g.drawHorizontalLine (static_cast<int> (py + ph * 0.5f), px, px + pw);

        // Shaded chopped tail zone past gate cutoff (up to effLenMs)
        const float gateX = px + (gateCutMs / kMaxViewMs) * pw;
        const float lenX  = px + (effLenMs / kMaxViewMs) * pw;
        if (lenX > gateX + 1.0f)
        {
            g.setColour (Palette::amberDeep.withAlpha (0.10f));
            g.fillRect (gateX, py, lenX - gateX, ph);
        }

        // Build exact envelope curve & downward pitch curve
        constexpr int kSteps = 120;
        juce::Path envLine, envFill, pitchLine;

        // Normalize pitch plot across [-24, +48] semitones for crystal clarity
        constexpr float kPitchMin = -24.0f;
        constexpr float kPitchMax =  48.0f;

        for (int i = 0; i <= kSteps; ++i)
        {
            const float tMs = (static_cast<float> (i) / static_cast<float> (kSteps)) * kMaxViewMs;
            const float x = px + (tMs / kMaxViewMs) * pw;

            const float env = ZapEnvelopeGate::evaluateCurve (tMs, effLenMs, state.gate, state.zapMacro);
            const float ey = py + ph * (1.0f - env * 0.92f);

            const float pitchSt = PitchSweepProcessor::evaluatePitchSemitones (
                tMs, state.sweepDepthSt, state.sweepSpeedMs, state.endPitchSt, state.zapMacro);
            const float pNorm = juce::jlimit (0.0f, 1.0f, (pitchSt - kPitchMin) / (kPitchMax - kPitchMin));
            const float pyCurve = py + ph * (1.0f - pNorm * 0.92f - 0.04f);

            if (i == 0)
            {
                envLine.startNewSubPath (x, ey);
                envFill.startNewSubPath (x, py + ph);
                envFill.lineTo (x, ey);
                pitchLine.startNewSubPath (x, pyCurve);
            }
            else
            {
                envLine.lineTo (x, ey);
                envFill.lineTo (x, ey);
                pitchLine.lineTo (x, pyCurve);
            }
        }
        envFill.lineTo (px + pw, py + ph);
        envFill.closeSubPath();

        // Fill envelope with high-voltage amber gradient
        juce::ColourGradient fillGrad (Palette::amber.withAlpha (0.42f + state.pulse * 0.22f), px, py,
                                       Palette::amberDeep.withAlpha (0.03f), px, py + ph, false);
        g.setGradientFill (fillGrad);
        g.fillPath (envFill);

        // Stroke pitch sweep curve (hot-white/gold)
        g.setColour (Palette::hotWhite.withAlpha (0.82f));
        g.strokePath (pitchLine, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Stroke envelope curve (electric gold)
        g.setColour (Palette::gold.interpolatedWith (Palette::hotWhite, state.pulse * 0.5f));
        g.strokePath (envLine, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Gate cutoff vertical chop line
        g.setColour (Palette::amberDeep.withAlpha (0.95f));
        const float dashes[2] = { 4.0f, 3.0f };
        juce::Path gateLine;
        gateLine.startNewSubPath (gateX, py);
        gateLine.lineTo (gateX, py + ph);
        juce::Path dashedGate;
        juce::PathStrokeType (1.5f).createDashedStroke (dashedGate, gateLine, dashes, 2);
        g.fillPath (dashedGate);

        // Small "GATE" flag pill on the cutoff line
        g.setColour (Palette::amberDeep);
        g.fillRoundedRectangle (juce::jlimit (px, px + pw - 24.0f, gateX - 11.0f), py - 2.0f, 22.0f, 9.0f, 2.5f);
        g.setColour (Palette::hotWhite);
        g.setFont (juce::FontOptions (7.2f).withStyle ("Bold"));
        g.drawText ("CUT", juce::jlimit (px, px + pw - 24.0f, gateX - 11.0f), py - 2.0f, 22.0f, 9.0f,
                    juce::Justification::centred, false);

        // Live playhead sweep line during active zap
        if (state.playheadNorm >= 0.0f && state.playheadNorm <= 1.0f)
        {
            const float playMs = state.playheadNorm * effLenMs;
            const float playX = px + (playMs / kMaxViewMs) * pw;
            g.setColour (Palette::hotWhite.withAlpha (0.95f));
            g.drawLine (playX, py, playX, py + ph, 2.0f);

            const float curEnv = ZapEnvelopeGate::evaluateCurve (playMs, effLenMs, state.gate, state.zapMacro);
            const float dotY = py + ph * (1.0f - curEnv * 0.92f);
            g.setColour (Palette::amber.withAlpha (0.6f));
            g.fillEllipse (playX - 6.0f, dotY - 6.0f, 12.0f, 12.0f);
            g.setColour (Palette::hotWhite);
            g.fillEllipse (playX - 3.0f, dotY - 3.0f, 6.0f, 6.0f);
        }
    }

private:
    State state;
};

} // namespace zapfx
