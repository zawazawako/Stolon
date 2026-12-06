#pragma once

namespace electronica
{
// 余白、角の丸み、線の太さ。配置のコードは数値を直接書かずにここから読む
struct Metrics
{
    static constexpr int   outerMargin   = 18;  // ウィンドウの縁からパネルまで
    static constexpr int   panelGap      = 12;  // パネルどうしの間隔。パネル内の上下の余白にも使う
    static constexpr int   innerPadding  = 18;  // パネル内の左右の余白

    static constexpr float panelRadius   = 6.0f;
    static constexpr float controlRadius = 4.0f;
    static constexpr float borderWidth   = 1.0f;

    // 題のあるパネルで題のために空ける高さ
    static constexpr int   sectionTitleHeight = 30;

    static constexpr int   captionHeight = 20;  // 部品の見出し
    static constexpr int   valueHeight   = 22;  // 数値の欄
    static constexpr int   controlHeight = 28;  // ドロップダウンなどの部品
};
} // namespace electronica
