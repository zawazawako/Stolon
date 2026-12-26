#pragma once

#include "Dial.h"
#include "ParameterValueLabel.h"

namespace electronica
{
// 部品の名前、ノブ、数値をまとめた部品。配置は placeAt で、ノブの中心と直径を指定する
class ParameterKnob final : public juce::Component
{
public:
    // 1 つのパラメータにつなぐノブ
    ParameterKnob (juce::AudioProcessorValueTreeState& state,
                   const juce::String& parameterId,
                   const juce::String& caption,
                   ValueFormat format);

    // どのパラメータにもつながない 0..1 のノブ。getSlider() と getValueLabel() で動きを決める
    explicit ParameterKnob (const juce::String& caption);

    void placeAt (juce::Point<int> dialCentre, int dialDiameter);
    void refresh() { value.refresh(); }

    Dial& getSlider() noexcept { return dial; }
    ParameterValueLabel& getValueLabel() noexcept { return value; }

    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }

private:
    juce::String captionText;
    juce::Font captionFont;
    int captionBaseline = 0;

    Dial dial;
    ParameterValueLabel value;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterKnob)
};
} // namespace electronica
