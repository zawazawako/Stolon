#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace electronica
{
// UI の配色。部品は色を直接書かずにここから読む。
// 無彩色は両製品で同じで、製品ごとに変わるのは accent と accentFill だけ
struct Palette
{
    juce::Colour ink;          // 見出し、値、選択中の文字
    juce::Colour sub;          // 部品の名前、選んでいない文字、目盛り
    juce::Colour muted;        // 使えない部品
    juce::Colour line;         // 1px の区切り線と部品の枠
    juce::Colour lineSoft;     // 使えない部品の枠と、白鍵の境目
    juce::Colour lens;         // ノブの盤面
    juce::Colour paper;        // 開いたメニューや入力中の欄など、霧の上に重なる不透明な面

    juce::Colour utility;      // ヘッダーの設定。製品色は演奏に使う部分とマークにだけ使う
    juce::Colour utilityFill;  // ヘッダーの選択中とオンの面
    juce::Colour quietFill;    // 使えない選択肢のうち、最後に選んだもの

    juce::Colour warning;      // メーターの -6 dB より上
    juce::Colour danger;       // Panic と Clip
    juce::Colour dangerFill;   // Panic の面

    juce::Colour accent;       // 製品色。値の弧、つまみ、選択中の枠
    juce::Colour accentFill;   // 選択中とオンの面
};

// 共通の無彩色に製品色を足して配色を作る
inline Palette makePalette (juce::Colour accent, juce::Colour accentFill)
{
    const juce::Colour ink { 0xff13181c };
    const juce::Colour utility { 0xff2c353b };

    Palette p;
    p.ink         = ink;
    p.sub         = juce::Colour (0xff3e464c);
    p.muted       = juce::Colour (0xff6b747b);
    p.line        = ink.withAlpha (0.27f);
    p.lineSoft    = ink.withAlpha (0.14f);
    p.lens        = juce::Colours::white.withAlpha (0.60f);
    p.paper       = juce::Colour (0xfff6f7f9);

    p.utility     = utility;
    p.utilityFill = utility.withAlpha (0.15f);
    p.quietFill   = ink.withAlpha (0.05f);

    p.warning     = juce::Colour (0xffb0731c);
    p.danger      = juce::Colour (0xff982620);
    p.dangerFill  = juce::Colour (0xffa62d26).withAlpha (0.07f);

    p.accent      = accent;
    p.accentFill  = accentFill;
    return p;
}

// 今の製品の配色。定義は製品ごとの *Palette.cpp にある
const Palette& palette() noexcept;

} // namespace electronica
