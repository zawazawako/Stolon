#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// Toggle bound to an APVTS parameter. Knows its own natural width, so a header
// row can align several toggles to their glyph edges without the layout code
// re-deriving the LookAndFeel tick metrics.
class ParameterToggle final : public juce::ToggleButton
{
public:
    explicit ParameterToggle (const juce::String& text) : juce::ToggleButton (text) {}

    void attachTo (juce::AudioProcessorValueTreeState& state, const juce::String& parameterId)
    {
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, parameterId, *this);
    }

    // Width at which the text ends exactly at the right edge.
    int intrinsicWidth (int height) const
    {
        const auto fontHeight = juce::jmin (14.0f, static_cast<float> (height) * 0.72f);
        const auto tick = ElectronicaLookAndFeel::toggleTickWidth (fontHeight);
        const auto font = juce::Font { juce::FontOptions { fontHeight } };
        return juce::roundToInt (tick) + ElectronicaLookAndFeel::toggleTextGap
             + type::widthOf (font, getButtonText()) + 2;
    }

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterToggle)
};
} // namespace electronica
