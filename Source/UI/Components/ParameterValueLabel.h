#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
enum class ValueFormat
{
    decibels,
    percent,
    integer
};

// Editable readout for one APVTS parameter. Owns the formatting, the parsing
// and the gesture, so a product editor never repeats that logic per control.
// Refreshed from the editor timer; skips itself while the user is typing.
class ParameterValueLabel final : public juce::Label
{
public:
    ParameterValueLabel();

    void attachTo (juce::AudioProcessorValueTreeState& state,
                   const juce::String& parameterId,
                   ValueFormat format);

    void refresh();

private:
    void commit();
    juce::String formatted() const;
    bool parse (const juce::String& text, float& value) const;

    juce::AudioProcessorValueTreeState* apvts = nullptr;
    juce::String parameter;
    ValueFormat valueFormat = ValueFormat::percent;
    bool updating = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterValueLabel)
};
} // namespace electronica
