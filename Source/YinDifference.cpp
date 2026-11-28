#include "YinDifference.h"

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <atomic>
#include <vector>

#if defined (_M_X64) || defined (_M_AMD64) || defined (__SSE2__) || (defined (_M_IX86_FP) && _M_IX86_FP >= 2)
 #define VOXCHORD_YIN_HAS_SSE2 1
 #include <xmmintrin.h>
#else
 #define VOXCHORD_YIN_HAS_SSE2 0
#endif

namespace voxchord
{
namespace
{
    std::atomic<int> yinKernelSetting { static_cast<int> (YinKernel::simd) };
} // namespace

const char* getYinKernelName (YinKernel kernel) noexcept
{
    switch (kernel)
    {
        case YinKernel::reference: return "reference";
        case YinKernel::simd:      return "simd";
        case YinKernel::fft:       return "fft";
    }
    return "simd";
}

void setYinKernel (YinKernel kernel) noexcept
{
    yinKernelSetting.store (static_cast<int> (kernel), std::memory_order_relaxed);
}

YinKernel getYinKernel() noexcept
{
    return static_cast<YinKernel> (yinKernelSetting.load (std::memory_order_relaxed));
}

// The loop moved verbatim from SimpleChoirEngine::SimplePitchDetector::detectPitchYin()
// (0.6.2): float accumulation in index order, so results are bit-identical.
void computeYinDifferenceReference (const float* frame, int frameLength, int maxTau, float* difference) noexcept
{
    difference[0] = 0.0f;

    for (auto tau = 1; tau <= maxTau; ++tau)
    {
        auto sum = 0.0f;
        const auto compareSamples = frameLength - tau;

        for (auto index = 0; index < compareSamples; ++index)
        {
            const auto delta = frame[index] - frame[index + tau];
            sum += delta * delta;
        }

        difference[tau] = sum;
    }
}

void computeYinDifferenceSimd (const float* frame, int frameLength, int maxTau, float* difference) noexcept
{
   #if VOXCHORD_YIN_HAS_SSE2
    difference[0] = 0.0f;

    for (auto tau = 1; tau <= maxTau; ++tau)
    {
        const auto count = frameLength - tau;
        const auto* a = frame;
        const auto* b = frame + tau;

        auto acc0 = _mm_setzero_ps();
        auto acc1 = _mm_setzero_ps();
        auto acc2 = _mm_setzero_ps();
        auto acc3 = _mm_setzero_ps();
        auto i = 0;

        for (; i + 16 <= count; i += 16)
        {
            const auto d0 = _mm_sub_ps (_mm_loadu_ps (a + i),      _mm_loadu_ps (b + i));
            const auto d1 = _mm_sub_ps (_mm_loadu_ps (a + i + 4),  _mm_loadu_ps (b + i + 4));
            const auto d2 = _mm_sub_ps (_mm_loadu_ps (a + i + 8),  _mm_loadu_ps (b + i + 8));
            const auto d3 = _mm_sub_ps (_mm_loadu_ps (a + i + 12), _mm_loadu_ps (b + i + 12));
            acc0 = _mm_add_ps (acc0, _mm_mul_ps (d0, d0));
            acc1 = _mm_add_ps (acc1, _mm_mul_ps (d1, d1));
            acc2 = _mm_add_ps (acc2, _mm_mul_ps (d2, d2));
            acc3 = _mm_add_ps (acc3, _mm_mul_ps (d3, d3));
        }

        for (; i + 4 <= count; i += 4)
        {
            const auto d = _mm_sub_ps (_mm_loadu_ps (a + i), _mm_loadu_ps (b + i));
            acc0 = _mm_add_ps (acc0, _mm_mul_ps (d, d));
        }

        const auto acc = _mm_add_ps (_mm_add_ps (acc0, acc1), _mm_add_ps (acc2, acc3));
        alignas (16) float lanes[4];
        _mm_store_ps (lanes, acc);
        auto sum = (lanes[0] + lanes[1]) + (lanes[2] + lanes[3]);

        for (; i < count; ++i)
        {
            const auto delta = a[i] - b[i];
            sum += delta * delta;
        }

        difference[tau] = sum;
    }
   #else
    computeYinDifferenceReference (frame, frameLength, maxTau, difference);
   #endif
}

struct YinDifferenceFft::Impl
{
    explicit Impl (int frameLengthToUse)
        : frameLength (frameLengthToUse),
          order (orderFor (frameLengthToUse)),
          size (1 << order),
          fft (order),
          work (static_cast<size_t> (2 * size), 0.0f),
          prefix (static_cast<size_t> (frameLengthToUse + 1), 0.0)
    {
    }

    // Smallest order with 2^order >= 2 * frameLength, so N >= frameLength + maxTau
    // for every allowed maxTau and the circular correlation never wraps.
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
    std::vector<float> work;
    std::vector<double> prefix;
};

YinDifferenceFft::YinDifferenceFft() = default;
YinDifferenceFft::~YinDifferenceFft() = default;

void YinDifferenceFft::prepare (int frameLength)
{
    if (isPreparedFor (frameLength))
        return;

    impl = std::make_unique<Impl> (frameLength);
}

bool YinDifferenceFft::isPreparedFor (int frameLength) const noexcept
{
    return impl != nullptr && impl->frameLength == frameLength;
}

void YinDifferenceFft::compute (const float* frame, int frameLength, int maxTau, float* difference) noexcept
{
    if (! isPreparedFor (frameLength))
    {
        computeYinDifferenceReference (frame, frameLength, maxTau, difference);
        return;
    }

    auto& prefix = impl->prefix;
    auto* work = impl->work.data();
    const auto size = impl->size;

    // 1. Prefix sums of the squared samples (double).
    prefix[0] = 0.0;
    for (auto k = 0; k < frameLength; ++k)
    {
        const auto x = static_cast<double> (frame[k]);
        prefix[static_cast<size_t> (k + 1)] = prefix[static_cast<size_t> (k)] + x * x;
    }

    // 2. Zero-padded frame.
    std::copy (frame, frame + frameLength, work);
    std::fill (work + frameLength, work + 2 * size, 0.0f);

    // 3-5. r(tau) = IFFT(|FFT(x)|^2): bins 0 .. N/2 are interleaved (re, im).
    impl->fft.performRealOnlyForwardTransform (work, true);
    for (auto k = 0; k <= size / 2; ++k)
    {
        const auto re = work[2 * k];
        const auto im = work[2 * k + 1];
        work[2 * k] = re * re + im * im;
        work[2 * k + 1] = 0.0f;
    }
    impl->fft.performRealOnlyInverseTransform (work); // JUCE scales the inverse by 1/N

    // 6. d(tau) = eHead + eTail - 2 r(tau).
    const auto total = prefix[static_cast<size_t> (frameLength)];
    difference[0] = 0.0f;
    for (auto tau = 1; tau <= maxTau; ++tau)
    {
        const auto head = prefix[static_cast<size_t> (frameLength - tau)];
        const auto tail = total - prefix[static_cast<size_t> (tau)];
        const auto d = head + tail - 2.0 * static_cast<double> (work[tau]);
        difference[tau] = static_cast<float> (std::max (d, 0.0));
    }
}
} // namespace voxchord
