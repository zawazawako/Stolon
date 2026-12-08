#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include "DSP/DspBasics.h"
#include "DSP/Detector/PitchState.h"
#include "DSP/Shifter/WindowShifter.h"

namespace voxchord
{
// Lead Tune。入力の声を最も近い半音へ直したリードを作る。リードは dry の代わりに鳴る
// 遅れが短く音程の切り替えが速い窓方式のシフターを使う
class LeadTuner final
{
public:
    // noteHysteresisCents: 今の半音から 50 + この値セント離れるまで半音を変えない。0 なら毎ブロック最も近い半音
    void prepare (double sampleRate, int maxBlockSize, float noteHysteresisCents);
    void reset() noexcept;

    // このブロックで使ったピッチと目指す半音 (Hz)。音程を直さなかったブロックではどちらも 0
    struct BlockInfo
    {
        float pitchHz = 0.0f;
        float targetHz = 0.0f;
    };

    // dry から直したリードを lead に書く。Lead Tune が無効でリリースも終わっていれば dry をそのまま書く
    BlockInfo process (const juce::AudioBuffer<float>& dryInput,
                       juce::AudioBuffer<float>& leadOutput,
                       const PitchState& pitchState,
                       bool enabled,
                       float tune,
                       int samples) noexcept;

private:
    static float getRetuneCoefficient (float tune, double sampleRate) noexcept;
    static float getChromaticPitchRatio (float inputFrequencyHz) noexcept;
    static float getChromaticPitchRatioWithHysteresis (float inputFrequencyHz, float hysteresisCents, int& heldNote) noexcept;
    void stop() noexcept;

    static constexpr float attackSeconds = 0.006f;
    static constexpr float releaseSeconds = 0.010f;
    static constexpr float silenceThreshold = 0.0001f; // エンベロープがこれ以下になったら止める

    WindowShifter shifter;
    Envelope envelope;
    bool sounding = false; // 鳴り始めからリリースが終わるまで true
    int note = -1; // 音のヒステリシスで保っている半音 (MIDI ノート番号、-1 はなし)
    float noteHysteresisCents = 0.0f;
    double currentSampleRate = 44100.0;
};
} // namespace voxchord
