#pragma once

#include "../Theme/UiColours.h"

namespace voxchord
{
// 製品名の横のマーク。左から来た 1 本の線が 4 本に分かれる。幅はおよそ 72px、高さは 20px。
// 背景の画像に 1 度だけ描く
void drawStolonGlyph (juce::Graphics&, juce::Point<float> topLeft);
} // namespace voxchord
