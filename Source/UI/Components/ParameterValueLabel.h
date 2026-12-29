#pragma once

#include <functional>
#include <limits>

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 数値の表示の形式
enum class ValueFormat
{
    decibels,
    percent,
    integer
};

// スライダーをダブルクリックするとパラメータの既定値に戻るようにする。ParameterKnob と ParameterSlider が使う
void resetToDefaultOnDoubleClick (juce::Slider& slider,
                                  juce::AudioProcessorValueTreeState& state,
                                  const juce::String& parameterId);

// パラメータの値を表示し、打ち込んだ値をパラメータに書き込む欄。普段は文字だけで、入力中だけ枠を出す。
// 表示はエディタのタイマーが refresh() で更新する。入力中は更新しない
class ParameterValueLabel final : public juce::Label
{
public:
    ParameterValueLabel();

    void attachTo (juce::AudioProcessorValueTreeState& state,
                   const juce::String& parameterId,
                   ValueFormat format);

    // 決まった形式で表せない値の、表示と読み取り。parse は読めない文字列なら false を返す
    void setCustomFormat (std::function<juce::String (float)> format,
                          std::function<bool (const juce::String&, float&)> parse);

    // 1 つのパラメータに対応しない値(2 つのパラメータを動かすノブなど)の、読み出しと書き込み
    void attachToManual (std::function<juce::String()> read, std::function<void (float)> write);

    // 文字の書式と基準線の高さ
    void setTextStyle (const juce::Font& newFont, int baselineY, juce::Justification newJustification);

    void refresh();

    void paint (juce::Graphics&) override;

private:
    void editorShown (juce::TextEditor*) override;
    void commit();
    juce::String format (float value) const;
    bool parse (const juce::String& text, float& value) const;

    const std::atomic<float>* rawValue = nullptr;
    juce::RangedAudioParameter* parameter = nullptr;
    ValueFormat valueFormat = ValueFormat::percent;
    float shownValue = std::numeric_limits<float>::quiet_NaN(); // 表示中の値。同じなら文字列を作り直さない

    std::function<juce::String (float)> customFormat;
    std::function<bool (const juce::String&, float&)> customParse;
    std::function<juce::String()> manualRead;
    std::function<void (float)> manualWrite;

    int baseline = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterValueLabel)
};
} // namespace electronica
