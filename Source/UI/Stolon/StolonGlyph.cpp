#include "StolonGlyph.h"

namespace voxchord
{
namespace
{
    // 各線の終点の高さ。中心線からの距離を高さの半分に対する比で表す
    constexpr float voiceEndOffsets[] = { -0.60f, -0.20f, 0.22f, 0.62f };
    constexpr float voiceStrokeAlpha[] = { 0.85f, 0.60f, 0.45f, 0.32f };
}

void StolonGlyph::resized()
{
    rebuildPaths();
}

// 4 本の線の形を作る
void StolonGlyph::rebuildPaths()
{
    const auto bounds = getLocalBounds().toFloat().reduced (1.0f, 2.0f);
    const auto w = bounds.getWidth();
    const auto h = bounds.getHeight();

    for (auto& path : voices)
        path.clear();

    if (w < 8.0f || h < 4.0f)
        return;

    const auto left = bounds.getX();
    const auto midY = bounds.getCentreY();
    const auto halfHeight = h * 0.5f;
    const auto branchX = left + w * 0.44f; // ここで分かれる

    for (int index = 0; index < voiceCount; ++index)
    {
        auto& path = voices[static_cast<size_t> (index)];
        const auto endY = midY + voiceEndOffsets[index] * halfHeight;

        // 分かれるまでは全部の線が同じ曲線をたどり、1 本に見える
        path.startNewSubPath (left, midY);
        path.cubicTo (left + w * 0.16f, midY - h * 0.05f,
                      left + w * 0.30f, midY + h * 0.03f,
                      branchX, midY);

        // 分かれた後は終点に近づくにつれ水平に近くなる
        path.cubicTo (branchX + w * 0.20f, midY + (endY - midY) * 0.20f,
                      branchX + w * 0.36f, endY + (midY - endY) * 0.12f,
                      bounds.getRight(), endY);
    }
}

// 線を描く。1 本目を太く濃くし、後の線ほど薄くする
void StolonGlyph::paint (juce::Graphics& g)
{
    const auto& c = electronica::palette();

    for (int index = 0; index < voiceCount; ++index)
    {
        g.setColour (c.accent.withAlpha (voiceStrokeAlpha[index]));
        g.strokePath (voices[static_cast<size_t> (index)],
                      juce::PathStrokeType (index == 0 ? 1.4f : 1.1f,
                                            juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
    }
}

} // namespace voxchord
