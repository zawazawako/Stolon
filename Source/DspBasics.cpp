#include "DspBasics.h"

namespace voxchord
{
float getOnePoleCoefficient (float timeSeconds, double sampleRate) noexcept
{
    if (timeSeconds <= 0.0f || sampleRate <= 1.0)
        return 1.0f;

    return 1.0f - std::exp (-1.0f / (timeSeconds * static_cast<float> (sampleRate)));
}

// ピーキング。ゲインがほぼ 0 なら素通し
void setPeakingFilter (Biquad& filter,
                       float frequencyHz,
                       float gainDb,
                       float q,
                       double sampleRate) noexcept
{
    if (sampleRate <= 1.0 || std::abs (gainDb) < 0.001f)
    {
        filter.setIdentity();
        return;
    }

    const auto safeFrequency = juce::jlimit (20.0f,
                                             static_cast<float> (sampleRate * 0.45),
                                             frequencyHz);
    const auto safeQ = juce::jmax (0.1f, q);
    const auto a = std::pow (10.0f, gainDb / 40.0f);
    const auto omega = juce::MathConstants<float>::twoPi * safeFrequency / static_cast<float> (sampleRate);
    const auto sinOmega = std::sin (omega);
    const auto cosOmega = std::cos (omega);
    const auto alpha = sinOmega / (2.0f * safeQ);
    const auto b0 = 1.0f + alpha * a;
    const auto b1 = -2.0f * cosOmega;
    const auto b2 = 1.0f - alpha * a;
    const auto a0 = 1.0f + alpha / a;
    const auto a1 = -2.0f * cosOmega;
    const auto a2 = 1.0f - alpha / a;

    filter.b0 = b0 / a0;
    filter.b1 = b1 / a0;
    filter.b2 = b2 / a0;
    filter.a1 = a1 / a0;
    filter.a2 = a2 / a0;
}

// ハイシェルフ。ゲインがほぼ 0 なら素通し
void setHighShelfFilter (Biquad& filter,
                         float frequencyHz,
                         float gainDb,
                         float q,
                         double sampleRate) noexcept
{
    if (sampleRate <= 1.0 || std::abs (gainDb) < 0.001f)
    {
        filter.setIdentity();
        return;
    }

    const auto safeFrequency = juce::jlimit (20.0f,
                                             static_cast<float> (sampleRate * 0.45),
                                             frequencyHz);
    const auto safeQ = juce::jmax (0.1f, q);
    const auto a = std::pow (10.0f, gainDb / 40.0f);
    const auto omega = juce::MathConstants<float>::twoPi * safeFrequency / static_cast<float> (sampleRate);
    const auto sinOmega = std::sin (omega);
    const auto cosOmega = std::cos (omega);
    const auto beta = std::sqrt (a) / safeQ;
    const auto twoSqrtAAlpha = beta * sinOmega;
    const auto aPlusOne = a + 1.0f;
    const auto aMinusOne = a - 1.0f;
    const auto b0 = a * (aPlusOne + aMinusOne * cosOmega + twoSqrtAAlpha);
    const auto b1 = -2.0f * a * (aMinusOne + aPlusOne * cosOmega);
    const auto b2 = a * (aPlusOne + aMinusOne * cosOmega - twoSqrtAAlpha);
    const auto a0 = aPlusOne - aMinusOne * cosOmega + twoSqrtAAlpha;
    const auto a1 = 2.0f * (aMinusOne - aPlusOne * cosOmega);
    const auto a2 = aPlusOne - aMinusOne * cosOmega - twoSqrtAAlpha;

    filter.b0 = b0 / a0;
    filter.b1 = b1 / a0;
    filter.b2 = b2 / a0;
    filter.a1 = a1 / a0;
    filter.a2 = a2 / a0;
}

// 高域通過
void setHighPassFilter (Biquad& filter,
                        float frequencyHz,
                        float q,
                        double sampleRate) noexcept
{
    if (sampleRate <= 1.0)
    {
        filter.setIdentity();
        return;
    }

    const auto safeFrequency = juce::jlimit (20.0f,
                                             static_cast<float> (sampleRate * 0.45),
                                             frequencyHz);
    const auto safeQ = juce::jmax (0.1f, q);
    const auto omega = juce::MathConstants<float>::twoPi * safeFrequency / static_cast<float> (sampleRate);
    const auto sinOmega = std::sin (omega);
    const auto cosOmega = std::cos (omega);
    const auto alpha = sinOmega / (2.0f * safeQ);
    const auto b0 = (1.0f + cosOmega) * 0.5f;
    const auto b1 = -(1.0f + cosOmega);
    const auto b2 = (1.0f + cosOmega) * 0.5f;
    const auto a0 = 1.0f + alpha;
    const auto a1 = -2.0f * cosOmega;
    const auto a2 = 1.0f - alpha;

    filter.b0 = b0 / a0;
    filter.b1 = b1 / a0;
    filter.b2 = b2 / a0;
    filter.a1 = a1 / a0;
    filter.a2 = a2 / a0;
}

} // namespace voxchord
