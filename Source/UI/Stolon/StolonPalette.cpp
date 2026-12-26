#include "../Theme/UiColours.h"

namespace electronica
{
// Stolon の製品色は暗い青緑
const Palette& palette() noexcept
{
    static const Palette stolon = makePalette (juce::Colour (0xff1c5b66),
                                               juce::Colour (0xff186876).withAlpha (0.18f));
    return stolon;
}
} // namespace electronica
