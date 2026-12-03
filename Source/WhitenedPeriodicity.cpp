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
    // Klapuri, "Multiple Fundamental Frequency Estimation by Summing Harmonic
    // Amplitudes", ISMIR 2006, section 2.1: bands b = 1 .. 30 with triangular power
    // responses from c_{b-1} to c_{b+1}, c_b = 229 (10^((b+1)/21.4) - 1) Hz, and
    // gains sigma_b^(nu - 1) with nu = 0.33, interpolated linearly between centres.
    constexpr int bandCount = 30;           // bands 1 .. 30; edges c_0 .. c_31
    constexpr double whiteningNu = 0.33;
    // cut only (not in the paper; directions/2026-12-04-w0-whitening-record.md, an
    // estimate from the proposal's section 4.3): bands above this share of the
    // total band power are attenuated, no band is raised.
    constexpr double cutReferenceShare = 0.10;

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
        // 1. Periodic Hann window.
        const auto w = static_cast<double> (frameLength);
        for (auto n = 0; n < frameLength; ++n)
            window[static_cast<size_t> (n)] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * n / w));

        // 2. a[0] / a[tau], a = the window's autocorrelation.
        std::vector<double> a (static_cast<size_t> (frameLength / 2 + 1), 0.0);
        for (size_t tau = 0; tau < a.size(); ++tau)
        {
            auto sum = 0.0;
            for (auto n = 0; n + static_cast<int> (tau) < frameLength; ++n)
            {
                const auto h0 = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * n / w);
                const auto h1 = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (n + static_cast<double> (tau)) / w);
                sum += h0 * h1;
            }
            a[tau] = sum;
        }
        for (size_t tau = 0; tau < a.size(); ++tau)
            windowNorm[tau] = a[tau] > 0.0 ? static_cast<float> (a[0] / a[tau]) : 0.0f;

        // 3-4. Bin -> band tables. Edges c_0 .. c_31.
        std::array<double, bandCount + 2> edge {};
        for (auto b = 0; b <= bandCount + 1; ++b)
            edge[static_cast<size_t> (b)] = bandCentreHz (b);

        for (auto k = 0; k <= size / 2; ++k)
        {
            const auto f = k * analysisRateHz / size;
            const auto index = static_cast<size_t> (k);

            // Power to bands: f in [c_b, c_{b+1}) gives (1 - frac) to band b and frac
            // to band b + 1; shares for b = 0 and b = 31 are dropped.
            if (f >= edge.front() && f < edge.back())
            {
                auto b = 0;
                while (f >= edge[static_cast<size_t> (b + 1)])
                    ++b;
                bandLower[index] = b;
                bandFrac[index] = static_cast<float> ((f - edge[static_cast<size_t> (b)])
                                                      / (edge[static_cast<size_t> (b + 1)] - edge[static_cast<size_t> (b)]));
            }

            // Gain interpolation between band centres; the end gains hold outside c_1 .. c_30.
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
                auto b = 1;
                while (f >= edge[static_cast<size_t> (b + 1)])
                    ++b;
                gainLower[index] = b;
                gainFrac[index] = static_cast<float> ((f - edge[static_cast<size_t> (b)])
                                                      / (edge[static_cast<size_t> (b + 1)] - edge[static_cast<size_t> (b)]));
            }
        }
    }

    // N = 2 x frameLength (Klapuri's zero-padding to twice the frame).
    static int orderFor (int frameLengthToUse)
    {
        auto result = 1;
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
    std::vector<int> bandLower;   // band b with c_b <= f_k < c_{b+1}; -1 = outside c_0 .. c_31
    std::vector<float> bandFrac;
    std::vector<int> gainLower;   // 1 .. 29
    std::vector<float> gainFrac;
    std::vector<float> work;
    std::array<double, bandCount + 2> bandPower {};
    std::array<double, bandCount + 2> bandGain {}; // amplitude gain gamma_b, b = 1 .. 30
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

    // 1. Windowed, zero-padded frame.
    for (auto n = 0; n < frameLength; ++n)
        work[n] = d.window[static_cast<size_t> (n)] * frame[n];
    std::fill (work + frameLength, work + 2 * size, 0.0f);

    // 2. Power spectrum, bins 0 .. N/2 (interleaved re, im; the power goes into re).
    d.fft.performRealOnlyForwardTransform (work, true);
    for (auto k = 0; k <= size / 2; ++k)
    {
        const auto re = work[2 * k];
        const auto im = work[2 * k + 1];
        work[2 * k] = re * re + im * im;
        work[2 * k + 1] = 0.0f;
    }

    // 3. Band powers S_b, b = 1 .. 30.
    d.bandPower.fill (0.0);
    for (auto k = 0; k <= size / 2; ++k)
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
    for (auto b = 1; b <= bandCount; ++b)
        total += d.bandPower[static_cast<size_t> (b)];

    // 4. Amplitude gains: 1 everywhere (flat), or (S_b / (q S_tot))^((nu - 1) / 2) above q (cut).
    const auto reference = cutReferenceShare * total;
    for (auto b = 1; b <= bandCount; ++b)
    {
        const auto power = d.bandPower[static_cast<size_t> (b)];
        d.bandGain[static_cast<size_t> (b)] = (cut && total > 0.0 && power > reference)
                                                  ? std::pow (power / reference, 0.5 * (whiteningNu - 1.0))
                                                  : 1.0;
    }

    // 5-6. Weighted power -> autocorrelation.
    for (auto k = 0; k <= size / 2; ++k)
    {
        const auto index = static_cast<size_t> (k);
        const auto lower = static_cast<size_t> (d.gainLower[index]);
        const auto frac = static_cast<double> (d.gainFrac[index]);
        const auto gain = (1.0 - frac) * d.bandGain[lower] + frac * d.bandGain[lower + 1];
        work[2 * k] = static_cast<float> (gain * gain * static_cast<double> (work[2 * k]));
    }
    d.fft.performRealOnlyInverseTransform (work);

    // 7-9. rho(tau), d_w = max(0, 1 - rho), cumulative-mean normalisation.
    dPrimeW[0] = 1.0f;
    const auto r0 = work[0];
    if (! (r0 > 0.0f))
    {
        std::fill (dPrimeW + 1, dPrimeW + maxTau + 1, 1.0f);
        return;
    }

    const auto lastNormalised = static_cast<int> (d.windowNorm.size()) - 1;
    auto runningSum = 0.0f;
    for (auto tau = 1; tau <= maxTau; ++tau)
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
