#pragma once

#include <juce_gui_basics/juce_gui_basics.h>


namespace voxchord
{
// Central palette + metrics: the single source of truth for the editor and the
// LookAndFeel, so colours and radii stay consistent across every control
// (vst-ui ui-quality-guide.md section 4/5).
namespace ui
{
    inline juce::Colour background()    { return juce::Colour::fromRGB (244, 246, 247); }
    inline juce::Colour backgroundTop() { return juce::Colour::fromRGB (244, 246, 247); }
    inline juce::Colour panel()         { return juce::Colour::fromRGB (255, 255, 255); }
    inline juce::Colour panelRecessed() { return juce::Colour::fromRGB (248, 249, 250); }
    inline juce::Colour well()          { return juce::Colour::fromRGB (239, 242, 244); }
    inline juce::Colour knobFace()      { return juce::Colour::fromRGB (255, 255, 255); }
    inline juce::Colour trackNeutral()  { return juce::Colour::fromRGB (205, 213, 218); }
    inline juce::Colour accent()        { return juce::Colour::fromRGB (83, 174, 211); }
    inline juce::Colour danger()        { return juce::Colour::fromRGB (185, 61, 62); }
    inline juce::Colour textHigh()      { return juce::Colour::fromRGB (25, 35, 43); }
    inline juce::Colour textMid()       { return juce::Colour::fromRGB (55, 69, 79); }
    inline juce::Colour textLow()       { return juce::Colour::fromRGB (82, 97, 107); }
    inline juce::Colour hairline()      { return juce::Colour::fromRGB (205, 213, 218); }

    constexpr float cardCornerRadius = 3.0f;
    constexpr float controlCornerRadius = 3.0f;
} // namespace ui

// Custom LookAndFeel: white instrument faces, fine outlines and sky-blue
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
