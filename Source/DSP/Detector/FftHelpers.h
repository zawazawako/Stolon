#pragma once

#include <juce_dsp/juce_dsp.h>

// YinDifferenceFft と WhitenedPeriodicity が共有する FFT の小さな関数。
// どちらもフレームを 2 × frameLength 以上にゼロ詰めし、パワースペクトルを逆変換して自己相関を得る。

namespace voxchord
{
// 2^order >= 2 × frameLength となる最小の order
inline int zeroPaddedFftOrder (int frameLength) noexcept
{
    int result = 1;
    while ((1 << result) < 2 * frameLength)
        ++result;
    return result;
}

// work を実数の順変換にかけ、ビン 0 .. N/2 の |X|^2 を re の位置に書き、im の位置を 0 にする。
// 変換後のビンは re と im が交互に並ぶ。work の長さは 2 × fft.getSize()
inline void forwardTransformToPower (const juce::dsp::FFT& fft, float* work) noexcept
{
    const int size = fft.getSize();

    fft.performRealOnlyForwardTransform (work, true);
    for (int k = 0; k <= size / 2; ++k)
    {
        const float re = work[2 * k];
        const float im = work[2 * k + 1];
        work[2 * k] = re * re + im * im;
        work[2 * k + 1] = 0.0f;
    }
}
} // namespace voxchord
