#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace electronica
{
// 埋め込みの書体 IBM Plex Sans JP(欧文)。LookAndFeel が 1 つ持ち、最後のエディタが閉じたら手放す
struct Typefaces
{
    Typefaces();

    juce::Typeface::Ptr light, regular, medium;
};

// 文字の書式。大きさは em の高さ(px)で指定する。
// 太さは、見出し・値・選択中が medium、部品の名前と選んでいない文字が regular、製品名だけ light
namespace type
{
    juce::Font light (float size, float tracking = 0.0f);
    juce::Font regular (float size, float tracking = 0.0f);
    juce::Font medium (float size, float tracking = 0.0f);

    // 文字の基準線を baseline に合わせて 1 行で書く。x は、左揃えなら左端、中央揃えなら中央、右揃えなら右端
    void draw (juce::Graphics&, const juce::Font&, const juce::String& text,
               float x, int baseline, juce::Justification = juce::Justification::left);

    // text を font で書いたときの幅
    float widthOf (const juce::Font&, const juce::String& text);
} // namespace type
} // namespace electronica
