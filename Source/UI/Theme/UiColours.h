#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace electronica
{
// Shared palette for the Electronica plugin series. Components never hardcode a
// colour: they read it from here, so a sibling product only has to install its
// own Palette (different accent hue) to inherit the whole visual language.
//
// Design rules this palette encodes (STOLON_UI_DESIGN_SPEC.md section 5):
//   - the main background is a very pale blue-gray, never pure white
//   - accents are low-saturation teal, used only to carry state or value
//   - text is dark enough to stay readable on a stage in daylight
//   - decoration sits far below controls in contrast
struct Palette
{
    juce::Colour background;     // window ground
    juce::Colour panel;          // section fill, barely above the ground
    juce::Colour panelTint;      // nested group fill (e.g. Character)
    juce::Colour border;         // ordinary 1px separation
    juce::Colour borderStrong;   // outline of something clickable

    juce::Colour textPrimary;    // values, product name, control text
    juce::Colour textSecondary;  // captions, section titles, units
    juce::Colour textDisabled;

    juce::Colour accent;         // value arcs, fills, active states
    juce::Colour accentStrong;   // hover / focus / pressed
    juce::Colour accentSoft;     // decoration, held-key wash

    juce::Colour controlTrack;   // unfilled slider / arc track
    juce::Colour knobBody;       // dial face
    juce::Colour valueBox;       // editable value field

    juce::Colour keyWhite;       // keyboard naturals
    juce::Colour keyBlack;       // keyboard sharps

    juce::Colour warning;        // meter upper band
    juce::Colour danger;         // PANIC text, clip state
    juce::Colour dangerSoft;     // PANIC fill
};

// Stolon / series default: pale blue-gray ground, muted teal accent.
inline Palette defaultPalette()
{
    Palette p;
    p.background    = juce::Colour (0xfff0f4f4);
    p.panel         = juce::Colour (0xfff6f9f9);
    p.panelTint     = juce::Colour (0xffe8efef);
    p.border        = juce::Colour (0xffc3d0d3);
    p.borderStrong  = juce::Colour (0xff93a8ad);

    p.textPrimary   = juce::Colour (0xff17303f);
    p.textSecondary = juce::Colour (0xff5d7180);
    p.textDisabled  = juce::Colour (0xff9aa8b0);

    p.accent        = juce::Colour (0xff6ca4ab);
    p.accentStrong  = juce::Colour (0xff548b93);
    p.accentSoft    = juce::Colour (0xffc9dcdd);

    p.controlTrack  = juce::Colour (0xffd7dfdf);
    p.knobBody      = juce::Colour (0xfff3f7f7);
    p.valueBox      = juce::Colour (0xffe9efef);

    p.keyWhite      = juce::Colour (0xffeef3f4);
    p.keyBlack      = juce::Colour (0xff3d4c55);

    p.warning       = juce::Colour (0xffc59a5e);
    // Dark enough to stay readable as PANIC text on its own soft fill.
    p.danger        = juce::Colour (0xff8a4b42);
    p.dangerSoft    = juce::Colour (0xffe4d0cb);
    return p;
}

namespace detail
{
    inline Palette& activePalette()
    {
        static Palette instance = defaultPalette();
        return instance;
    }
}

// Read the active palette. Called from paint(); returns a reference, no copy.
inline const Palette& palette() noexcept { return detail::activePalette(); }

// Installed once at startup by a product that wants a different accent hue.
// Not thread-safe by design: call it before any editor exists.
inline void setPalette (const Palette& p) { detail::activePalette() = p; }

} // namespace electronica
