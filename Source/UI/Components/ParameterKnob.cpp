#include "ParameterKnob.h"

namespace electronica
{
ParameterKnob::ParameterKnob (juce::AudioProcessorValueTreeState& state,
                              const juce::String& parameterId,
                              const juce::String& caption,
                              ValueFormat format)
{
    const auto& c = palette();

    captionLabel.setText (caption, juce::dontSendNotification);
    captionLabel.setJustificationType (juce::Justification::centred);
    captionLabel.setFont (type::caption());
    captionLabel.setColour (juce::Label::textColourId, c.textSecondary);
    addAndMakeVisible (captionLabel);

    dial.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    dial.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible (dial);

    value.attachTo (state, parameterId, format);
    addAndMakeVisible (value);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, parameterId, dial);
    resetToDefaultOnDoubleClick (dial, state, parameterId);
}

// 上に見出し、下に数値の欄、間の正方形にノブを置く
void ParameterKnob::resized()
{
    auto area = getLocalBounds();
    captionLabel.setBounds (area.removeFromTop (Metrics::captionHeight));
    value.setBounds (area.removeFromBottom (Metrics::valueHeight).withSizeKeepingCentre (74, Metrics::valueHeight));

    area = area.reduced (0, 4);
    const int size = juce::jmax (24, juce::jmin (area.getWidth(), area.getHeight()));
    dial.setBounds (area.withSizeKeepingCentre (size, size));
}

} // namespace electronica
