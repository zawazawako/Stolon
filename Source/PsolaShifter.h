#pragma once

#include <cstdint>
#include <vector>

// Experimental TD-PSOLA pitch shifter (branch exp/d3-psola, phase D3 trial).
//
// Streaming, single-voice, mono. All memory is allocated in prepare(); the
// process path is allocation-free, lock-free and exception-free so the class
// could later be hosted on the audio thread (realtime-rules compliant).
//
// Algorithm outline (classic pitch-scale-only TD-PSOLA, time scale = 1):
//  - Analysis pitch marks are laid down one input period apart. Each mark is
//    refined within a +/- period/4 search window around (previous mark + P):
//    among the (up to 4) tallest local maxima of a ~700 Hz lowpassed guide,
//    take the one whose preceding period of input best correlates with the
//    period preceding the previous mark, unless the tallest candidate is at
//    least 1.25x taller (directions/2026-11-30-psola-mark-correlation.md).
//    Without a usable correlation (no previous mark, no candidate, best
//    correlation < 0.5) the strongest guide peak is taken.
//  - Synthesis marks are laid down one *output* period (inputPeriod / ratio)
//    apart on the same timeline.
//  - For every synthesis mark the nearest finalized analysis mark is windowed
//    (Hann, half-width H) from the input ring and overlap-added into an output
//    accumulation ring together with the window itself; emitted samples are
//    normalized by the accumulated window sum.
//  - Grain half-width H = max(inputPeriod, min(outputPeriod, cap * inputPeriod)).
//    cap = 1 gives the low-latency mode (gaps appear below ratio 0.5);
//    cap >= 1/minRatio gives the quality mode (no gaps, more latency + smear).
//
// Latency is constant per prepare() configuration:
//    latency = Hlmax + Hrmax + Pmax/2 + margin (margin = 64 samples)
// where Hr = rightHalfWidthFactor * Hl (two-piece Hann window; factor 1.0 is
// the symmetric case). Worst-case values must be chosen up front
// (minInputF0Hz, minPitchRatio). The peak search lookahead is folded into the
// grain's extraction wait, and the Pmax/2 term pays for mark-phase
// quantization so every synthesis mark can use a mark within half a period of
// its position (content age averages zero; unison is exact reconstruction).
// Shrinking the right (future) half trades spectral sharpness for latency.
// See directions/0708_1.md, 0708_2.md and 0708_3.md.

namespace voxchord
{
// How analysis marks are refined (process-wide test setting, not a user
// parameter; read by PsolaShifter::prepare()). highestPeak is the rule before
// 0.6.9, kept for comparisons (VoxChordReplay --psola-marks).
enum class PsolaMarkRule
{
    highestPeak = 0,
    correlation = 1
};

const char* getPsolaMarkRuleName (PsolaMarkRule rule) noexcept;
void setPsolaMarkRule (PsolaMarkRule rule) noexcept;
PsolaMarkRule getPsolaMarkRule() noexcept;

// Diagnostics only (never read by the audio path): counts since prepare(). reset() keeps them.
struct PsolaMarkStats
{
    uint32_t marks = 0;      // analysis marks finalized
    uint32_t fallbacks = 0;  // marks taken by the strongest-peak rule under PsolaMarkRule::correlation
    uint32_t slips = 0;      // marks more than 0.1 period away from (previous mark + P)
};

class PsolaShifter final
{
public:
    void prepare (double sampleRate,
                  float minInputF0Hz,
                  float minPitchRatio,
                  float grainCapInputPeriods,
                  float rightHalfWidthFactor = 1.0f);
    void reset() noexcept;

    // ratio > 1 shifts up. Clamped to [1/16, 8]. Takes effect per grain.
    void setTargetPitchRatio (float ratio) noexcept;

    // Detected input fundamental in Hz; <= 0 holds the previous value.
    void setInputPitchHz (float f0Hz) noexcept;

    // D4 voiced/unvoiced split (directions/0708_8.md): 1 = fully voiced
    // (pitch-shifted output), 0 = unvoiced (latency-matched dry passthrough,
    // consonants/breath are not shifted). Crossfaded per sample (~15 ms).
    void setVoicedAmount (float amount) noexcept;

    void processBlock (const float* input, float* output, int numSamples) noexcept;

    int getLatencySamples() const noexcept { return latencySamples; }

    const PsolaMarkStats& getMarkStats() const noexcept { return markStats; }
    void resetMarkStats() noexcept { markStats = {}; }

private:
    void onSampleWritten() noexcept;
    void finalizeAnalysisMarksUpTo() noexcept;
    std::int64_t strongestGuidePeak (std::int64_t guess, int searchHalf) const noexcept;
    std::int64_t bestCorrelatedPeak (std::int64_t guess, int searchHalf) const noexcept;
    void placeReadyGrains() noexcept;
    void placeGrain (std::int64_t analysisMark, double synthesisMark,
                     int leftHalfWidth, int rightHalfWidth, float gain) noexcept;
    int currentGrainHalfWidth() const noexcept;
    int rightHalfWidthFor (int leftHalfWidth) const noexcept;
    float grainGainFor (int leftHalfWidth, int rightHalfWidth, double periodOut) const noexcept;

    static constexpr int ringSizePow2 = 17; // 131072 samples (~3 s @ 44.1 kHz)
    static constexpr int ringSize = 1 << ringSizePow2;
    static constexpr int ringMask = ringSize - 1;
    static constexpr int maxStoredMarks = 16;
    static constexpr float absoluteMinRatio = 1.0f / 16.0f;
    static constexpr float absoluteMaxRatio = 8.0f;

    // Mark correlation (directions/2026-11-30-psola-mark-correlation.md).
    // 4 candidates: on the 2026-11-30 recordings (106 take x note cells) the
    // same result as no limit, while 2 left two cells above 2 % slips; it also
    // bounds the cost in unvoiced stretches (up to 92 guide maxima per window).
    // 0.5: the best correlation of steady voiced marks stayed above 0.93 at the
    // 1st percentile, so only unvoiced frames and transitions fall back.
    // 1.25: re-anchor to the tallest candidate when it is at least this much
    // taller than the most consistent one. It cut marks away from the
    // strongest-peak marks (> 0.15 period, where that rule was stable) from
    // 7.9 % to 2.4 % with no cell above 2 % slips; 1.5 left 3.6 %.
    static constexpr int maxMarkCandidates = 4;
    static constexpr double minMarkCorrelation = 0.5;
    static constexpr float markReanchorRatio = 1.25f;
    static constexpr double markSlipFraction = 0.1;

    std::vector<float> inputRing;
    std::vector<float> guideRing; // ~700 Hz one-pole lowpass of the input; peak search runs on this
    std::vector<float> olaRing;
    std::vector<float> windowSumRing;
    std::int64_t storedMarks[maxStoredMarks] = {};
    int storedMarkCount = 0;

    double sampleRateHz = 44100.0;
    double inputPeriodSamples = 0.0;   // 0 until the first voiced pitch arrives
    double minPeriodSamples = 32.0;
    double maxPeriodSamples = 512.0;
    float currentRatio = 1.0f;
    float grainCapPeriods = 8.0f;
    float rightFactor = 1.0f;
    float guideCoefficient = 0.1f;
    float guideState = 0.0f;
    // Slow loudness normalization (~250 ms): matches wet RMS to input RMS so
    // material-dependent spectral-envelope loss (high targets on dark voices)
    // is compensated adaptively; the per-grain static gain stays as the fast
    // first-order term (directions/0708_7.md).
    float agcInputEnergy = 0.0f;
    float agcOutputEnergy = 0.0f;
    float agcGain = 1.0f;
    float voicedTargetAmount = 1.0f;
    float voicedSmoothedAmount = 1.0f;
    float voicedSmoothingCoefficient = 0.01f;
    int maxGrainHalfWidth = 0;
    int searchHalfMax = 0;
    int latencySamples = 0;

    std::int64_t writePos = 0;         // absolute count of samples written
    double nextMarkGuess = -1.0;       // absolute position of next analysis mark
    double nextSynthMark = -1.0;       // absolute position of next synthesis mark
    std::int64_t lastAnalysisMark = -1; // previous finalized analysis mark (-1 = none)
    PsolaMarkRule markRule = PsolaMarkRule::correlation;
    PsolaMarkStats markStats;
};

} // namespace voxchord
