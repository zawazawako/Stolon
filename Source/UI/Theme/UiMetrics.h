#pragma once

namespace electronica
{
// Spacing, radii and stroke widths for the series. Layout code reads these
// instead of scattering magic numbers through resized()
// (STOLON_UI_DESIGN_SPEC.md section 6.2).
struct Metrics
{
    static constexpr int   outerMargin   = 18;
    static constexpr int   panelGap      = 12;
    static constexpr int   innerPadding  = 18;

    static constexpr float panelRadius   = 6.0f;
    static constexpr float controlRadius = 4.0f;
    static constexpr float borderWidth   = 1.0f;

    // Height reserved at the top of a titled panel for its section title.
    static constexpr int   sectionTitleHeight = 30;

    static constexpr int   captionHeight = 20;
    static constexpr int   valueHeight   = 22;
    static constexpr int   controlHeight = 28;

    static constexpr int   referenceWidth  = 960;
    static constexpr int   referenceHeight = 640;
};
} // namespace electronica
