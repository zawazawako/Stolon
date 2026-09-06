#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// Segmented level meter: title, slots, dB readout. Fed from the GUI timer with
// values the audio thread published atomically; it never reads the processor
// itself and repaints only when the drawn state actually changed
// (design spec sections 12 and 13).
class LevelMeter final : public juce::Component
{
public:
    LevelMeter() = default;

    void setTitle (const juce::String& newTitle);
    void setLevel (float linearPeak, bool isClipped);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    // Invoked on click; products use it to clear latched clip flags.
    std::function<void()> onClick;

private:
    // Ballistics run on the 30 Hz timer: instant attack, ~250 ms release, and a
    // 1.5 s peak-hold marker that then decays.
    static constexpr float floorDb = -60.0f;
    static constexpr float releaseCoefficient = 0.28f;
    static constexpr int peakHoldFrameCount = 45;
    static constexpr float peakHoldDecayPerFrame = 0.012f;
    static constexpr int slotCount = 14;

    static float normalisedFor (float linearPeak) noexcept;
    juce::Colour colourForSlot (int index) const;

    juce::String title;
    float peak = 0.0f;         // raw linear peak, for the readout
    float displayLevel = 0.0f; // ballistic level, 0..1
    float peakHold = 0.0f;     // peak-hold marker, 0..1
    int peakHoldFrames = 0;
    bool clipped = false;

    // Last drawn state, so a steady signal does not repaint every frame.
    int paintedSlots = -1;
    int paintedHoldSlot = -1;
    bool paintedClip = false;
    juce::String paintedReadout;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelMeter)
};
} // namespace electronica
