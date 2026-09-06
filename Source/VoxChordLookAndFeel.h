#pragma once

#include <juce_gui_basics/juce_gui_basics.h>


namespace voxchord
{
// Central palette + metrics: the single source of truth for the editor and the
// LookAndFeel, so colours and radii stay consistent across every control
// (vst-ui ui-quality-guide.md section 4/5).
namespace ui
{
    inline juce::Colour background()    { return juce::Colour::fromRGB (143, 154, 164); }
    inline juce::Colour backgroundTop() { return juce::Colour::fromRGB (143, 154, 164); }
    inline juce::Colour panel()         { return juce::Colour::fromRGB (181, 190, 198); }
    inline juce::Colour panelRecessed() { return juce::Colour::fromRGB (168, 180, 190); }
    inline juce::Colour well()          { return juce::Colour::fromRGB (197, 206, 213); }
    inline juce::Colour knobFace()      { return juce::Colour::fromRGB (206, 215, 221); }
    inline juce::Colour trackNeutral()  { return juce::Colour::fromRGB (119, 136, 149); }
    inline juce::Colour accent()        { return juce::Colour::fromRGB (58, 152, 195); }
    inline juce::Colour danger()        { return juce::Colour::fromRGB (128, 30, 42); }
    inline juce::Colour textHigh()      { return juce::Colour::fromRGB (25, 35, 43); }
    inline juce::Colour textMid()       { return juce::Colour::fromRGB (37, 49, 59); }
    inline juce::Colour textLow()       { return juce::Colour::fromRGB (34, 47, 57); }
    inline juce::Colour hairline()      { return juce::Colour::fromRGB (115, 132, 145); }

    constexpr float cardCornerRadius = 3.0f;
    constexpr float controlCornerRadius = 3.0f;
} // namespace ui

// Custom LookAndFeel: mid-grey instrument faces, fine outlines and sky-blue
// value indicators. Controls retain their existing bounds and interaction.
// Toggle-button metrics intentionally match LookAndFeel_V4 (tick = font * 1.1,
// text offset +10) because the header layout math relies on them.
class VoxChordLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    VoxChordLookAndFeel();

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override;

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle style, juce::Slider& slider) override;

    void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox& box) override;

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

};

} // namespace voxchord
