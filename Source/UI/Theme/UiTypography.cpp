#include "UiTypography.h"

#include "UiAssets.h"

namespace electronica
{
Typefaces::Typefaces()
    : light (juce::Typeface::createSystemTypefaceFor (UiAssets::IBMPlexSansJPLight_ttf,
                                                      static_cast<size_t> (UiAssets::IBMPlexSansJPLight_ttfSize))),
      regular (juce::Typeface::createSystemTypefaceFor (UiAssets::IBMPlexSansJPRegular_ttf,
                                                        static_cast<size_t> (UiAssets::IBMPlexSansJPRegular_ttfSize))),
      medium (juce::Typeface::createSystemTypefaceFor (UiAssets::IBMPlexSansJPMedium_ttf,
                                                       static_cast<size_t> (UiAssets::IBMPlexSansJPMedium_ttfSize)))
{
}

namespace type
{
namespace
{
    // 字間は em に対する比で受け取り、JUCE の「フォントの高さに対する比」に直す
    juce::Font makeFont (const juce::Typeface::Ptr& typeface, float size, float tracking)
    {
        juce::Font font { juce::FontOptions { typeface }.withPointHeight (size) };

        if (! juce::approximatelyEqual (tracking, 0.0f))
            font.setExtraKerningFactor (tracking * size / font.getHeight());

        return font;
    }
}

juce::Font light (float size, float tracking)
{
    const juce::SharedResourcePointer<Typefaces> faces;
    return makeFont (faces->light, size, tracking);
}

juce::Font regular (float size, float tracking)
{
    const juce::SharedResourcePointer<Typefaces> faces;
    return makeFont (faces->regular, size, tracking);
}

juce::Font medium (float size, float tracking)
{
    const juce::SharedResourcePointer<Typefaces> faces;
    return makeFont (faces->medium, size, tracking);
}

void draw (juce::Graphics& g, const juce::Font& font, const juce::String& text,
           float x, int baseline, juce::Justification justification)
{
    // 1 行の文字がはみ出さない幅。切り詰めは呼ぶ側が領域で行う
    constexpr float lineWidth = 600.0f;

    auto left = x;

    if (justification.testFlags (juce::Justification::horizontallyCentred))
        left -= lineWidth * 0.5f;
    else if (justification.testFlags (juce::Justification::right))
        left -= lineWidth;

    const juce::Rectangle<float> line { left, static_cast<float> (baseline) - font.getAscent(),
                                        lineWidth, font.getHeight() };
    g.setFont (font);
    g.drawText (text, line,
                juce::Justification (justification.getOnlyHorizontalFlags() | juce::Justification::top), false);
}

float widthOf (const juce::Font& font, const juce::String& text)
{
    return juce::GlyphArrangement::getStringWidth (font, text);
}
} // namespace type
} // namespace electronica
