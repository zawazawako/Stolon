#pragma once

#include <array>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// Read-only keyboard showing which notes are currently held. Repaints only when
// the held set changes, so a sustained chord costs nothing per frame.
class MiniKeyboard final : public juce::Component
{
public:
    MiniKeyboard() = default;

    static constexpr int firstNote = 36; // C2 in JUCE naming with middleC = 3
    static constexpr int lastNote = 84;
    static constexpr int maxActiveNotes = 16;

    void setActiveNotes (const int* notes, int count);

    void paint (juce::Graphics&) override;

private:
    static bool isBlackKey (int midiNote) noexcept;
    static int whiteIndexForNote (int midiNote) noexcept;
    bool isActive (int midiNote) const noexcept;

    std::array<int, maxActiveNotes> active {};
    int activeCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MiniKeyboard)
};
} // namespace electronica
