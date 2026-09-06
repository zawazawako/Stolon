#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace voxchord
{
// Product mark for Stolon: one voice enters from the left and separates into
// four slightly phase-shifted lines - a digital choir, not a waveform icon
// (design spec section 9). Static geometry, rebuilt only on resize.
class StolonGlyph final : public juce::Component
{
public:
    StolonGlyph() { setInterceptsMouseClicks (false, false); }

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    static constexpr int voiceCount = 4;

    void rebuildPaths();

    std::array<juce::Path, voiceCount> voices;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StolonGlyph)
};
} // namespace voxchord
