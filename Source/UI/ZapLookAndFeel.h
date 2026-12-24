#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace zapfx
{

namespace Palette
{
    inline const juce::Colour bgObsidian    { 0xFF0C0E12 };
    inline const juce::Colour bgGunmetal    { 0xFF151920 };
    inline const juce::Colour bgCard        { 0xFF1A1F28 };
    inline const juce::Colour bgInset       { 0xFF0F1217 };
    inline const juce::Colour borderSubtle  { 0xFF2B323E };
    inline const juce::Colour borderBright  { 0xFF3E4858 };

    inline const juce::Colour amber         { 0xFFFFB020 };
    inline const juce::Colour amberDeep     { 0xFFFF6B00 };
    inline const juce::Colour gold          { 0xFFFFD84D };
    inline const juce::Colour hotWhite      { 0xFFFFF8E8 };
    inline const juce::Colour sparkCyan     { 0xFFFF922B }; // secondary pitch trace

    inline const juce::Colour textPrimary   { 0xFFF2F4F7 };
    inline const juce::Colour textSecondary { 0xFF8C97A8 };
    inline const juce::Colour textMuted     { 0xFF5A6577 };
}

/**
 * High-voltage obsidian/gunmetal LookAndFeel with electric amber/gold and
 * hot-white accents for Zap FX.
 */
class ZapLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ZapLookAndFeel();

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override;

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

    void drawToggleButton (juce::Graphics& g,
                           juce::ToggleButton& button,
                           bool shouldDrawButtonAsHighlighted,
                           bool shouldDrawButtonAsDown) override;

    void setMacroPulse (float pulse01) noexcept { macroPulse = juce::jlimit (0.0f, 1.0f, pulse01); }
    float getMacroPulse() const noexcept        { return macroPulse; }

    static constexpr const char* kMacroProp = "isZapMacro";
    static constexpr const char* kMiniProp  = "isMiniKnob";

private:
    void drawHeroMacroKnob (juce::Graphics& g,
                            juce::Rectangle<float> bounds,
                            float pos,
                            float startAngle,
                            float endAngle);

    void drawStandardKnob (juce::Graphics& g,
                           juce::Rectangle<float> bounds,
                           float pos,
                           float startAngle,
                           float endAngle,
                           bool isMini);

    float macroPulse = 0.0f;
};

} // namespace zapfx
