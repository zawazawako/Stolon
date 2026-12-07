#pragma once

#include "../Theme/UiColours.h"
#include "../Theme/UiMetrics.h"
#include "../Theme/UiTypography.h"

namespace electronica
{
// 部品の描き方。平らな淡い面と細い枠で描き、立体感や影は付けない
class ElectronicaLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    ElectronicaLookAndFeel();

    // チェックボックスの文字の高さ、四角の大きさ、文字までの間隔。ParameterToggle が幅を求めるのにも使う
    static float toggleFontHeight (int buttonHeight) noexcept
    {
        return juce::jmin (14.0f, static_cast<float> (buttonHeight) * 0.72f);
    }

    static float toggleTickWidth (float fontHeight) noexcept { return fontHeight * 1.05f; }
    static constexpr int toggleTextGap = 9;

    // JUCE の描画関数の差し替え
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
