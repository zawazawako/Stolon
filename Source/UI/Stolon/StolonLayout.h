#pragma once

#include "../Theme/UiMetrics.h"

namespace voxchord
{
// Stolon-specific geometry. Everything the editor positions is derived from
// these, so the window can be retuned in one place instead of across resized().
struct StolonLayout
{
    static constexpr int windowWidth  = electronica::Metrics::referenceWidth;
    static constexpr int windowHeight = electronica::Metrics::referenceHeight;

    // Vertical bands, top to bottom.
    static constexpr int headerHeight = 104;
    static constexpr int bottomHeight = 224;

    // Header columns (left to right); the gain block takes what is left over.
    static constexpr int identityWidth = 214;
    static constexpr int toggleWidth   = 206;
    static constexpr int utilityWidth  = 152;   // Input dropdown and PANIC
    static constexpr int headerRowHeight = 28;

    static constexpr int gainCaptionWidth = 78;
    static constexpr int gainValueWidth   = 72;

    // Bottom row split.
    static constexpr int levelWidth = 292;

    // Harmony row: the selector column, the Character group and the two knobs.
    static constexpr int selectorColumnWidth = 150;
    static constexpr int characterWidth      = 300;
    static constexpr int spreadWidth         = 196;
    static constexpr int dryWetWidth         = 216;
    static constexpr int knobRowHeight       = 200;

    // Knob size hierarchy: Dry/Wet is the performance control, Spread supports
    // it, and Amount is a trim whose group already constrains it to the
    // smallest dial (design spec section 8.1).
    static constexpr int spreadKnobInset  = 20;

    static constexpr int glyphWidth  = 74;
    static constexpr int glyphHeight = 26;
};
} // namespace voxchord
