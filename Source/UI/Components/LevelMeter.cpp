#include "LevelMeter.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace electronica
{
namespace
{
    juce::String formatPeak (float gain)
    {
        if (gain <= 0.000001f)
            return "-inf dB";

        return juce::String (juce::Decibels::gainToDecibels (gain), 1) + " dB";
    }
}

void LevelMeter::setTitle (const juce::String& newTitle)
{
    if (title == newTitle)
        return;

    title = newTitle;
    repaint();
}

float LevelMeter::normalisedFor (float linearPeak) noexcept
{
    const auto db = juce::Decibels::gainToDecibels (linearPeak, floorDb);
    return juce::jmap (juce::jlimit (floorDb, 0.0f, db), floorDb, 0.0f, 0.0f, 1.0f);
}

void LevelMeter::setLevel (float linearPeak, bool isClipped)
{
    peak = juce::jlimit (0.0f, 1.5f, linearPeak);
    clipped = isClipped;

    const auto target = normalisedFor (peak);

    // Instant attack so transients are never under-read; smooth release so the
    // meter reads as a level rather than a flicker.
    displayLevel = target > displayLevel
                       ? target
                       : displayLevel + (target - displayLevel) * releaseCoefficient;

    if (target >= peakHold)
    {
        peakHold = target;
        peakHoldFrames = peakHoldFrameCount;
    }
    else if (peakHoldFrames > 0)
    {
        --peakHoldFrames;
    }
    else
    {
        peakHold = juce::jmax (displayLevel, peakHold - peakHoldDecayPerFrame);
    }

    // Repaint only when something visible changed: a held note or a steady tone
    // must not cost a redraw every frame.
    const auto slots = juce::roundToInt (displayLevel * slotCount);
    const auto holdSlot = peakHold > 0.001f
                              ? juce::jlimit (0, slotCount - 1, juce::roundToInt (peakHold * slotCount) - 1)
                              : -1;
    const auto readout = clipped ? juce::String ("CLIP") : formatPeak (peak);

    if (slots != paintedSlots || holdSlot != paintedHoldSlot
        || clipped != paintedClip || readout != paintedReadout)
    {
        paintedSlots = slots;
        paintedHoldSlot = holdSlot;
        paintedClip = clipped;
        paintedReadout = readout;
        repaint();
    }
}

void LevelMeter::mouseDown (const juce::MouseEvent&)
{
    if (onClick != nullptr)
        onClick();
}

juce::Colour LevelMeter::colourForSlot (int index) const
{
    const auto& c = palette();

    // A given height always has the same colour, whatever the current level.
    if (index >= slotCount - 1)
        return c.danger;

    if (index >= slotCount - 3)
        return c.warning;

    return c.accent;
}

void LevelMeter::paint (juce::Graphics& g)
{
    const auto& c = palette();

    auto bounds = getLocalBounds();
    const auto titleArea = bounds.removeFromTop (18);
    const auto valueArea = bounds.removeFromBottom (16);
    const auto meterArea = bounds.reduced (4, 4).toFloat();

    g.setColour (c.textSecondary);
    g.setFont (type::caption());
    g.drawFittedText (title, titleArea, juce::Justification::centred, 1);

    const auto slotGap = 1.5f;
    const auto slotHeight = (meterArea.getHeight() - slotGap * (slotCount - 1)) / slotCount;

    if (slotHeight <= 0.5f)
        return;

    const auto filled = juce::jlimit (0, slotCount, paintedSlots);

    for (auto index = 0; index < slotCount; ++index)
    {
        const auto y = meterArea.getBottom() - (index + 1) * slotHeight - index * slotGap;
        const juce::Rectangle<float> slot { meterArea.getX(), y, meterArea.getWidth(), slotHeight };

        if (index < filled)
            g.setColour (colourForSlot (index));
        else if (index == paintedHoldSlot)
            g.setColour (colourForSlot (index).withAlpha (0.55f)); // peak hold
        else
            g.setColour (c.controlTrack);

        g.fillRect (slot);
    }

    g.setColour (clipped ? c.danger : c.textSecondary);
    g.setFont (type::meterUnit());
    g.drawFittedText (paintedReadout.isEmpty() ? formatPeak (peak) : paintedReadout,
                      valueArea, juce::Justification::centred, 1);
}

} // namespace electronica
