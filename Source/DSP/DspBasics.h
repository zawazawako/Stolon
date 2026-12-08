#pragma once

#include <cmath>

#include <juce_audio_basics/juce_audio_basics.h>

// 部品をまたいで使う小さな DSP の型と関数
namespace voxchord
{
// 周波数を対数で target へ alpha だけ近づける。片方が 0 以下ならもう片方を返す
inline float smoothFrequencyLog (float previous, float target, float alpha) noexcept
{
    if (previous <= 0.0f)
        return target;

    if (target <= 0.0f)
        return previous;

    const auto previousLog = std::log2 (previous);
    const auto targetLog = std::log2 (target);
    return std::exp2 (previousLog + juce::jlimit (0.0f, 1.0f, alpha) * (targetLog - previousLog));
}

// 入力の 1 サンプルをモノにする。ステレオなら L と R の平均
inline float readMonoInput (const juce::AudioBuffer<float>& input, int sample) noexcept
{
    const auto channels = input.getNumChannels();

    if (channels <= 0)
        return 0.0f;

    if (channels == 1)
        return input.getSample (0, sample);

    return (input.getSample (0, sample) + input.getSample (1, sample)) * 0.5f;
}

// 時定数 timeSeconds の一次の係数 (サンプルごと)
float getOnePoleCoefficient (float timeSeconds, double sampleRate) noexcept;

// 双二次フィルタ (転置直接形 II)
struct Biquad
{
    void reset() noexcept
    {
        z1 = 0.0f;
        z2 = 0.0f;
    }

    void setIdentity() noexcept
    {
        b0 = 1.0f;
        b1 = 0.0f;
        b2 = 0.0f;
        a1 = 0.0f;
        a2 = 0.0f;
    }

    float process (float input) noexcept
    {
        const auto output = b0 * input + z1;
        z1 = b1 * input - a1 * output + z2;
        z2 = b2 * input - a2 * output;
        return output;
    }

    float b0 = 1.0f;
    float b1 = 0.0f;
    float b2 = 0.0f;
    float a1 = 0.0f;
    float a2 = 0.0f;
    float z1 = 0.0f;
    float z2 = 0.0f;
};

// RBJ の cookbook の式で Biquad の係数を決める
void setPeakingFilter (Biquad& filter, float frequencyHz, float gainDb, float q, double sampleRate) noexcept;
void setHighShelfFilter (Biquad& filter, float frequencyHz, float gainDb, float q, double sampleRate) noexcept;
void setHighPassFilter (Biquad& filter, float frequencyHz, float q, double sampleRate) noexcept;

// アタックとリリースで追従の速さが変わる一次のエンベロープ
struct Envelope
{
    // 係数はサンプルレートだけで決まるので、prepare で 1 回だけ計算する
    void setTimes (float attackSeconds, float releaseSeconds, double sampleRate) noexcept
    {
        attackCoefficient = getOnePoleCoefficient (attackSeconds, sampleRate);
        releaseCoefficient = getOnePoleCoefficient (releaseSeconds, sampleRate);
    }

    void reset() noexcept
    {
        gain = 0.0f;
        target = 0.0f;
    }

    // 1 サンプル進め、新しいゲインを返す
    float next() noexcept
    {
        const auto coefficient = target > gain ? attackCoefficient : releaseCoefficient;
        gain += (target - gain) * coefficient;
        return gain;
    }

    float gain = 0.0f;
    float target = 0.0f;
    float attackCoefficient = 1.0f;
    float releaseCoefficient = 1.0f;
};
} // namespace voxchord
