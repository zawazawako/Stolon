#include "StolonGlyph.h"

namespace voxchord
{
namespace
{
    // Where each voice ends, as a fraction of half the glyph height. The lead
    // stays near the centre line so the branch reads as growth, not a fan.
    constexpr float voiceEndOffsets[] = { -0.60f, -0.20f, 0.22f, 0.62f };
    constexpr float voiceStrokeAlpha[] = { 0.85f, 0.60f, 0.45f, 0.32f };
}

void StolonGlyph::resized()
{
    rebuildPaths();
}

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
    const auto branchX = left + w * 0.44f; // single source up to here

    for (auto index = 0; index < voiceCount; ++index)
    {
        auto& path = voices[static_cast<size_t> (index)];
        const auto endY = midY + voiceEndOffsets[index] * halfHeight;

        // Shared source segment: every voice starts on the same line, so the
        // overlap draws as one stroke that opens into several.
        path.startNewSubPath (left, midY);
        path.cubicTo (left + w * 0.16f, midY - h * 0.05f,
                      left + w * 0.30f, midY + h * 0.03f,
                      branchX, midY);

        // Separation, then a shallow settle so the voices leave the glyph as
        // near-parallel lines rather than as a fan.
        path.cubicTo (branchX + w * 0.20f, midY + (endY - midY) * 0.20f,
                      branchX + w * 0.36f, endY + (midY - endY) * 0.12f,
                      bounds.getRight(), endY);
    }
}

void StolonGlyph::paint (juce::Graphics& g)
{
    const auto& c = electronica::palette();

    for (auto index = 0; index < voiceCount; ++index)
    {
        g.setColour (c.accent.withAlpha (voiceStrokeAlpha[index]));
        g.strokePath (voices[static_cast<size_t> (index)],
                      juce::PathStrokeType (index == 0 ? 1.4f : 1.1f,
                                            juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
    }
}

} // namespace voxchord
