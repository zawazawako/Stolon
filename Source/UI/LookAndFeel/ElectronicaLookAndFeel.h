#pragma once

#include "../Theme/UiColours.h"
#include "../Theme/UiMetrics.h"
#include "../Theme/UiTypography.h"

namespace electronica
{
// Series-wide LookAndFeel: flat pale surfaces, hairline outlines, a single
// low-saturation accent that only ever marks value or state. No bevels, no
// gradients on controls, no shadows, no glow (design spec sections 7 and 8).
class ElectronicaLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    ElectronicaLookAndFeel();

    // Tick box geometry, shared with ParameterToggle so a toggle can be sized
    // to end exactly at the last glyph of its text.
    static float toggleTickWidth (float fontHeight) noexcept { return fontHeight * 1.05f; }
    static constexpr int toggleTextGap = 9;

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox&) override;

    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                           bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getLabelFont (juce::Label&) override;

    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
};
} // namespace electronica
