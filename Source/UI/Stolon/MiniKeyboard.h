#pragma once

#include <bitset>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace voxchord
{
// 押鍵を表示するだけの鍵盤。再描画するのは押鍵が変わった鍵だけ
class MiniKeyboard final : public juce::Component
{
public:
    static constexpr int firstNote = 36;     // 真ん中の C を C3 とする表記で C1
    static constexpr int lastNote = 84;
    static constexpr int labelHeight = 20;   // 鍵盤の下の、C の音名の行

    MiniKeyboard();

    // 押している音。負の値は空き
    void setActiveNotes (const int* notes, int count);

    void paint (juce::Graphics&) override;

private:
    int keysHeight() const noexcept { return getHeight() - labelHeight; }
    int whiteKeyLeft (int whiteIndex) const noexcept;
    juce::Rectangle<int> keyArea (int note) const noexcept;

    std::bitset<128> active;
    juce::Font labelFont;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MiniKeyboard)
};
} // namespace voxchord
