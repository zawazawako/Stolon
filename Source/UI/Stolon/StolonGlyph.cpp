#include "StolonGlyph.h"

namespace voxchord
{
void drawStolonGlyph (juce::Graphics& g, juce::Point<float> topLeft)
{
    constexpr float scale = 0.76f;
    juce::Path lines;

    // 分かれる前は同じ高さから出るので、1 本に見える
    for (const auto endY : { 3.0f, 10.0f, 17.0f, 25.0f })
    {
        lines.startNewSubPath (2.0f, 15.0f);
        lines.cubicTo (34.0f, 15.0f, 52.0f, endY, 94.0f, endY);
    }

    g.setColour (electronica::palette().accent);
    g.strokePath (lines, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                  juce::AffineTransform::scale (scale).translated (topLeft));
}
} // namespace voxchord
