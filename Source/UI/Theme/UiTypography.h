#pragma once

#include <cmath>

#include <juce_gui_basics/juce_gui_basics.h>

namespace electronica
{
// 文字の書式。書体は既定のものだけを使い、大きさの種類を絞る
namespace type
{
    inline juce::Font productName (float height)
    {
        return juce::Font { juce::FontOptions { height } };
    }

    // パネルの題 (HARMONY, MIDI, LEVEL など)。小さい太字で字間を少し広げる
    inline juce::Font sectionTitle()
    {
        auto font = juce::Font { juce::FontOptions { 12.0f, juce::Font::bold } };
        font.setExtraKerningFactor (0.07f);
        return font;
    }

    // パネルの中のグループの題
    inline juce::Font groupTitle()
    {
        auto font = juce::Font { juce::FontOptions { 11.0f, juce::Font::bold } };
        font.setExtraKerningFactor (0.07f);
        return font;
    }

    inline juce::Font caption()   { return juce::Font { juce::FontOptions { 14.0f } }; }
    inline juce::Font value()     { return juce::Font { juce::FontOptions { 13.0f } }; }
    inline juce::Font control()   { return juce::Font { juce::FontOptions { 14.0f } }; }
    inline juce::Font meterUnit() { return juce::Font { juce::FontOptions { 11.5f } }; }
    inline juce::Font keyLabel()  { return juce::Font { juce::FontOptions { 10.5f } }; }

    // text を font で書いたときの幅。文字の端に合わせて配置するときに使う
    inline int widthOf (const juce::Font& font, const juce::String& text)
    {
        juce::GlyphArrangement arrangement;
        arrangement.addLineOfText (font, text, 0.0f, 0.0f);
        return juce::roundToInt (std::ceil (arrangement.getBoundingBox (0, -1, true).getWidth()));
    }
} // namespace type
} // namespace electronica
