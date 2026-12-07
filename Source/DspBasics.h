#pragma once

#include <cmath>

#include <juce_audio_basics/juce_audio_basics.h>

// 部品をまたいで使う小さな DSP の関数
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
} // namespace voxchord
