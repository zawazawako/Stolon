#pragma once

#include "../Theme/UiMetrics.h"

namespace voxchord
{
// エディタの配置の寸法
struct StolonLayout
{
    // ウィンドウ。幅は Harmony の 4 列で決まり、高さは 3 段に要る分だけ
    static constexpr int windowWidth  = 960;
    static constexpr int windowHeight = 588;

    // 段の高さ。Harmony の段は残りの高さを使う
    static constexpr int headerHeight = 104;
    static constexpr int bottomHeight = 164;

    // ヘッダーの列の幅。ゲインの列は残りの幅を使う
    static constexpr int identityWidth = 214;   // 製品名
    static constexpr int toggleWidth   = 206;   // Auto Tune と Mono Out
    static constexpr int utilityWidth  = 152;   // 入力の選択と PANIC
    static constexpr int headerRowHeight = 28;

    // ゲインのスライダーの見出しと数値の幅
    static constexpr int gainCaptionWidth = 78;
    static constexpr int gainValueWidth   = 72;

    // 下段の Level パネルの幅。MIDI パネルは残りの幅を使う
    static constexpr int levelWidth = 292;

    // Harmony の列: Voices と Glide、Character、Spread、Dry/Wet
    static constexpr int selectorColumnWidth = 130;
    static constexpr int characterWidth      = 290;
    static constexpr int spreadWidth         = 216;
    static constexpr int dryWetWidth         = 216;
    static constexpr int knobRowHeight       = 200;
    static constexpr int selectorBoxWidth    = 120;

    // Spread と Dry/Wet は演奏中によく触るので同じ大きさにする。
    // Amount だけ小さいのは Character のグループの中に入るため

    // 製品名の横のマーク
    static constexpr int glyphWidth  = 74;
    static constexpr int glyphHeight = 26;
};
} // namespace voxchord
