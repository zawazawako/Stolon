#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 区切りのあるレベルメーター。上に題、下に dB の数値を出す。
// 値はエディタのタイマーが渡す。描く内容が変わったときだけ再描画する
class LevelMeter final : public juce::Component
{
public:
    LevelMeter() = default;

    void setTitle (const juce::String& newTitle);
    void setLevel (float linearPeak, bool isClipped);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    // クリックで呼ぶ。エディタは CLIP 表示を消すのに使う
    std::function<void()> onClick;

private:
    // 表示の動き。30 Hz のタイマーで進み、上がるときは即座に、下がるときは約 250 ms で落ちる。
    // ピークの印は 1.5 秒止まってから下がる
    static constexpr float floorDb = -60.0f;
    static constexpr float releaseCoefficient = 0.28f;
    static constexpr int peakHoldFrameCount = 45;
    static constexpr float peakHoldDecayPerFrame = 0.012f;
    static constexpr int slotCount = 14;

    static float normalisedFor (float linearPeak) noexcept;
    juce::Colour colourForSlot (int index) const;

    juce::String title;
    float peak = 0.0f;         // 渡されたピーク (リニア)。数値の表示に使う
    float displayLevel = 0.0f; // 表示するレベル。0..1
    float peakHold = 0.0f;     // ピークの印の位置。0..1
    int peakHoldFrames = 0;
    bool clipped = false;

    // 前回描いた内容。変わっていなければ再描画しない
    int paintedSlots = -1;
    int paintedHoldSlot = -1;
    bool paintedClip = false;
    juce::String paintedReadout;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelMeter)
};
} // namespace electronica
