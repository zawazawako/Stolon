#pragma once

#include <memory>

// YIN の差分関数を求めるカーネル。
//
//   d(tau) = sum_{j=0}^{frameLength-1-tau} (frame[j] - frame[j+tau])^2,  d(0) = 0
//
// 同じ式を 3 通りで実装している。違うのは丸め誤差だけ
//  - reference: 元のスカラーのループ。0.6.2 とビット単位で一致する
//  - simd:      SSE2 で 4 レーン、累算器 4 本。足す順序が違うだけで、結果は毎回同じ
//  - fft:       ゼロ詰めした実 FFT で自己相関を求め、2 乗の累積和と組み合わせる
// プラグインの既定は fft。0.6.4 で simd とのブラインドの聴き比べで選んだ。
// 検出器はプロセス全体の設定を prepare() で 1 回読む。プラグインは設定を変えず、テスト用の道具が prepare の前に変える。
//
// どのカーネルも計算中にメモリを確保しない。fft は prepare() で確保する。
// JUCE のフォールバックの FFT は 4096 点で 1 回あたり約 32 KB のスタックを使う (alloca)。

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

// どのカーネルも difference[0] = 0 と tau = 1 .. maxTau の difference[tau] を書く。maxTau より上は書かない。
// 前提: 1 <= maxTau <= frameLength - 1
void computeYinDifferenceReference (const float* frame, int frameLength, int maxTau, float* difference) noexcept;
void computeYinDifferenceSimd (const float* frame, int frameLength, int maxTau, float* difference) noexcept;

// fft カーネル。FFT と作業用の配列を持つ
class YinDifferenceFft
{
public:
    YinDifferenceFft();
    ~YinDifferenceFft();

    YinDifferenceFft (const YinDifferenceFft&) = delete;
    YinDifferenceFft& operator= (const YinDifferenceFft&) = delete;

    // メモリを確保するので、オーディオスレッドでは呼ばない
    void prepare (int frameLength);
    bool isPreparedFor (int frameLength) const noexcept;

    // この frameLength で prepare していなければ reference で計算する
    void compute (const float* frame, int frameLength, int maxTau, float* difference) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace voxchord
