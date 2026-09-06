#pragma once

#include "ParameterValueLabel.h"

namespace electronica
{
// One horizontal row: caption, linear slider, editable readout. Used for the
// header gain controls, where a knob would cost more height than it earns.
class ParameterSlider final : public juce::Component
{
public:
    ParameterSlider (juce::AudioProcessorValueTreeState& state,
                     const juce::String& parameterId,
                     const juce::String& caption,
                     ValueFormat format);

    void setCaptionWidth (int width);
    void setValueWidth (int width);
    void refresh() { value.refresh(); }

    juce::Slider& getSlider() noexcept { return bar; }

    void resized() override;

private:
    juce::Label captionLabel;
    juce::Slider bar;
    ParameterValueLabel value;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    int captionWidth = 78;
    int valueWidth = 72;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterSlider)
};
} // namespace electronica
