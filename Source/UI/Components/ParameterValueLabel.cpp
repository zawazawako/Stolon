#include "ParameterValueLabel.h"

#include <cerrno>
#include <cmath>
#include <cstdlib>

namespace electronica
{
namespace
{
    // 形式ごとの数値の文字列。percent は 1.0 を 100% で表す
    juce::String formatDecibels (float value)
    {
        if (std::abs (value) < 0.05f)
            return "0.0 dB";

        return juce::String (value > 0.0f ? "+" : "") + juce::String (value, 1) + " dB";
    }

    juce::String formatPercent (float value)
    {
        return juce::String (juce::roundToInt (juce::jlimit (-1.0f, 1.0f, value) * 100.0f)) + "%";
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
    // クリックで入力できる。フォーカスが外れたら確定する
    setEditable (true, true, false);
    setMouseCursor (juce::MouseCursor::IBeamCursor);
    onTextChange = [this] { commit(); };
}

void ParameterValueLabel::attachTo (juce::AudioProcessorValueTreeState& state,
                                    const juce::String& parameterId,
                                    ValueFormat format)
{
    parameter = state.getParameter (parameterId);
    rawValue = state.getRawParameterValue (parameterId);
    jassert (parameter != nullptr && rawValue != nullptr);
    valueFormat = format;
    refresh();
}

void ParameterValueLabel::setCustomFormat (std::function<juce::String (float)> format,
                                           std::function<bool (const juce::String&, float&)> parseText)
{
    customFormat = std::move (format);
    customParse = std::move (parseText);
    shownValue = std::numeric_limits<float>::quiet_NaN();
    refresh();
}

void ParameterValueLabel::attachToManual (std::function<juce::String()> read, std::function<void (float)> write)
{
    manualRead = std::move (read);
    manualWrite = std::move (write);
    refresh();
}

void ParameterValueLabel::setTextStyle (const juce::Font& newFont, int baselineY, juce::Justification newJustification)
{
    setFont (newFont);
    setJustificationType (newJustification);
    baseline = baselineY;
}

// 今の値を表示する
void ParameterValueLabel::refresh()
{
    if (isBeingEdited())
        return;

    if (manualRead)
    {
        setText (manualRead(), juce::dontSendNotification);
        return;
    }

    if (rawValue == nullptr)
        return;

    const auto value = rawValue->load (std::memory_order_relaxed);

    if (juce::exactlyEqual (value, shownValue))
        return;

    shownValue = value;
    setText (format (value), juce::dontSendNotification);
}

// 打ち込んだ値を書き込む。読めない文字列なら元の表示に戻す
void ParameterValueLabel::commit()
{
    float value = 0.0f;

    if (parse (getText(), value))
    {
        if (manualWrite)
        {
            manualWrite (value);
        }
        else if (parameter != nullptr)
        {
            // 範囲に収めて書き込み、ホストに 1 回の操作として伝える
            const auto& range = parameter->getNormalisableRange();
            value = juce::jlimit (range.start, range.end, value);
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
            parameter->endChangeGesture();
        }
    }

    shownValue = std::numeric_limits<float>::quiet_NaN();
    refresh();
}

juce::String ParameterValueLabel::format (float value) const
{
    if (customFormat)
        return customFormat (value);

    switch (valueFormat)
    {
        case ValueFormat::decibels: return formatDecibels (value);
        case ValueFormat::percent:  return formatPercent (value);
        case ValueFormat::integer:  return juce::String (juce::roundToInt (value));
    }

    return {};
}

// 打ち込んだ文字列を数値にする。単位 (dB, %) と空白は無視し、数値として読めなければ false
bool ParameterValueLabel::parse (const juce::String& text, float& value) const
{
    if (customParse)
        return customParse (text, value);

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
        case ValueFormat::integer:  value = static_cast<float> (juce::roundToInt (parsed)); break;
    }

    return true;
}

// 入力欄の文字を、普段の表示と同じ揃え方にする
void ParameterValueLabel::editorShown (juce::TextEditor* textEditor)
{
    textEditor->setIndents (textEditor->getLeftIndent(), 0);
    textEditor->setJustification (getJustificationType().getOnlyHorizontalFlags() | juce::Justification::verticallyCentred);
    textEditor->setBorder (juce::BorderSize<int> (1, 2, 1, 2));
}

void ParameterValueLabel::paint (juce::Graphics& g)
{
    if (isBeingEdited())
        return;

    const auto& c = palette();
    const auto width = static_cast<float> (getWidth());
    const auto align = getJustificationType();
    const auto x = align.testFlags (juce::Justification::right) ? width
                 : align.testFlags (juce::Justification::horizontallyCentred) ? width * 0.5f
                                                                             : 0.0f;

    g.setColour (isEnabled() ? c.ink : c.muted);
    type::draw (g, getFont(), getText(), x, baseline, align);
}

} // namespace electronica
