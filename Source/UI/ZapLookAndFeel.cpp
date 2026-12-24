#include "ZapLookAndFeel.h"

namespace zapfx
{

ZapLookAndFeel::ZapLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Palette::bgObsidian);
    setColour (juce::Label::textColourId, Palette::textPrimary);
    setColour (juce::TextButton::buttonColourId, Palette::bgCard);
    setColour (juce::TextButton::buttonOnColourId, Palette::amber);
    setColour (juce::TextButton::textColourOffId, Palette::textSecondary);
    setColour (juce::TextButton::textColourOnId, Palette::bgObsidian);
    setColour (juce::Slider::textBoxTextColourId, Palette::gold);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
}

void ZapLookAndFeel::drawRotarySlider (juce::Graphics& g,
                                       int x, int y, int width, int height,
                                       float sliderPosProportional,
                                       float rotaryStartAngle,
                                       float rotaryEndAngle,
                                       juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float> (static_cast<float> (x),
                                                static_cast<float> (y),
                                                static_cast<float> (width),
                                                static_cast<float> (height)).reduced (4.0f);

    if (static_cast<bool> (slider.getProperties().getWithDefault (kMacroProp, false)))
    {
        drawHeroMacroKnob (g, bounds, sliderPosProportional, rotaryStartAngle, rotaryEndAngle);
        return;
    }

    const bool isMini = static_cast<bool> (slider.getProperties().getWithDefault (kMiniProp, false));
    drawStandardKnob (g, bounds, sliderPosProportional, rotaryStartAngle, rotaryEndAngle, isMini);
}

void ZapLookAndFeel::drawHeroMacroKnob (juce::Graphics& g,
                                        juce::Rectangle<float> bounds,
                                        float pos,
                                        float startAngle,
                                        float endAngle)
{
    const auto cx = bounds.getCentreX();
    const auto cy = bounds.getCentreY();
    const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    // Outer ambient electric halo reacting to live transient hits
    const float glowStrength = 0.14f + 0.28f * pos + 0.45f * macroPulse;
    juce::ColourGradient halo (Palette::amber.withAlpha (glowStrength), cx, cy,
                               Palette::amberDeep.withAlpha (0.0f), cx, cy - radius * 1.12f, true);
    g.setGradientFill (halo);
    g.fillEllipse (cx - radius * 1.05f, cy - radius * 1.05f, radius * 2.10f, radius * 2.10f);

    // Shockwave ring on trigger
    if (macroPulse > 0.03f)
    {
        const float ringR = radius * (0.90f + 0.12f * (1.0f - macroPulse));
        g.setColour (Palette::hotWhite.withAlpha (macroPulse * 0.65f));
        g.drawEllipse (cx - ringR, cy - ringR, ringR * 2.0f, ringR * 2.0f, 1.8f + macroPulse * 1.5f);
    }

    // Precision radial tick marks
    const float tickInner = radius * 0.87f;
    const float tickOuter = radius * 0.96f;
    const int numTicks = 25;
    for (int i = 0; i < numTicks; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (numTicks - 1);
        const float a = startAngle + t * (endAngle - startAngle) - juce::MathConstants<float>::halfPi;
        const bool lit = (t <= pos + 0.005f);
        const bool major = (i % 6 == 0);

        const float x1 = cx + std::cos (a) * (major ? tickInner - 2.0f : tickInner);
        const float y1 = cy + std::sin (a) * (major ? tickInner - 2.0f : tickInner);
        const float x2 = cx + std::cos (a) * tickOuter;
        const float y2 = cy + std::sin (a) * tickOuter;

        g.setColour (lit ? Palette::gold.withAlpha (major ? 1.0f : 0.85f)
                         : Palette::borderBright.withAlpha (major ? 0.9f : 0.55f));
        g.drawLine (x1, y1, x2, y2, major ? 2.0f : 1.2f);
    }

    // Recessed track arc
    const float arcRadius = radius * 0.77f;
    const float trackWidth = std::max (6.0f, radius * 0.105f);

    juce::Path track;
    track.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour (Palette::bgInset);
    g.strokePath (track, juce::PathStrokeType (trackWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active electric amber -> gold -> hot-white arc
    if (pos > 0.002f)
    {
        juce::Path activeArc;
        activeArc.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f, startAngle, angle, true);

        juce::ColourGradient arcGrad (Palette::amberDeep, cx - arcRadius, cy + arcRadius * 0.5f,
                                      Palette::hotWhite.interpolatedWith (Palette::gold, 1.0f - macroPulse * 0.7f),
                                      cx + arcRadius, cy - arcRadius * 0.4f, false);
        g.setGradientFill (arcGrad);
        g.strokePath (activeArc, juce::PathStrokeType (trackWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Machined obsidian/gunmetal dial cap
    const float capRadius = radius * 0.63f;
    juce::ColourGradient capGrad (juce::Colour (0xFF282F3B), cx - capRadius * 0.35f, cy - capRadius * 0.45f,
                                  juce::Colour (0xFF0E1116), cx + capRadius * 0.45f, cy + capRadius * 0.55f, true);
    g.setGradientFill (capGrad);
    g.fillEllipse (cx - capRadius, cy - capRadius, capRadius * 2.0f, capRadius * 2.0f);

    // Metallic bevel ring
    g.setColour (Palette::borderBright.interpolatedWith (Palette::amber, macroPulse * 0.55f));
    g.drawEllipse (cx - capRadius, cy - capRadius, capRadius * 2.0f, capRadius * 2.0f, 1.6f);

    // Inner recessed ring
    const float innerR = capRadius * 0.80f;
    g.setColour (Palette::bgObsidian.withAlpha (0.8f));
    g.drawEllipse (cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f, 1.0f);

    // Glowing indicator needle
    const float ptrAngle = angle - juce::MathConstants<float>::halfPi;
    const float pIn  = capRadius * 0.48f;
    const float pOut = capRadius * 0.90f;

    juce::Path needle;
    needle.startNewSubPath (cx + std::cos (ptrAngle) * pIn, cy + std::sin (ptrAngle) * pIn);
    needle.lineTo (cx + std::cos (ptrAngle) * pOut, cy + std::sin (ptrAngle) * pOut);
    g.setColour (Palette::hotWhite);
    g.strokePath (needle, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Tip spark dot
    const float tx = cx + std::cos (ptrAngle) * arcRadius;
    const float ty = cy + std::sin (ptrAngle) * arcRadius;
    g.setColour (Palette::hotWhite.withAlpha (0.95f));
    g.fillEllipse (tx - 3.2f, ty - 3.2f, 6.4f, 6.4f);

    // Bold center percentage readout
    const int pct = static_cast<int> (std::round (pos * 100.0f));
    g.setColour (Palette::hotWhite);
    g.setFont (juce::FontOptions (radius * 0.30f).withStyle ("Bold"));
    g.drawText (juce::String (pct) + "%",
                juce::Rectangle<float> (cx - capRadius * 0.7f, cy - radius * 0.14f,
                                        capRadius * 1.4f, radius * 0.30f),
                juce::Justification::centred, false);

    g.setColour (Palette::amber.withAlpha (0.9f));
    g.setFont (juce::FontOptions (radius * 0.115f).withStyle ("Bold"));
    g.drawText ("ZAP",
                juce::Rectangle<float> (cx - capRadius * 0.5f, cy + radius * 0.15f,
                                        capRadius, radius * 0.15f),
                juce::Justification::centred, false);
}

void ZapLookAndFeel::drawStandardKnob (juce::Graphics& g,
                                       juce::Rectangle<float> bounds,
                                       float pos,
                                       float startAngle,
                                       float endAngle,
                                       bool isMini)
{
    const auto cx = bounds.getCentreX();
    const auto cy = bounds.getCentreY();
    const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    const float arcRadius = radius * 0.84f;
    const float strokeW = isMini ? 3.2f : 4.6f;

    // Background arc track
    juce::Path track;
    track.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour (Palette::bgInset);
    g.strokePath (track, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active amber arc
    if (pos > 0.002f)
    {
        juce::Path active;
        active.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f, startAngle, angle, true);

        juce::ColourGradient grad (Palette::amberDeep, cx - arcRadius, cy,
                                   Palette::gold, cx + arcRadius, cy - arcRadius * 0.3f, false);
        g.setGradientFill (grad);
        g.strokePath (active, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Dial body
    const float capR = radius * 0.64f;
    juce::ColourGradient bodyGrad (juce::Colour (0xFF252B36), cx - capR * 0.3f, cy - capR * 0.4f,
                                   juce::Colour (0xFF101318), cx + capR * 0.4f, cy + capR * 0.5f, true);
    g.setGradientFill (bodyGrad);
    g.fillEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

    g.setColour (Palette::borderBright);
    g.drawEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.2f);

    // Pointer notch
    const float ptrAngle = angle - juce::MathConstants<float>::halfPi;
    const float p1 = capR * 0.25f;
    const float p2 = capR * 0.85f;

    g.setColour (Palette::hotWhite);
    g.drawLine (cx + std::cos (ptrAngle) * p1,
                cy + std::sin (ptrAngle) * p1,
                cx + std::cos (ptrAngle) * p2,
                cy + std::sin (ptrAngle) * p2,
                isMini ? 2.0f : 2.6f);
}

void ZapLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                           juce::Button& button,
                                           const juce::Colour& backgroundColour,
                                           bool shouldDrawButtonAsHighlighted,
                                           bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.8f);
    const float corner = 6.0f;

    auto base = backgroundColour;
    if (shouldDrawButtonAsDown)
        base = base.brighter (0.18f);
    else if (shouldDrawButtonAsHighlighted)
        base = base.brighter (0.09f);

    g.setColour (base);
    g.fillRoundedRectangle (bounds, corner);

    const bool isOn = button.getToggleState();
    g.setColour (isOn ? Palette::gold : Palette::borderBright);
    g.drawRoundedRectangle (bounds, corner, isOn ? 1.4f : 1.0f);
}

void ZapLookAndFeel::drawToggleButton (juce::Graphics& g,
                                       juce::ToggleButton& button,
                                       bool shouldDrawButtonAsHighlighted,
                                       bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = button.getToggleState();

    auto bg = on ? Palette::amber.withAlpha (shouldDrawButtonAsDown ? 0.35f : 0.22f)
                 : Palette::bgInset.brighter (shouldDrawButtonAsHighlighted ? 0.08f : 0.0f);
    g.setColour (bg);
    g.fillRoundedRectangle (bounds, 6.0f);

    g.setColour (on ? Palette::amber : Palette::borderBright);
    g.drawRoundedRectangle (bounds, 6.0f, on ? 1.4f : 1.0f);

    // Status LED dot on left
    const float ledR = 4.0f;
    const float ledX = bounds.getX() + 14.0f;
    const float ledY = bounds.getCentreY();
    if (on)
    {
        g.setColour (Palette::amber.withAlpha (0.4f));
        g.fillEllipse (ledX - 7.5f, ledY - 7.5f, 15.0f, 15.0f);
        g.setColour (Palette::hotWhite);
    }
    else
    {
        g.setColour (Palette::textMuted.withAlpha (0.5f));
    }
    g.fillEllipse (ledX - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);

    g.setColour (on ? Palette::hotWhite : Palette::textSecondary);
    g.setFont (juce::FontOptions (11.5f).withStyle ("Bold"));
    g.drawText (button.getButtonText(),
                bounds.withTrimmedLeft (24.0f).withTrimmedRight (6.0f),
                juce::Justification::centred, false);
}

} // namespace zapfx
