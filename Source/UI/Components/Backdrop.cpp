#include "Backdrop.h"

#include <cmath>

#include "UiAssets.h"

namespace electronica
{
Backdrop::Backdrop()
    : haze (juce::ImageFileFormat::loadFrom (UiAssets::Haze_jpg, static_cast<size_t> (UiAssets::Haze_jpgSize)))
{
}

// 画面の画素と 1 対 1 の画像を作る。貼るときに拡大や縮小をしない
void Backdrop::render (juce::Rectangle<int> bounds, float scale)
{
    renderedBounds = bounds;
    renderedScale = scale;
    rendered = juce::Image (juce::Image::RGB,
                            static_cast<int> (std::ceil (static_cast<float> (bounds.getWidth()) * scale)),
                            static_cast<int> (std::ceil (static_cast<float> (bounds.getHeight()) * scale)), false);

    juce::Graphics g (rendered);
    g.addTransform (juce::AffineTransform::scale (scale));
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (haze, rendered.getBounds().toFloat() / scale);

    if (drawContent != nullptr)
        drawContent (g);
}

void Backdrop::paint (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();

    if (rendered.isNull() || bounds != renderedBounds || ! juce::approximatelyEqual (scale, renderedScale))
        render (bounds, scale);

    g.drawImageTransformed (rendered, juce::AffineTransform::scale (1.0f / scale));
}

} // namespace electronica
