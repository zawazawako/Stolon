#pragma once

#include "ParameterValueLabel.h"

namespace electronica
{
// ゲインのスライダー。上の行の左に名前、右に数値、その下に細い線と縦のつまみ。0 dB からの差を太い線で示す
class ParameterSlider final : public juce::Component
{
public:
    ParameterSlider (juce::AudioProcessorValueTreeState& state,
                     const juce::String& parameterId,
                     const juce::String& caption);

    // つまみと線の色。既定は製品色
    void setAccentColour (juce::Colour colour) { bar.setColour (juce::Slider::thumbColourId, colour); }

    // 線の左端 x、名前の行の上端 y、線の長さで配置する
    void placeAt (int x, int y, int trackWidth);
    void refresh() { value.refresh(); }

    void paint (juce::Graphics&) override;

private:
    struct Bar final : juce::Slider
    {
        Bar();
        void paint (juce::Graphics&) override;
    };

    juce::String captionText;
    juce::Font captionFont;
    Bar bar;
    ParameterValueLabel value;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterSlider)
};
} // namespace electronica
