#pragma once

#include "ParameterValueLabel.h"

namespace electronica
{
// 見出し、ノブ、数値の欄をまとめた部品。パラメータにつなぐ。
// ノブの大きさは親が渡す領域で決まり、setKnobInset で小さくできる
class ParameterKnob final : public juce::Component
{
public:
    ParameterKnob (juce::AudioProcessorValueTreeState& state,
                   const juce::String& parameterId,
                   const juce::String& caption,
                   ValueFormat format);

    void setKnobInset (int inset);
    void refresh() { value.refresh(); }

    juce::Slider& getSlider() noexcept { return dial; }

    void resized() override;

private:
    juce::Label captionLabel;
    juce::Slider dial;
    ParameterValueLabel value;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    int knobInset = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterKnob)
};
} // namespace electronica
