#include "ParameterValueLabel.h"

#include <cerrno>
#include <cmath>
#include <cstdlib>

namespace electronica
{
namespace
{
    juce::String formatDecibels (float value)
    {
        return juce::String (value > 0.0f ? "+" : "") + juce::String (value, 1) + " dB";
    }

    juce::String formatPercent (float value)
    {
        return juce::String (juce::roundToInt (juce::jlimit (0.0f, 1.0f, value) * 100.0f)) + "%";
    }

    juce::String formatInteger (float value)
    {
        return juce::String (juce::roundToInt (value));
    }
}

ParameterValueLabel::ParameterValueLabel()
{
    const auto& c = palette();

    setEditable (true, true, false);
    setJustificationType (juce::Justification::centred);
    setFont (type::value());
    setColour (juce::Label::textColourId, c.textPrimary);
    setColour (juce::Label::backgroundColourId, c.valueBox);
    setColour (juce::Label::outlineColourId, c.border);
    setColour (juce::Label::textWhenEditingColourId, c.textPrimary);
    setColour (juce::Label::backgroundWhenEditingColourId, c.valueBox);

    onTextChange = [this] { commit(); };
}

void ParameterValueLabel::attachTo (juce::AudioProcessorValueTreeState& state,
                                    const juce::String& parameterId,
                                    ValueFormat format)
{
    apvts = &state;
    parameter = parameterId;
    valueFormat = format;
    refresh();
}

void ParameterValueLabel::refresh()
{
    if (apvts == nullptr || isBeingEdited())
        return;

    const juce::ScopedValueSetter<bool> guard (updating, true);
    setText (formatted(), juce::dontSendNotification);
}

void ParameterValueLabel::commit()
{
    // Ignore the text change we caused ourselves in refresh().
    if (updating || apvts == nullptr)
        return;

    float value = 0.0f;

    if (! parse (getText(), value))
    {
        refresh();
        return;
    }

    if (auto* target = apvts->getParameter (parameter))
    {
        const auto& range = target->getNormalisableRange();
        value = juce::jlimit (range.start, range.end, value);
        target->beginChangeGesture();
        target->setValueNotifyingHost (target->convertTo0to1 (value));
        target->endChangeGesture();
    }

    refresh();
}

juce::String ParameterValueLabel::formatted() const
{
    auto value = 0.0f;

    if (apvts != nullptr)
        if (auto* raw = apvts->getRawParameterValue (parameter))
            value = raw->load (std::memory_order_relaxed);

    switch (valueFormat)
    {
        case ValueFormat::decibels: return formatDecibels (value);
        case ValueFormat::percent:  return formatPercent (value);
        case ValueFormat::integer:  return formatInteger (value);
    }

    return {};
}

bool ParameterValueLabel::parse (const juce::String& text, float& value) const
{
    auto cleaned = text.trim().toLowerCase();
    cleaned = cleaned.replace ("db", "");
    cleaned = cleaned.replace ("%", "");
    cleaned = cleaned.removeCharacters (" \t\r\n");

    if (cleaned.isEmpty())
        return false;

    const auto raw = cleaned.toStdString();
    char* end = nullptr;
    errno = 0;
    const auto parsed = std::strtof (raw.c_str(), &end);

    if (end == raw.c_str() || *end != '\0' || errno == ERANGE || ! std::isfinite (parsed))
        return false;

    switch (valueFormat)
    {
        case ValueFormat::decibels: value = parsed; break;
        case ValueFormat::percent:  value = parsed / 100.0f; break;
        case ValueFormat::integer:  value = static_cast<float> (juce::roundToInt (parsed)); break;
    }

    return true;
}

} // namespace electronica
