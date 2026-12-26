#pragma once

namespace electronica
{
// 両製品で同じ寸法。製品ごとの配置は UI/<製品>/ の Layout が決める
struct Metrics
{
    static constexpr int pad = 24;            // ウィンドウと区画の左右の余白
    static constexpr int meterWidth = 102;    // 右端のメーターの列

    static constexpr int cellHeight = 26;     // 選択肢のセルとオンオフのボタン
    static constexpr int fieldHeight = 24;    // ドロップダウンと、その並びのボタン

    static constexpr int largeDial = 98;      // 主なノブの直径
    static constexpr int mediumDial = 66;     // Blend
    static constexpr int smallDial = 62;      // Advanced
};
} // namespace electronica
