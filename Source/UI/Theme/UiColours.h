#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace electronica
{
// UI の配色。部品は色を直接書かずにここから読む。
// 背景は淡い青灰色で、アクセントは彩度の低い青緑。アクセントは値と状態を示すときだけ使う
struct Palette
{
    juce::Colour background;     // ウィンドウの背景
    juce::Colour panel;          // パネルの塗り
    juce::Colour panelTint;      // パネルの中のグループの塗り (Character)
    juce::Colour border;         // 1px の区切り線
    juce::Colour borderStrong;   // 操作できる部品の枠

    juce::Colour textPrimary;    // 値、製品名、部品の文字
    juce::Colour textSecondary;  // 見出し、パネルの題、単位
    juce::Colour textDisabled;   // 無効な部品の文字

    juce::Colour accent;         // ノブの値の弧、塗り、オンの状態
    juce::Colour accentStrong;   // マウスが乗ったとき、フォーカス、押したとき
    juce::Colour accentSoft;     // 背景の装飾、選択の背景

    juce::Colour controlTrack;   // スライダーと弧の値のない部分
    juce::Colour knobBody;       // ノブの盤面とスライダーのつまみ
    juce::Colour valueBox;       // 数値を入力できる欄

    juce::Colour keyWhite;       // 白鍵
    juce::Colour keyBlack;       // 黒鍵

    juce::Colour warning;        // メーターの上から 2〜3 番目
    juce::Colour danger;         // PANIC の文字、CLIP、メーターの一番上
    juce::Colour dangerSoft;     // PANIC の塗り
};

// 既定の配色
inline Palette defaultPalette()
{
    Palette p;
    p.background    = juce::Colour (0xfff0f4f4);
    p.panel         = juce::Colour (0xfff6f9f9);
    p.panelTint     = juce::Colour (0xffe8efef);
    p.border        = juce::Colour (0xffc3d0d3);
    p.borderStrong  = juce::Colour (0xff93a8ad);

    p.textPrimary   = juce::Colour (0xff17303f);
    p.textSecondary = juce::Colour (0xff5d7180);
    p.textDisabled  = juce::Colour (0xff9aa8b0);

    p.accent        = juce::Colour (0xff6ca4ab);
    p.accentStrong  = juce::Colour (0xff548b93);
    p.accentSoft    = juce::Colour (0xffc9dcdd);

    p.controlTrack  = juce::Colour (0xffd7dfdf);
    p.knobBody      = juce::Colour (0xfff3f7f7);
    p.valueBox      = juce::Colour (0xffe9efef);

    p.keyWhite      = juce::Colour (0xffeef3f4);
    p.keyBlack      = juce::Colour (0xff3d4c55);

    p.warning       = juce::Colour (0xffc59a5e);
    // PANIC の塗りの上でも文字が読める濃さ
    p.danger        = juce::Colour (0xff8a4b42);
    p.dangerSoft    = juce::Colour (0xffe4d0cb);
    return p;
}

namespace detail
{
    inline Palette& activePalette()
    {
        static Palette instance = defaultPalette();
        return instance;
    }
}

// 今の配色。paint() から呼ぶのでコピーせず参照を返す
inline const Palette& palette() noexcept { return detail::activePalette(); }

// 配色を差し替える。スレッドセーフではないので、エディタを作る前に呼ぶ
inline void setPalette (const Palette& p) { detail::activePalette() = p; }

} // namespace electronica
