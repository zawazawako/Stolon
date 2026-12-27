#pragma once

#include "../Theme/UiMetrics.h"

namespace voxchord
{
// エディタの配置の寸法。画面は 1px の線で、上のヘッダー、右のメーターの列、Harmony、MIDI に分ける
struct StolonLayout
{
    static constexpr int pad = electronica::Metrics::pad;

    static constexpr int windowWidth  = 860;
    static constexpr int windowHeight = 456;

    // 区切り線の位置
    static constexpr int headerBottom = 68;
    static constexpr int midiTop      = 316;
    static constexpr int meterLeft    = windowWidth - electronica::Metrics::meterWidth;

    // ヘッダー。入力の選択を隠すときは、2 本のスライダーを伸ばして同じ範囲を埋める
    static constexpr int headerRow      = 20;                 // 名前の行の上端
    static constexpr int gainLeft       = pad + 166;
    static constexpr int gainRight      = pad + 498;
    static constexpr int gainWidth      = 108;
    static constexpr int gainGap        = 18;
    static constexpr int sourceWidth    = 80;
    static constexpr int autoTuneLeft   = pad + 516;
    static constexpr int autoTuneWidth  = 94;
    static constexpr int monoOutLeft    = pad + 616;
    static constexpr int monoOutWidth   = 92;
    static constexpr int panicWidth     = 82;
    static constexpr int panicHeight    = 32;

    // Harmony。左に選択肢を 3 段、右にノブを 3 つ。knobX はノブの中心
    static constexpr int choicesWidth = 224;
    static constexpr int choicesTop   = headerBottom + 58;    // 1 段目のセルの上端
    static constexpr int choicesStep  = 59;
    static constexpr int knobY        = (headerBottom + midiTop) / 2;
    static constexpr int knobX[]      = { 351, 506, 661 };

    // MIDI。題の右に押鍵の音名、下に鍵盤
    static constexpr int midiTitle   = midiTop + 23;          // 題の基準線
    static constexpr int notesLeft   = pad + 42;
    static constexpr int keyboardTop = midiTop + 35;
    static constexpr int keyboardHeight = windowHeight - keyboardTop - 24;
};
} // namespace voxchord
