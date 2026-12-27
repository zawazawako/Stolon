#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 入力と出力 L / R のメーターを、共有の目盛りと一緒に並べた列。上の点が Clip、下の数値が最近のピーク(dB)。
// 値はエディタのタイマーが渡す。見た目が変わった部分だけを再描画する
class LevelMeters final : public juce::Component
{
public:
    LevelMeters();

    // ピークはリニアの値。30 Hz で呼ぶ
    void setInput (float peak, bool isClipped);
    void setOutput (float leftPeak, float rightPeak, bool isClipped);

    // Mono Out のときは、出力を 1 本にまとめる
    void setMono (bool shouldBeMono);

    // クリックで呼ぶ。エディタは Clip の表示を消すのに使う
    std::function<void()> onClick;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    // 1 本のバーの状態
    struct Bar
    {
        void update (float peak);

        float level = 0.0f;        // バーの長さ。目盛りの上での 0..1
        float holdDb = floorDb;    // 最近のピーク。印と数値の両方に使う
        int holdFrames = 0;

        int paintedLevel = -1;     // 前回描いた位置(px)
        int paintedHold = -1;
    };

    // 上がるときは即座に、下がるときは 30 Hz で約 250 ms かけて落ちる。最近のピークは 1.5 秒ごとに測り直す
    static constexpr float floorDb = -60.0f;
    static constexpr float releaseCoefficient = 0.28f;
    static constexpr int holdFrameCount = 45;

    // 部品の中の位置
    static constexpr int inputX = 21;
    static constexpr int scaleX = 47;
    static constexpr int leftX = 69;
    static constexpr int rightX = 82;
    static constexpr int monoX = 74;
    static constexpr int barTop = 34;
    static constexpr int barBottomGap = 30;

    static float positionFor (float db) noexcept;
    int barHeight() const noexcept { return getHeight() - barTop - barBottomGap; }
    int outputX() const noexcept { return mono ? monoX : leftX; }
    int outputReadoutX() const noexcept { return mono ? monoX : (leftX + rightX) / 2; }

    void repaintBar (Bar&, int x);
    void setReadout (juce::String& shown, const juce::String& text, int centreX);
    void drawBar (juce::Graphics&, const Bar&, int x, bool isClipped) const;

    Bar input, left, right;
    bool inputClipped = false;
    bool outputClipped = false;
    bool mono = false;
    juce::String inputReadout, outputReadout;
    juce::Font nameFont, scaleFont, readoutFont;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelMeters)
};
} // namespace electronica
