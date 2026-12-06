#pragma once

#include <array>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 押鍵を表示するだけの鍵盤。押鍵が変わったときだけ再描画する
class MiniKeyboard final : public juce::Component
{
public:
    MiniKeyboard() = default;

    static constexpr int firstNote = 36; // 真ん中の C を C3 とする表記で C1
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
