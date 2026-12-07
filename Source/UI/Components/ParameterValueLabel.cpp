#include "ParameterValueLabel.h"

#include <cerrno>
#include <cmath>
#include <cstdlib>

namespace electronica
{
namespace
{
    // 形式ごとの数値の文字列。percent は 0..1 の値を 0〜100% で表す
    juce::String formatDecibels (float value)
    {
        return juce::String (value > 0.0f ? "+" : "") + juce::String (value, 1) + " dB";
    }

    juce::String formatPercent (float value)
    {
        return juce::String (juce::roundToInt (juce::jlimit (0.0f, 1.0f, value) * 100.0f)) + "%";
    }
}

void resetToDefaultOnDoubleClick (juce::Slider& slider,
                                  juce::AudioProcessorValueTreeState& state,
                                  const juce::String& parameterId)
{
    if (auto* parameter = state.getParameter (parameterId))
        slider.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
}

ParameterValueLabel::ParameterValueLabel()
{
    const auto& c = palette();

    // クリックで入力できる。フォーカスが外れたら確定する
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

// パラメータの今の値を表示する
void ParameterValueLabel::refresh()
{
    if (apvts == nullptr || isBeingEdited())
        return;

    setText (formatted(), juce::dontSendNotification);
}

// 打ち込んだ値をパラメータに書き込む。読めない文字列なら元の表示に戻す
void ParameterValueLabel::commit()
{
    if (apvts == nullptr)
        return;

    float value = 0.0f;

    if (! parse (getText(), value))
    {
        refresh();
        return;
    }

    // 範囲に収めて書き込み、ホストに 1 回の操作として伝える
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

// パラメータの値を表示の形式の文字列にする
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
    }

    return {};
}

// 打ち込んだ文字列を数値にする。単位 (dB, %) と空白は無視し、数値として読めなければ false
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

    // パラメータの単位に直す
    switch (valueFormat)
    {
        case ValueFormat::decibels: value = parsed; break;
        case ValueFormat::percent:  value = parsed / 100.0f; break;
    }

    return true;
}

} // namespace electronica
