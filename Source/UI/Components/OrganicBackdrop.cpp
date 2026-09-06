#include "OrganicBackdrop.h"

namespace electronica
{
void OrganicBackdrop::rebuild (juce::Rectangle<float> bounds)
{
    for (auto& path : curves)
        path.clear();

    for (auto& path : fields)
        path.clear();

    const auto w = bounds.getWidth();
    const auto h = bounds.getHeight();

    if (w < 10.0f || h < 10.0f)
        return;

    // Three long curves crossing the upper band, each offset a little in phase:
    // the same idea as the product glyph, at window scale.
    for (size_t index = 0; index < curves.size(); ++index)
    {
        const auto offset = static_cast<float> (index) * h * 0.035f
                          + static_cast<float> (seed % 3) * h * 0.01f;
        auto& path = curves[index];

        path.startNewSubPath (-w * 0.05f, h * 0.14f + offset);
        path.cubicTo (w * 0.22f, h * 0.02f + offset,
                      w * 0.42f, h * 0.20f + offset,
                      w * 0.62f, h * 0.10f + offset);
        path.cubicTo (w * 0.78f, h * 0.03f + offset,
                      w * 0.88f, h * 0.16f + offset,
                      w * 1.05f, h * 0.06f + offset);
    }

    // Two soft fields anchored off-canvas in opposite corners. They are large
    // and slow so that a panel edge crossing them reads as a gradient, not as a
    // cut-out shape.
    fields[0].startNewSubPath (-w * 0.22f, h * 0.34f);
    fields[0].cubicTo (w * 0.12f, h * 0.30f, w * 0.20f, h * 0.66f, w * 0.10f, h * 0.92f);
    fields[0].cubicTo (w * 0.05f, h * 1.06f, -w * 0.08f, h * 1.10f, -w * 0.22f, h * 1.12f);
    fields[0].closeSubPath();

    fields[1].startNewSubPath (w * 1.22f, -h * 0.06f);
    fields[1].cubicTo (w * 0.82f, h * 0.02f, w * 0.74f, h * 0.26f, w * 0.88f, h * 0.44f);
    fields[1].cubicTo (w * 1.00f, h * 0.58f, w * 1.14f, h * 0.42f, w * 1.22f, h * 0.28f);
    fields[1].closeSubPath();
}

void OrganicBackdrop::paint (juce::Graphics& g) const
{
    const auto& c = palette();

    g.setColour (c.accentSoft.withAlpha (0.45f));

    for (const auto& field : fields)
        g.fillPath (field);

    g.setColour (c.accent.withAlpha (0.20f));

    for (const auto& curve : curves)
        g.strokePath (curve, juce::PathStrokeType (0.8f));
}

} // namespace electronica
