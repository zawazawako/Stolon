#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// Faint background geometry: a few slow curves and two soft fields that give the
// window an organic, non-corporate ground. Not a Component and not interactive:
// the paths are rebuilt only when the window size changes and painted behind the
// panels, always far below them in contrast (design spec section 10).
class OrganicBackdrop
{
public:
    // Motif seed lets sibling products differ without new drawing code.
    explicit OrganicBackdrop (int motifSeed = 0) : seed (motifSeed) {}

    void rebuild (juce::Rectangle<float> bounds);
    void paint (juce::Graphics&) const;

private:
    int seed;
    std::array<juce::Path, 3> curves;
    std::array<juce::Path, 2> fields;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrganicBackdrop)
};
} // namespace electronica
