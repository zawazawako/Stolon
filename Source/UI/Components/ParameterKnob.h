#pragma once

#include "ParameterValueLabel.h"

namespace electronica
{
// 見出し、ノブ、数値の欄をまとめた部品。パラメータにつなぐ。
// ノブの大きさは親が渡す領域で決まる
class ParameterKnob final : public juce::Component
{
public:
    ParameterKnob (juce::AudioProcessorValueTreeState& state,
                   const juce::String& parameterId,
                   const juce::String& caption,
                   ValueFormat format);

    void refresh() { value.refresh(); }

    void resized() override;

private:
    juce::Label captionLabel;
    juce::Slider dial;
    ParameterValueLabel value;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterKnob)
};
} // namespace electronica
