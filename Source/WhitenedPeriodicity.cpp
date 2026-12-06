#include "WhitenedPeriodicity.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <juce_dsp/juce_dsp.h>

namespace voxchord
{
namespace
{
    // 帯域は Klapuri, "Multiple Fundamental Frequency Estimation by Summing Harmonic
    // Amplitudes", ISMIR 2006 の 2.1 節のもの。帯域 b = 1 .. 30 は c_{b-1} から c_{b+1} までの
    // 三角形の電力応答を持ち、c_b = 229 (10^((b+1)/21.4) - 1) Hz。
    // 論文のゲインは sigma_b^(nu - 1)、nu = 0.33 で、中心周波数の間を線形補間する
    constexpr int bandCount = 30;           // 帯域 1 .. 30。端は c_0 .. c_31
    constexpr double whiteningNu = 0.33;
    // cut だけで使う値で、論文にはない。全帯域の電力に対してこの割合を超えた帯域だけを弱め、強める帯域はない
    constexpr double cutReferenceShare = 0.10;

    // 帯域 b の中心周波数 c_b
    double bandCentreHz (int b) noexcept
    {
        return 229.0 * (std::pow (10.0, (b + 1) / 21.4) - 1.0);
    }
}

struct WhitenedPeriodicity::Impl
{
    Impl (int frameLengthToUse, double analysisRateHz)
        : frameLength (frameLengthToUse),
          order (orderFor (frameLengthToUse)),
          size (1 << order),
          fft (order),
          window (static_cast<size_t> (frameLengthToUse), 0.0f),
          windowNorm (static_cast<size_t> (frameLengthToUse / 2 + 1), 0.0f),
          bandLower (static_cast<size_t> (size / 2 + 1), -1),
          bandFrac (static_cast<size_t> (size / 2 + 1), 0.0f),
          gainLower (static_cast<size_t> (size / 2 + 1), 1),
          gainFrac (static_cast<size_t> (size / 2 + 1), 0.0f),
          work (static_cast<size_t> (2 * size), 0.0f)
    {
        // 周期的な Hann 窓
        const auto w = static_cast<double> (frameLength);
        for (int n = 0; n < frameLength; ++n)
            window[static_cast<size_t> (n)] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * n / w));

        // 窓の自己相関 a から a[0] / a[tau] を求める。tau は frameLength / 2 まで
        std::vector<double> a (static_cast<size_t> (frameLength / 2 + 1), 0.0);
        for (size_t tau = 0; tau < a.size(); ++tau)
        {
            auto sum = 0.0;
            for (int n = 0; n + static_cast<int> (tau) < frameLength; ++n)
            {
                const auto h0 = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * n / w);
                const auto h1 = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (n + static_cast<double> (tau)) / w);
                sum += h0 * h1;
            }
            a[tau] = sum;
        }
        for (size_t tau = 0; tau < a.size(); ++tau)
            windowNorm[tau] = a[tau] > 0.0 ? static_cast<float> (a[0] / a[tau]) : 0.0f;

        // ビンから帯域への表。端は c_0 .. c_31
        std::array<double, bandCount + 2> edge {};
        for (int b = 0; b <= bandCount + 1; ++b)
            edge[static_cast<size_t> (b)] = bandCentreHz (b);

        for (int k = 0; k <= size / 2; ++k)
        {
            const auto f = k * analysisRateHz / size;
            const auto index = static_cast<size_t> (k);

            // 電力の振り分け。c_b <= f < c_{b+1} なら帯域 b に (1 - frac)、帯域 b + 1 に frac を足す。
            // 帯域 0 と 31 に入った分は使わない
            if (f >= edge.front() && f < edge.back())
            {
                int b = 0;
                while (f >= edge[static_cast<size_t> (b + 1)])
                    ++b;
                bandLower[index] = b;
                bandFrac[index] = static_cast<float> ((f - edge[static_cast<size_t> (b)])
                                                      / (edge[static_cast<size_t> (b + 1)] - edge[static_cast<size_t> (b)]));
            }

            // ゲインは中心周波数の間で補間する。c_1 .. c_30 の外は端の帯域のゲインのまま
            if (f <= edge[1])
            {
                gainLower[index] = 1;
                gainFrac[index] = 0.0f;
            }
            else if (f >= edge[bandCount])
            {
                gainLower[index] = bandCount - 1;
                gainFrac[index] = 1.0f;
            }
            else
            {
                int b = 1;
                while (f >= edge[static_cast<size_t> (b + 1)])
                    ++b;
                gainLower[index] = b;
                gainFrac[index] = static_cast<float> ((f - edge[static_cast<size_t> (b)])
                                                      / (edge[static_cast<size_t> (b + 1)] - edge[static_cast<size_t> (b)]));
            }
        }
    }

    // N は 2 × frameLength 以上の最小の 2 のべき。Klapuri と同じくフレームの 2 倍にゼロ詰めする
    static int orderFor (int frameLengthToUse)
    {
        int result = 1;
        while ((1 << result) < 2 * frameLengthToUse)
            ++result;
        return result;
    }

    const int frameLength;
    const int order;
    const int size;
    juce::dsp::FFT fft;
    std::vector<float> window;
    std::vector<float> windowNorm;
    std::vector<int> bandLower;   // c_b <= f_k < c_{b+1} となる帯域 b。c_0 .. c_31 の外は -1
    std::vector<float> bandFrac;
    std::vector<int> gainLower;   // 1 .. 29
    std::vector<float> gainFrac;
    std::vector<float> work;
    std::array<double, bandCount + 2> bandPower {};
    std::array<double, bandCount + 2> bandGain {}; // 振幅のゲイン gamma_b。b = 1 .. 30
};

WhitenedPeriodicity::WhitenedPeriodicity() = default;
WhitenedPeriodicity::~WhitenedPeriodicity() = default;

void WhitenedPeriodicity::prepare (int frameLength, double analysisRateHz)
{
    impl = std::make_unique<Impl> (frameLength, analysisRateHz);
}

bool WhitenedPeriodicity::isPreparedFor (int frameLength) const noexcept
{
    return impl != nullptr && impl->frameLength == frameLength;
}

// 1 フレームの d'w を求める
void WhitenedPeriodicity::compute (const float* frame, int frameLength, int maxTau, bool cut, float* dPrimeW) noexcept
{
    if (! isPreparedFor (frameLength))
    {
        std::fill (dPrimeW, dPrimeW + maxTau + 1, 1.0f);
        return;
    }

    auto& d = *impl;
    auto* work = d.work.data();
    const auto size = d.size;

    // 窓をかけてゼロ詰めしたフレーム
    for (int n = 0; n < frameLength; ++n)
        work[n] = d.window[static_cast<size_t> (n)] * frame[n];
    std::fill (work + frameLength, work + 2 * size, 0.0f);

    // パワースペクトル。ビン 0 .. N/2 は re と im が交互に並び、電力を re の位置に書く
    d.fft.performRealOnlyForwardTransform (work, true);
    for (int k = 0; k <= size / 2; ++k)
    {
        const auto re = work[2 * k];
        const auto im = work[2 * k + 1];
        work[2 * k] = re * re + im * im;
        work[2 * k + 1] = 0.0f;
    }

    // 帯域の電力 S_b と、b = 1 .. 30 の合計
    d.bandPower.fill (0.0);
    for (int k = 0; k <= size / 2; ++k)
    {
        const auto b = d.bandLower[static_cast<size_t> (k)];
        if (b < 0)
            continue;

        const auto p = static_cast<double> (work[2 * k]);
        const auto frac = static_cast<double> (d.bandFrac[static_cast<size_t> (k)]);
        d.bandPower[static_cast<size_t> (b)] += (1.0 - frac) * p;
        d.bandPower[static_cast<size_t> (b + 1)] += frac * p;
    }

    auto total = 0.0;
    for (int b = 1; b <= bandCount; ++b)
        total += d.bandPower[static_cast<size_t> (b)];

    // 振幅のゲイン。flat はすべて 1。cut は q を超えた帯域だけ (S_b / (q S_tot))^((nu - 1) / 2)
    const auto reference = cutReferenceShare * total;
    for (int b = 1; b <= bandCount; ++b)
    {
        const auto power = d.bandPower[static_cast<size_t> (b)];
        d.bandGain[static_cast<size_t> (b)] = (cut && total > 0.0 && power > reference)
                                                  ? std::pow (power / reference, 0.5 * (whiteningNu - 1.0))
                                                  : 1.0;
    }

    // ゲインの 2 乗をかけた電力を逆変換して自己相関にする
    for (int k = 0; k <= size / 2; ++k)
    {
        const auto index = static_cast<size_t> (k);
        const auto lower = static_cast<size_t> (d.gainLower[index]);
        const auto frac = static_cast<double> (d.gainFrac[index]);
        const auto gain = (1.0 - frac) * d.bandGain[lower] + frac * d.bandGain[lower + 1];
        work[2 * k] = static_cast<float> (gain * gain * static_cast<double> (work[2 * k]));
    }
    d.fft.performRealOnlyInverseTransform (work);

    // rho(tau)、d_w = max(0, 1 - rho)、累積平均の正規化。
    // 無音などで r(0) が正でなければ 1 で埋める
    dPrimeW[0] = 1.0f;
    const auto r0 = work[0];
    if (! (r0 > 0.0f))
    {
        std::fill (dPrimeW + 1, dPrimeW + maxTau + 1, 1.0f);
        return;
    }

    // 窓の自己相関で割れるのは frameLength / 2 まで。その先は 1 にする
    const auto lastNormalised = static_cast<int> (d.windowNorm.size()) - 1;
    auto runningSum = 0.0f;
    for (int tau = 1; tau <= maxTau; ++tau)
    {
        if (tau > lastNormalised)
        {
            dPrimeW[tau] = 1.0f;
            continue;
        }

        const auto rho = (work[tau] / r0) * d.windowNorm[static_cast<size_t> (tau)];
        const auto dw = std::max (0.0f, 1.0f - rho);
        runningSum += dw;
        dPrimeW[tau] = runningSum > 0.0f ? dw * static_cast<float> (tau) / runningSum : 1.0f;
    }
}
} // namespace voxchord
