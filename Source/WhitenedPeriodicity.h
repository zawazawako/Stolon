#pragma once

#include <memory>

// Whitened periodicity d'w for test tools only (directions/2026-12-04-w0-whitening-record.md).
//
// The frame is Hann-windowed and zero-padded to 2 x frameLength, its power
// spectrum is weighted per band (Klapuri 2006, 30 triangular bands, nu = 0.33),
// and the inverse transform gives an autocorrelation. Dividing by the window's
// own autocorrelation (Boersma 1993) gives rho(tau); d_w = max(0, 1 - rho) goes
// through the same cumulative-mean normalisation as the detector's CMNDF.
//
//  - flat: every band gain is 1 (a check of the scale against the detector's d').
//  - cut:  only a band holding more than q = 0.10 of the total band power is
//          attenuated: its power excess over q x total shrinks to the power nu in
//          dB. No band is ever raised.
//
// The detector never reads d'w; it is written to the frame log only.
//
// Realtime safety: prepare() allocates (not on the audio thread). compute() does
// not allocate or lock; the JUCE fallback FFT uses ~32 KB of stack per transform
// at 4096 points, as in YinDifferenceFft.

namespace voxchord
{
class WhitenedPeriodicity
{
public:
    WhitenedPeriodicity();
    ~WhitenedPeriodicity();

    WhitenedPeriodicity (const WhitenedPeriodicity&) = delete;
    WhitenedPeriodicity& operator= (const WhitenedPeriodicity&) = delete;

    // Allocates; not on the audio thread.
    void prepare (int frameLength, double analysisRateHz);
    bool isPreparedFor (int frameLength) const noexcept;

    // Writes dPrimeW[0] = 1 and dPrimeW[tau] for tau = 1 .. maxTau. Entries above
    // maxTau are not written. Not prepared for this frame length: fills 1.
    void compute (const float* frame, int frameLength, int maxTau, bool cut, float* dPrimeW) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace voxchord
