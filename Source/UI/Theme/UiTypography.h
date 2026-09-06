#pragma once

#include <cmath>

#include <juce_gui_basics/juce_gui_basics.h>

namespace electronica
{
// Type is deliberately not the star of this design: one plain sans, a small set
// of sizes, restrained tracking (STOLON_UI_DESIGN_SPEC.md section 5.3).
namespace type
{
    inline juce::Font productName (float height)
    {
        return juce::Font { juce::FontOptions { height } };
    }

    // Small letterspaced uppercase, used for HARMONY / MIDI / LEVEL.
    inline juce::Font sectionTitle()
    {
        auto font = juce::Font { juce::FontOptions { 12.0f, juce::Font::bold } };
        font.setExtraKerningFactor (0.07f);
        return font;
    }

    // Group heading inside a section (e.g. CHARACTER).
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

    // Width of `text` in `font`, for layouts that must end exactly at a glyph edge.
    inline int widthOf (const juce::Font& font, const juce::String& text)
    {
        juce::GlyphArrangement arrangement;
        arrangement.addLineOfText (font, text, 0.0f, 0.0f);
        return juce::roundToInt (std::ceil (arrangement.getBoundingBox (0, -1, true).getWidth()));
    }
} // namespace type
} // namespace electronica
