#pragma once

#include "../Theme/UiMetrics.h"

namespace voxchord
{
// Stolon-specific geometry. Everything the editor positions is derived from
// these, so the window can be retuned in one place instead of across resized().
struct StolonLayout
{
    // Width is set by the four-column Harmony row; height is only as tall as
    // the bands actually need, so the window does not buy space it then wastes.
    static constexpr int windowWidth  = 960;
    static constexpr int windowHeight = 588;

    // Vertical bands, top to bottom.
    static constexpr int headerHeight = 104;
    static constexpr int bottomHeight = 164;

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
    static constexpr int selectorColumnWidth = 130;
    static constexpr int characterWidth      = 290;
    static constexpr int spreadWidth         = 216;
    static constexpr int dryWetWidth         = 216;
    static constexpr int knobRowHeight       = 200;
    static constexpr int selectorBoxWidth    = 120;

    // Spread and Dry/Wet are both primary performance controls and are drawn at
    // the same size. Amount is the only smaller dial, and its own group already
    // constrains it (design spec section 8.1).

    static constexpr int glyphWidth  = 74;
    static constexpr int glyphHeight = 26;
};
} // namespace voxchord
