#pragma once

#include <memory>

// YIN difference function kernels (directions/2026-11-28-yin-kernels.md).
//
//   d(tau) = sum_{j=0}^{frameLength-1-tau} (frame[j] - frame[j+tau])^2,  d(0) = 0
//
// Three implementations of the same formula:
//  - reference: the original scalar loop, bit-identical to 0.6.2;
//  - simd:      SSE2, four lanes and four accumulators (only the summation
//               order differs; deterministic);
//  - fft:       autocorrelation by a zero-padded real FFT, combined with
//               prefix sums of the squared samples.
// The plugin default is fft (0.6.4, chosen by blind listening against simd).
// The pitch detector reads the process-wide choice once in prepare(). Plugin
// code never changes it; test tools set it before preparing a processor.
//
// Realtime safety: no kernel allocates while computing. The fft kernel
// allocates in prepare() and its JUCE fallback FFT uses ~32 KB of stack
// (alloca) per transform at 4096 points.

namespace voxchord
{
enum class YinKernel
{
    reference = 0,
    simd = 1,
    fft = 2
};

const char* getYinKernelName (YinKernel kernel) noexcept;

void setYinKernel (YinKernel kernel) noexcept;
YinKernel getYinKernel() noexcept;

// All kernels write difference[0] = 0 and difference[tau] for tau = 1 .. maxTau.
// Preconditions: 1 <= maxTau <= frameLength - 1. Entries above maxTau are not written.
void computeYinDifferenceReference (const float* frame, int frameLength, int maxTau, float* difference) noexcept;
void computeYinDifferenceSimd (const float* frame, int frameLength, int maxTau, float* difference) noexcept;

class YinDifferenceFft
{
public:
    YinDifferenceFft();
    ~YinDifferenceFft();

    YinDifferenceFft (const YinDifferenceFft&) = delete;
    YinDifferenceFft& operator= (const YinDifferenceFft&) = delete;

    // Allocates; not on the audio thread.
    void prepare (int frameLength);
    bool isPreparedFor (int frameLength) const noexcept;

    // Falls back to the reference kernel if not prepared for frameLength.
    void compute (const float* frame, int frameLength, int maxTau, float* difference) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace voxchord
