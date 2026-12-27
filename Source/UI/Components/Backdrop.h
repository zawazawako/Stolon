#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 動かない背景。霧の画像の上に、区切り線・見出し・製品名などを重ねて 1 枚の画像にしておく。
// Component ではなく、エディタの paint() から呼ぶ。作り直すのは内容か、大きさか、画面の倍率が変わったときだけ
class Backdrop
{
public:
    Backdrop();

    // 霧の上に描く内容。変わったら invalidate() を呼ぶ
    std::function<void (juce::Graphics&)> drawContent;
    void invalidate() { rendered = {}; }

    // bounds は左上が (0, 0) の、エディタ全体の領域
    void paint (juce::Graphics&, juce::Rectangle<int> bounds);

private:
    void render (juce::Rectangle<int> bounds, float scale);

    juce::Image haze;
    juce::Image rendered;
    juce::Rectangle<int> renderedBounds;
    float renderedScale = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Backdrop)
};
} // namespace electronica
