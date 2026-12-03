#pragma once

// Synthetic test signals shared by the processor regression tests and the replay
// harness (directions/2026-12-03-detector-dip-logging.md). Moved unchanged from
// tests/ProcessorRegressionMain.cpp.

#include <array>
#include <cmath>
#include <utility>
#include <vector>

#include <juce_core/juce_core.h>

namespace voxchord::testsignals
{
struct Formant
{
    double hz, bandwidthHz;
};
using Vowel = std::array<Formant, 3>;
inline constexpr Vowel vowelA {{ { 730.0, 90.0 }, { 1090.0, 110.0 }, { 2440.0, 170.0 } }};
inline constexpr Vowel vowelI {{ { 270.0, 60.0 }, { 2290.0, 100.0 }, { 3010.0, 120.0 } }};
inline constexpr Vowel vowelU {{ { 300.0, 60.0 }, { 870.0, 90.0 }, { 2240.0, 120.0 } }};

inline std::vector<float> normalisedRms (std::vector<double> signal, double targetRms)
{
    auto energy = 0.0;
    for (const auto s : signal)
        energy += s * s;
    const auto gain = targetRms / std::sqrt (energy / static_cast<double> (signal.size()));
    std::vector<float> result (signal.size());
    for (size_t i = 0; i < signal.size(); ++i)
        result[i] = static_cast<float> (signal[i] * gain);
    return result;
}

// Harmonic series (amplitude 1/k up to 5 kHz) shaped by three two-pole formant resonances.
inline std::vector<float> makeVowel (double f0, const Vowel& vowel, int length, double sampleRate, double rms)
{
    std::vector<double> signal (static_cast<size_t> (length), 0.0);
    for (int k = 1; k * f0 < 5000.0; ++k)
    {
        const auto f = k * f0;
        auto gain = 1.0 / k;
        for (const auto& formant : vowel)
        {
            const auto x = f / formant.hz;
            gain /= std::sqrt ((1.0 - x * x) * (1.0 - x * x)
                               + std::pow (f * formant.bandwidthHz / (formant.hz * formant.hz), 2.0));
        }
        for (int i = 0; i < length; ++i)
            signal[static_cast<size_t> (i)] += gain * std::sin (2.0 * juce::MathConstants<double>::pi * f * i / sampleRate);
    }
    return normalisedRms (std::move (signal), rms);
}

// Sawtooth-like bass: harmonics 1..count with amplitude 1/k.
inline std::vector<float> makeBass (double f0, int harmonics, int length, double sampleRate, double rms)
{
    std::vector<double> signal (static_cast<size_t> (length), 0.0);
    for (int k = 1; k <= harmonics; ++k)
        for (int i = 0; i < length; ++i)
            signal[static_cast<size_t> (i)] += std::sin (2.0 * juce::MathConstants<double>::pi * k * f0 * i / sampleRate) / k;
    return normalisedRms (std::move (signal), rms);
}

} // namespace voxchord::testsignals
