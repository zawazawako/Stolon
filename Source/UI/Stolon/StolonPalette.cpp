#include "../Theme/UiColours.h"

namespace electronica
{
// Stolon の製品色は青緑
const Palette& palette() noexcept
{
    static const Palette stolon = makePalette (juce::Colour (0xff0c798c),
                                               juce::Colour (0xff0c8ea4).withAlpha (0.21f));
    return stolon;
}
} // namespace electronica
