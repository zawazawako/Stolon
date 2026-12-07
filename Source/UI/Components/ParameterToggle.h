#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// パラメータにつなぐチェックボックス
class ParameterToggle final : public juce::ToggleButton
{
public:
    explicit ParameterToggle (const juce::String& text) : juce::ToggleButton (text) {}

    void attachTo (juce::AudioProcessorValueTreeState& state, const juce::String& parameterId)
    {
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, parameterId, *this);
    }

    // 文字の終わりがちょうど右端になる幅。文字とチェックの寸法は LookAndFeel の描画と同じ関数で求める
    int intrinsicWidth (int height) const
    {
        const float fontHeight = ElectronicaLookAndFeel::toggleFontHeight (height);
        const float tick = ElectronicaLookAndFeel::toggleTickWidth (fontHeight);
        const auto font = juce::Font { juce::FontOptions { fontHeight } };
        return juce::roundToInt (tick) + ElectronicaLookAndFeel::toggleTextGap
             + type::widthOf (font, getButtonText()) + 2;
    }

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterToggle)
};
} // namespace electronica
