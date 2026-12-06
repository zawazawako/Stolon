#include "ParameterSlider.h"

namespace electronica
{
ParameterSlider::ParameterSlider (juce::AudioProcessorValueTreeState& state,
                                  const juce::String& parameterId,
                                  const juce::String& caption,
                                  ValueFormat format)
{
    const auto& c = palette();

    captionLabel.setText (caption, juce::dontSendNotification);
    captionLabel.setJustificationType (juce::Justification::centredLeft);
    captionLabel.setFont (type::caption());
    captionLabel.setColour (juce::Label::textColourId, c.textSecondary);
    addAndMakeVisible (captionLabel);

    bar.setSliderStyle (juce::Slider::LinearHorizontal);
    bar.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible (bar);

    value.attachTo (state, parameterId, format);
    addAndMakeVisible (value);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, parameterId, bar);

    // ダブルクリックで既定値に戻す
    if (auto* parameter = state.getParameter (parameterId))
        bar.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
}

void ParameterSlider::setCaptionWidth (int width)
{
    captionWidth = width;
    resized();
}

void ParameterSlider::setValueWidth (int width)
{
    valueWidth = width;
    resized();
}

// 左に見出し、右に数値の欄、間にスライダーを置く
void ParameterSlider::resized()
{
    auto area = getLocalBounds();
    captionLabel.setBounds (area.removeFromLeft (captionWidth));
    value.setBounds (area.removeFromRight (valueWidth).reduced (0, 2));
    bar.setBounds (area.reduced (6, 0));
}

} // namespace electronica
