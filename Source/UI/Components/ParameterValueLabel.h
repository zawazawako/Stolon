#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 数値の表示の形式
enum class ValueFormat
{
    decibels,
    percent
};

// スライダーをダブルクリックするとパラメータの既定値に戻るようにする。ParameterKnob と ParameterSlider が使う
void resetToDefaultOnDoubleClick (juce::Slider& slider,
                                  juce::AudioProcessorValueTreeState& state,
                                  const juce::String& parameterId);

// パラメータの値を表示し、打ち込んだ値をパラメータに書き込む欄。
// 表示はエディタのタイマーが refresh() で更新する。入力中は更新しない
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterValueLabel)
};
} // namespace electronica
