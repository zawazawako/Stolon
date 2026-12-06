#pragma once

#include <memory>

// 白色化した周期性 d'w。テスト用の道具だけが使う。
//
// フレームに Hann 窓をかけて 2 × frameLength にゼロ詰めし、パワースペクトルに帯域ごとの重みをかける。
// 帯域は Klapuri 2006 の三角形の 30 帯域で、nu = 0.33。逆変換で自己相関を得て、
// 窓自身の自己相関で割ると rho(tau) になる (Boersma 1993)。
// d_w = max(0, 1 - rho) に検出器の CMNDF と同じ累積平均の正規化をかける。
//
//  - flat: どの帯域のゲインも 1。検出器の d' とスケールが合うかの確認用
//  - cut:  全帯域の電力の q = 0.10 を超える帯域だけを弱める。q × 全体を超えた分を dB で nu 倍に縮める。
//          強める帯域はない
//
// 検出器は d'w を読まない。フレームのログに書くだけ。
//
// prepare() はメモリを確保するので、オーディオスレッドでは呼ばない。compute() は確保もロックもしない。
// JUCE のフォールバックの FFT は YinDifferenceFft と同じく、4096 点で 1 回あたり約 32 KB のスタックを使う。

namespace voxchord
{
class WhitenedPeriodicity
{
public:
    WhitenedPeriodicity();
    ~WhitenedPeriodicity();

    WhitenedPeriodicity (const WhitenedPeriodicity&) = delete;
    WhitenedPeriodicity& operator= (const WhitenedPeriodicity&) = delete;

    // メモリを確保するので、オーディオスレッドでは呼ばない
    void prepare (int frameLength, double analysisRateHz);
    bool isPreparedFor (int frameLength) const noexcept;

    // dPrimeW[0] = 1 と tau = 1 .. maxTau の dPrimeW[tau] を書く。maxTau より上は書かない。
    // この frameLength で prepare していなければ 1 で埋める
    void compute (const float* frame, int frameLength, int maxTau, bool cut, float* dPrimeW) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace voxchord
