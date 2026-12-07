#include "YinDifference.h"

#include "FftHelpers.h"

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
    // プロセス全体の設定。検出器が prepare() で読む
    std::atomic<int> yinKernelSetting { static_cast<int> (YinKernel::fft) };
} // namespace

const char* getYinKernelName (YinKernel kernel) noexcept
{
    switch (kernel)
    {
        case YinKernel::reference: return "reference";
        case YinKernel::simd:      return "simd";
        case YinKernel::fft:       return "fft";
    }
    return "simd"; // 範囲外の値は検出器 (SimpleChoirEngine.cpp の switch) と同じく simd として扱う
}

void setYinKernel (YinKernel kernel) noexcept
{
    yinKernelSetting.store (static_cast<int> (kernel), std::memory_order_relaxed);
}

YinKernel getYinKernel() noexcept
{
    return static_cast<YinKernel> (yinKernelSetting.load (std::memory_order_relaxed));
}

// 0.6.2 の検出器のループをそのまま移したもの。float でインデックス順に足すので、結果はビット単位で一致する
void computeYinDifferenceReference (const float* frame, int frameLength, int maxTau, float* difference) noexcept
{
    difference[0] = 0.0f;

    for (int tau = 1; tau <= maxTau; ++tau)
    {
        auto sum = 0.0f;
        const int compareSamples = frameLength - tau;

        for (int index = 0; index < compareSamples; ++index)
        {
            const auto delta = frame[index] - frame[index + tau];
            sum += delta * delta;
        }

        difference[tau] = sum;
    }
}

// SSE2 版。SSE2 がなければ reference で計算する
void computeYinDifferenceSimd (const float* frame, int frameLength, int maxTau, float* difference) noexcept
{
   #if VOXCHORD_YIN_HAS_SSE2
    difference[0] = 0.0f;

    for (int tau = 1; tau <= maxTau; ++tau)
    {
        const int count = frameLength - tau;
        const auto* a = frame;
        const auto* b = frame + tau;

        auto acc0 = _mm_setzero_ps();
        auto acc1 = _mm_setzero_ps();
        auto acc2 = _mm_setzero_ps();
        auto acc3 = _mm_setzero_ps();
        int i = 0;

        // 16 サンプルずつ、4 本の累算器に足す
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

        // 残りを 4 サンプルずつ
        for (; i + 4 <= count; i += 4)
        {
            const auto d = _mm_sub_ps (_mm_loadu_ps (a + i), _mm_loadu_ps (b + i));
            acc0 = _mm_add_ps (acc0, _mm_mul_ps (d, d));
        }

        // 累算器とレーンを決まった順に足し、端数の 0〜3 サンプルを足す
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
          order (zeroPaddedFftOrder (frameLengthToUse)),
          size (1 << order),
          fft (order),
          work (static_cast<size_t> (2 * size), 0.0f),
          prefix (static_cast<size_t> (frameLengthToUse + 1), 0.0)
    {
    }

    const int frameLength;
    // N = 2^order >= 2 × frameLength。どの maxTau でも N >= frameLength + maxTau なので、循環相関が折り返さない
    const int order;
    const int size;
    juce::dsp::FFT fft;
    std::vector<float> work;
    std::vector<double> prefix;
};

YinDifferenceFft::YinDifferenceFft() = default;
YinDifferenceFft::~YinDifferenceFft() = default;

// この frameLength 用の FFT と作業用の配列を作る。同じ長さで作ってあれば何もしない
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

// d(tau) = (先頭 frameLength - tau 個の 2 乗和) + (末尾 frameLength - tau 個の 2 乗和) - 2 r(tau)。
// r は自己相関で、FFT で求める
void YinDifferenceFft::compute (const float* frame, int frameLength, int maxTau, float* difference) noexcept
{
    jassert (isPreparedFor (frameLength));

    auto& prefix = impl->prefix;
    auto* work = impl->work.data();
    const int size = impl->size;

    // 2 乗の累積和を double で求める
    prefix[0] = 0.0;
    for (int k = 0; k < frameLength; ++k)
    {
        const auto x = static_cast<double> (frame[k]);
        prefix[static_cast<size_t> (k + 1)] = prefix[static_cast<size_t> (k)] + x * x;
    }

    // フレームをゼロ詰めする
    std::copy (frame, frame + frameLength, work);
    std::fill (work + frameLength, work + 2 * size, 0.0f);

    // r(tau) = IFFT(|FFT(x)|^2)
    forwardTransformToPower (impl->fft, work);
    impl->fft.performRealOnlyInverseTransform (work); // JUCE の逆変換は 1/N 倍されている

    // d(tau) を組み立てる。桁落ちで負になった値は 0 にする
    const auto total = prefix[static_cast<size_t> (frameLength)];
    difference[0] = 0.0f;
    for (int tau = 1; tau <= maxTau; ++tau)
    {
        const auto head = prefix[static_cast<size_t> (frameLength - tau)];
        const auto tail = total - prefix[static_cast<size_t> (tau)];
        const auto d = head + tail - 2.0 * static_cast<double> (work[tau]);
        difference[tau] = static_cast<float> (std::max (d, 0.0));
    }
}
} // namespace voxchord
