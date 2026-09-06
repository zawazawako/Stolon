#pragma once

#include "ParameterValueLabel.h"

namespace electronica
{
// Caption, rotary dial and editable readout as one unit, bound to an APVTS
// parameter. Size hierarchy is expressed by the bounds the parent gives it plus
// an optional inset, so a supporting control can read as smaller without any
// change to its drawing code (design spec section 8.1).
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
