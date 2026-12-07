#include "PitchDetector.h"

#include "DspBasics.h"

#include <atomic>
#include <cmath>
#include <limits>

namespace voxchord
{
// 検出器のプロセス全体の設定。テスト用の道具が比較のために変え、プラグインは既定値のまま使う
namespace
{
    std::atomic<int> detectorGateModeSetting { static_cast<int> (DetectorGateMode::hysteresis) };
    std::atomic<int> detectorPeriodRuleSetting { static_cast<int> (DetectorPeriodRule::continuity) };
    std::atomic<int> detectorWhiteningSetting { static_cast<int> (DetectorWhitening::off) };
    std::atomic<bool> detectorHarmonicCorrectionSetting { true };
    std::atomic<bool> detectorFrameLoggingSetting { false };
}

void setDetectorFrameLogging (bool enabled) noexcept
{
    detectorFrameLoggingSetting.store (enabled, std::memory_order_relaxed);
}

bool getDetectorFrameLogging() noexcept
{
    return detectorFrameLoggingSetting.load (std::memory_order_relaxed);
}

const char* getDetectorGateModeName (DetectorGateMode mode) noexcept
{
    return mode == DetectorGateMode::hysteresis ? "hysteresis" : "single";
}

void setDetectorGateMode (DetectorGateMode mode) noexcept
{
    detectorGateModeSetting.store (static_cast<int> (mode), std::memory_order_relaxed);
}

DetectorGateMode getDetectorGateMode() noexcept
{
    return static_cast<DetectorGateMode> (detectorGateModeSetting.load (std::memory_order_relaxed));
}

const char* getDetectorPeriodRuleName (DetectorPeriodRule rule) noexcept
{
    return rule == DetectorPeriodRule::ratio        ? "ratio"
         : rule == DetectorPeriodRule::continuity ? "continuity"
                                                  : "first";
}

void setDetectorPeriodRule (DetectorPeriodRule rule) noexcept
{
    detectorPeriodRuleSetting.store (static_cast<int> (rule), std::memory_order_relaxed);
}

DetectorPeriodRule getDetectorPeriodRule() noexcept
{
    return static_cast<DetectorPeriodRule> (detectorPeriodRuleSetting.load (std::memory_order_relaxed));
}

const char* getDetectorWhiteningName (DetectorWhitening mode) noexcept
{
    switch (mode)
    {
        case DetectorWhitening::flat: return "flat";
        case DetectorWhitening::cut:  return "cut";
        case DetectorWhitening::off:
        default:                      return "off";
    }
}

void setDetectorWhitening (DetectorWhitening mode) noexcept
{
    detectorWhiteningSetting.store (static_cast<int> (mode), std::memory_order_relaxed);
}

DetectorWhitening getDetectorWhitening() noexcept
{
    return static_cast<DetectorWhitening> (detectorWhiteningSetting.load (std::memory_order_relaxed));
}

void setDetectorHarmonicCorrection (bool enabled) noexcept
{
    detectorHarmonicCorrectionSetting.store (enabled, std::memory_order_relaxed);
}

bool getDetectorHarmonicCorrection() noexcept
{
    return detectorHarmonicCorrectionSetting.load (std::memory_order_relaxed);
}

// 検出器の初期化。fft の YIN カーネルはここで確保する
void PitchDetector::prepare (double sampleRate)
{
    sampleRateHz = juce::jmax (1.0, sampleRate);
    holdSamples = juce::jmax (1, juce::roundToInt (sampleRateHz * holdTimeMs * 0.001));

    // 88.2 kHz 以上では 2 のべき乗で間引き、分析のレートを 80 kHz 未満にする
    decimationFactor = 1;
    while (sampleRateHz / decimationFactor >= maxAnalysisRateHz)
        decimationFactor *= 2;
    analysisRateHz = sampleRateHz / decimationFactor;

    // 4 次の Butterworth を 2 段の biquad で作る。係数は RBJ の cookbook の式
    const auto setButterworth = [] (std::array<DetectorBiquad, 2>& stages, double cutoffHz, double rateHz, bool highPass)
    {
        const auto w0 = 2.0 * juce::MathConstants<double>::pi * juce::jmin (cutoffHz, 0.45 * rateHz) / rateHz;
        const auto cosW0 = std::cos (w0);

        for (size_t stage = 0; stage < stages.size(); ++stage)
        {
            const auto alpha = std::sin (w0) / (2.0 * detectorHighpassQ[stage]);
            const auto a0 = 1.0 + alpha;
            auto& biquad = stages[stage];
            biquad.b0 = (highPass ? (1.0 + cosW0) : (1.0 - cosW0)) * 0.5 / a0;
            biquad.b1 = (highPass ? -(1.0 + cosW0) : (1.0 - cosW0)) / a0;
            biquad.b2 = biquad.b0;
            biquad.a1 = -2.0 * cosW0 / a0;
            biquad.a2 = (1.0 - alpha) / a0;
        }
    };

    setButterworth (detectorHighpass, detectorHighpassHz, analysisRateHz, true);
    setButterworth (antiAliasLowpass, antiAliasCutoffRatio * analysisRateHz, sampleRateHz, false);

    // プロセス全体の設定を読む
    yinKernel = getYinKernel();
    gateMode = getDetectorGateMode();
    periodRule = getDetectorPeriodRule();
    harmonicCorrectionSetting = getDetectorHarmonicCorrection();
    frameLoggingEnabled = getDetectorFrameLogging();
    whitening = getDetectorWhitening();
    if (yinKernel == YinKernel::fft)
        yinFft.prepare (frameLength);
    if (whitening != DetectorWhitening::off)
        whitened.prepare (frameLength, analysisRateHz);

    reset();
}

// 検出器と追跡器の状態を消す
void PitchDetector::reset() noexcept
{
    writeIndex = 0;
    samplesUntilAnalysis = hopSize;
    samplesSinceAccepted = holdSamples + 1;
    trackState = TrackState::idle;
    periodicOn = false;
    correctionReferenceHz = 0.0f;
    correctionCandidateMode = 0;
    correctionCandidateFrames = 0;
    highConfidenceRawFrames = 0;
    previousRawPitchHz = 0.0f;
    lastUnproposedRawHz = 0.0f;
    continuityLag = 0.0f;
    state = {};

    for (auto& biquad : detectorHighpass)
        biquad.z1 = biquad.z2 = 0.0;

    for (auto& biquad : antiAliasLowpass)
        biquad.z1 = biquad.z2 = 0.0;

    decimationPhase = 0;

    rawRingBuffer.fill (0.0f);
    ringBuffer.fill (0.0f);
    analysisFrame.fill (0.0f);
    difference.fill (0.0f);
    cmndf.fill (0.0f);
    whitenedDPrime.fill (1.0f);
    frameDiagnostics = {};
}

void PitchDetector::setHarmonicCorrectionEnabled (bool shouldBeEnabled) noexcept
{
    harmonicCorrectionEnabled = shouldBeEnabled;
}

// 1 ブロック分の入力をリングバッファに入れ、hop ごとにフレームを分析する
PitchState PitchDetector::processBlock (const juce::AudioBuffer<float>& input) noexcept
{
    const auto samples = input.getNumSamples();

    if (samples <= 0)
        return state;

    for (int sample = 0; sample < samples; ++sample)
    {
        // 保持の時間は間引きで捨てるサンプルも含めてホストのサンプルで数える
        if (samplesSinceAccepted <= holdSamples)
            ++samplesSinceAccepted;

        auto mono = readMonoInput (input, sample);

        // 間引く前にアンチエイリアスの低域通過フィルタをかける
        if (decimationFactor > 1)
        {
            for (auto& biquad : antiAliasLowpass)
                mono = biquad.process (mono);

            if (++decimationPhase < decimationFactor)
                continue;

            decimationPhase = 0;
        }

        // YIN には検出器専用の 120 Hz の高域通過フィルタを通したものを使う
        // RMS のゲートはフィルタを通す前のものを読む
        auto filtered = mono;

        for (auto& biquad : detectorHighpass)
            filtered = biquad.process (filtered);

        rawRingBuffer[static_cast<size_t> (writeIndex)] = mono;
        ringBuffer[static_cast<size_t> (writeIndex)] = filtered;
        writeIndex = (writeIndex + 1) % frameLength;

        // hop とフレームの長さは分析のレートのサンプルで数える
        if (--samplesUntilAnalysis <= 0)
        {
            analyseFrame();
            samplesUntilAnalysis += hopSize;
        }
    }

    // 有効な観測が 100 ms 途切れたら追跡を終え、ピッチと履歴をすべて忘れる
    if (samplesSinceAccepted > holdSamples && trackState != TrackState::idle)
        clearTracking();

    state.trackState = static_cast<int> (trackState);
    state.voiced = periodicOn && trackState != TrackState::idle;
    return state;
}

// 1 フレームを分析し、ピッチ・周期性・追跡器の状態を更新する
void PitchDetector::analyseFrame() noexcept
{
    // リングバッファを古い順に並べ直す
    for (int index = 0; index < frameLength; ++index)
        analysisFrame[static_cast<size_t> (index)] = ringBuffer[static_cast<size_t> ((writeIndex + index) % frameLength)];

    // RMS のゲートはフィルタを通す前の入力で判定する。RMS はサンプルの順序によらないので並べ直さない
    state.inputRmsDb = computeRmsDb (rawRingBuffer);

    const auto rmsGated = state.inputRmsDb < rmsGateDb;
    auto rawPitch = 0.0f;

    // テスト用の道具だけが使う: このフレームの記録を始める。YIN の部分は detectPitchYin() が埋める
    if (frameLoggingEnabled)
    {
        const auto nextIndex = frameDiagnostics.frameIndex + 1;
        frameDiagnostics = {};
        frameDiagnostics.frameIndex = nextIndex;
        frameDiagnostics.analysisRateHz = static_cast<float> (analysisRateHz);
        frameDiagnostics.rmsDb = state.inputRmsDb;
        frameDiagnostics.rmsGated = rmsGated;
        frameDiagnostics.probeHz = probeHz;
        frameDiagnostics.probe.fill (-1.0f);
        frameDiagnostics.whitening = static_cast<int> (whitening);
        frameDiagnostics.whitenedProbe.fill (-1.0f);
        frameDiagnostics.dipWhitened.fill (-1.0f);
    }

    if (rmsGated)
    {
        state.confidence = 0.0f;
        state.selectedDipValue = -1.0f;
        state.dPrimeAtHalf = -1.0f;
        state.dPrimeAtDouble = -1.0f;
        state.dPrimeAtTriple = -1.0f;
        state.dPrimeAtPrevious = -1.0f;
    }
    else
    {
        rawPitch = detectPitchYin();
    }

    state.rawPitchHz = rawPitch;

    // 有効な観測だけがピッチを更新する。周期性の状態は RMS と confidence だけで決める
    const auto inRange = rawPitch >= minFrequencyHz && rawPitch <= maxFrequencyHz;
    const auto valid = ! rmsGated && inRange && state.confidence >= confidenceThreshold;
    updatePeriodicState (valid, state.confidence, rmsGated);

    // 連続性の規則が使う、最後の有効なフレームのラグ。無効なフレームでは変えない
    if (valid)
        continuityLag = static_cast<float> (analysisRateHz) / rawPitch;

    // 無効なフレームはピッチを更新しない。追跡中なら保持に移る
    if (! valid)
    {
        state.correctedPitchHz = 0.0f;
        state.tunePitchHz = 0.0f;
        state.harmonicCorrectionMode = 0;

        if (trackState == TrackState::tracking)
            enterHolding();

        return;
    }

    // 倍音補正を止める条件のカウンタ。confidence の高いフレームが近いピッチで続いた数
    if (previousRawPitchHz > 0.0f
        && centsBetween (rawPitch, previousRawPitchHz) <= repeatedRawCents
        && state.confidence >= veryHighConfidenceThreshold)
    {
        highConfidenceRawFrames = juce::jmin (highConfidenceRawFrames + 1, highConfidenceRawFramesForUnlock);
    }
    else
    {
        highConfidenceRawFrames = state.confidence >= veryHighConfidenceThreshold ? 1 : 0;
    }

    previousRawPitchHz = rawPitch;

    const auto candidate = correctHarmonicPitch (rawPitch);
    state.correctedPitchHz = candidate;

    // 倍音補正の基準を更新する
    // 基準にできるのは補正の候補が出なかったフレームだけ。確定待ちのフレームで基準を動かすと、
    // オクターブ誤りの最初のフレームが基準になり補正が確定しなくなる
    // 近いピッチのフレームが 2 つ続いて初めて基準にするので、出だしの 1 フレームの誤りは基準にならない
    if (correctionCandidateMode == 0)
    {
        if (lastUnproposedRawHz > 0.0f && centsBetween (rawPitch, lastUnproposedRawHz) <= repeatedRawCents)
            correctionReferenceHz = rawPitch;

        lastUnproposedRawHz = rawPitch;
    }

    // Lead Tune は平滑化していない候補を読む
    state.tunePitchHz = candidate;
    acceptObservation (candidate);
}

// 周期性の状態を更新する。ハーモニーのゲートはこれで開閉する
// hysteresis では有効な観測で開き、RMS のゲートか confidence が 0.55 未満で閉じる。single ではフレームごとに決める
void PitchDetector::updatePeriodicState (bool validObservation, float confidence, bool rmsGated) noexcept
{
    if (gateMode == DetectorGateMode::hysteresis)
    {
        if (! periodicOn && validObservation)
            periodicOn = true;
        else if (periodicOn && (rmsGated || confidence < hysteresisOffConfidence))
            periodicOn = false;
    }
    else
    {
        periodicOn = validObservation;
    }

    state.periodic = periodicOn;
}

// 有効な観測で確定ピッチを更新し、追跡中にする
void PitchDetector::acceptObservation (float candidatePitchHz) noexcept
{
    // 追跡中は対数で平滑化する。idle や保持からの最初のフレームは古いピッチから滑らせず、新しい値から始める
    if (trackState == TrackState::tracking)
        state.correctionInputPitchHz = smoothFrequencyLog (state.correctionInputPitchHz, candidatePitchHz, correctionFastAttackAlpha);
    else
        state.correctionInputPitchHz = candidatePitchHz;

    // 表示用のピッチ
    state.displayStablePitchHz = smoothFrequencyLog (state.displayStablePitchHz, state.correctionInputPitchHz, smoothingAlpha);
    trackState = TrackState::tracking;
    samplesSinceAccepted = 0;
}

// 保持に移る。シフターのためにピッチは残し、倍音補正の履歴は消す
void PitchDetector::enterHolding() noexcept
{
    trackState = TrackState::holding;
    clearHarmonicCorrectionHistory();
}

// 倍音補正の基準とカウンタを消す。連続性の規則のラグ (continuityLag) は残す
void PitchDetector::clearHarmonicCorrectionHistory() noexcept
{
    correctionReferenceHz = 0.0f;
    correctionCandidateMode = 0;
    correctionCandidateFrames = 0;
    highConfidenceRawFrames = 0;
    previousRawPitchHz = 0.0f;
    lastUnproposedRawHz = 0.0f;
}

// idle に戻り、確定ピッチと履歴をすべて消す
void PitchDetector::clearTracking() noexcept
{
    trackState = TrackState::idle;
    clearHarmonicCorrectionHistory();
    continuityLag = 0.0f;
    state.correctionInputPitchHz = 0.0f;
    state.displayStablePitchHz = 0.0f;
}

// values (d' か白色化した d') のうち、ラグ tau の ±3% の範囲で最も小さい値。範囲外なら -1
float PitchDetector::lowestValueNear (const std::array<float, frameLength>& values,
                                                               float tau, int maxLag) noexcept
{
    if (tau <= 0.0f)
        return -1.0f;

    const auto lo = juce::jmax (2, static_cast<int> (std::floor (tau * 0.97f)));
    const auto hi = juce::jmin (maxLag + 1, static_cast<int> (std::ceil (tau * 1.03f)));

    if (lo > hi)
        return -1.0f;

    auto lowest = values[static_cast<size_t> (lo)];

    for (auto t = lo + 1; t <= hi; ++t)
        lowest = juce::jmin (lowest, values[static_cast<size_t> (t)]);

    return lowest;
}

// YIN でフレームのピッチを求め、confidence と診断の d' を state に書く。周期が選べなければ 0
float PitchDetector::detectPitchYin() noexcept
{
    // 探すラグの範囲。80〜900 Hz に当たる
    const auto minLag = juce::jlimit (2,
                                      frameLength - 2,
                                      static_cast<int> (std::floor (analysisRateHz / maxFrequencyHz)));
    const auto maxLag = juce::jlimit (minLag + 1,
                                      frameLength - 2,
                                      static_cast<int> (std::ceil (analysisRateHz / minFrequencyHz)));

    difference[0] = 0.0f;
    cmndf[0] = 1.0f;

    // 差分関数。計算量がフレーム長 × ラグ数になるのはここだけなので、選んだカーネルで計算する
    // どのカーネルでも、この後の処理は同じ
    const auto maxTau = maxLag + 1;

    switch (yinKernel)
    {
        case YinKernel::reference:
            computeYinDifferenceReference (analysisFrame.data(), frameLength, maxTau, difference.data());
            break;
        case YinKernel::fft:
            yinFft.compute (analysisFrame.data(), frameLength, maxTau, difference.data());
            break;
        case YinKernel::simd:
        default:
            computeYinDifferenceSimd (analysisFrame.data(), frameLength, maxTau, difference.data());
            break;
    }

    // CMNDF (d')
    auto runningSum = 0.0f;

    for (int tau = 1; tau <= maxLag + 1; ++tau)
    {
        runningSum += difference[static_cast<size_t> (tau)];
        cmndf[static_cast<size_t> (tau)] = runningSum > 0.0f
                                               ? difference[static_cast<size_t> (tau)] * static_cast<float> (tau) / runningSum
                                               : 1.0f;
    }

    // テスト用の設定: フレームの記録のための白色化した d'。この後の判定はどれも読まない
    if (whitening != DetectorWhitening::off)
        whitened.compute (analysisFrame.data(), frameLength, maxTau,
                          whitening == DetectorWhitening::cut, whitenedDPrime.data());

    // 有声かどうかと confidence は、範囲で最も深い谷で決める
    auto deepestValue = 1.0f;

    for (auto tau = minLag; tau <= maxLag; ++tau)
        deepestValue = juce::jmin (deepestValue, cmndf[static_cast<size_t> (tau)]);

    // 周期は candidateThreshold を下回る最初の谷を、その極小まで下りて選ぶ
    // ratio の規則はテスト用の設定で、谷が ratioRuleFactor × (最も深い谷 + ratioRuleEpsilon) 以下であることも求める
    int thresholdTau = -1;
    const auto useRatioRule = periodRule == DetectorPeriodRule::ratio;
    const auto ratioLimit = ratioRuleFactor * (deepestValue + ratioRuleEpsilon);

    for (auto tau = minLag; tau <= maxLag; ++tau)
    {
        const auto value = cmndf[static_cast<size_t> (tau)];

        if (value < candidateThreshold && (! useRatioRule || value <= ratioLimit))
        {
            thresholdTau = tau;

            while (thresholdTau + 1 <= maxLag
                   && cmndf[static_cast<size_t> (thresholdTau + 1)] < cmndf[static_cast<size_t> (thresholdTau)])
            {
                ++thresholdTau;
            }

            break;
        }
    }

    auto bestTau = thresholdTau;
    auto bestValue = bestTau >= minLag ? cmndf[static_cast<size_t> (bestTau)] : 1.0f;

    // そういう谷がなければ全体の最小を使う。差が fallbackMinimumTolerance 以内なら短いラグを優先する
    if (bestTau < minLag)
    {
        for (auto tau = minLag; tau <= maxLag; ++tau)
        {
            const auto value = cmndf[static_cast<size_t> (tau)];

            if (value + fallbackMinimumTolerance < bestValue)
            {
                bestValue = value;
                bestTau = tau;
            }
        }
    }

    // 連続性の規則 (0.7.1 からプラグインの規則): 十分深いうちは、最後の有効なフレームのラグに近い谷を選び続ける
    if (periodRule == DetectorPeriodRule::continuity && continuityLag > 0.0f && bestTau >= minLag)
        bestTau = chooseContinuityTau (bestTau, deepestValue, minLag, maxLag);

    // 周期が選べなかった
    if (bestTau < minLag)
    {
        state.confidence = 0.0f;
        state.selectedDipValue = -1.0f;
        state.dPrimeAtHalf = -1.0f;
        state.dPrimeAtDouble = -1.0f;
        state.dPrimeAtTriple = -1.0f;
        state.dPrimeAtPrevious = -1.0f;

        if (frameLoggingEnabled)
            recordFrameDiagnostics (minLag, maxLag, -1, -1.0f, -1.0f, true);

        return 0.0f;
    }

    // 放物線補間でラグを細かく求める
    const auto previous = cmndf[static_cast<size_t> (juce::jmax (minLag, bestTau - 1))];
    const auto current = cmndf[static_cast<size_t> (bestTau)];
    const auto next = cmndf[static_cast<size_t> (juce::jmin (maxLag + 1, bestTau + 1))];
    const auto interpolatedTau = static_cast<float> (bestTau) + getParabolicOffset (previous, current, next);

    state.confidence = juce::jlimit (0.0f, 1.0f, 1.0f - deepestValue);

    // 診断: 選んだ周期の 1/2・2・3 倍と、確定ピッチの周期の近くの d'
    state.selectedDipValue = current;
    state.dPrimeAtHalf = lowestValueNear (cmndf, interpolatedTau * 0.5f, maxLag);
    state.dPrimeAtDouble = lowestValueNear (cmndf, interpolatedTau * 2.0f, maxLag);
    state.dPrimeAtTriple = lowestValueNear (cmndf, interpolatedTau * 3.0f, maxLag);
    state.dPrimeAtPrevious = state.correctionInputPitchHz > 0.0f
                                 ? lowestValueNear (cmndf, static_cast<float> (analysisRateHz) / state.correctionInputPitchHz, maxLag)
                                 : -1.0f;

    if (frameLoggingEnabled)
        recordFrameDiagnostics (minLag, maxLag, bestTau, interpolatedTau, current, thresholdTau < minLag);

    // bestTau は minLag (2 以上) 以上で、補間のずれは ±0.5 以内なので interpolatedTau は 1.5 以上
    return static_cast<float> (analysisRateHz) / interpolatedTau;
}

// テスト用の道具だけが使うフレーム診断を記録する
// detectPitchYin() が計算した d' を読むだけで、検出器の判定は変えない
void PitchDetector::recordFrameDiagnostics (int minLag, int maxLag, int bestTau, float interpolatedTau,
                                                                     float selectedValue, bool fallbackUsed) noexcept
{
    auto& record = frameDiagnostics;
    record.minLag = minLag;
    record.maxLag = maxLag;
    record.fallbackUsed = fallbackUsed;
    record.selectedLag = bestTau >= minLag ? interpolatedTau : -1.0f;
    record.selectedValue = bestTau >= minLag ? selectedValue : -1.0f;

    // 最も深い谷
    auto deepestTau = minLag;

    for (auto tau = minLag + 1; tau <= maxLag; ++tau)
        if (cmndf[static_cast<size_t> (tau)] < cmndf[static_cast<size_t> (deepestTau)])
            deepestTau = tau;

    record.deepestLag = deepestTau;
    record.deepestValue = cmndf[static_cast<size_t> (deepestTau)];

    // diagnosticDipCeiling を下回る極小を、ラグの短い順に記録する
    // minLag は 2 以上で d' は maxLag + 1 まであるので、両隣が必ずある
    record.dipCount = 0;

    for (auto tau = minLag; tau <= maxLag; ++tau)
    {
        const auto previous = cmndf[static_cast<size_t> (tau - 1)];
        const auto value = cmndf[static_cast<size_t> (tau)];
        const auto next = cmndf[static_cast<size_t> (tau + 1)];

        if (value < diagnosticDipCeiling && value < previous && value <= next)
        {
            if (record.dipCount < DetectorFrameDiagnostics::maxDips)
            {
                const auto index = static_cast<size_t> (record.dipCount);
                record.dipLag[index] = static_cast<float> (tau) + getParabolicOffset (previous, value, next);
                record.dipValue[index] = value;

                if (whitening != DetectorWhitening::off)
                    record.dipWhitened[index] = lowestValueNear (whitenedDPrime, static_cast<float> (tau), maxLag);
            }

            ++record.dipCount;
        }
    }

    // 正解ピッチがあれば、その周期の 1/3〜3 倍の近くの d' を記録する
    if (probeHz > 0.0f)
    {
        constexpr std::array<float, DetectorFrameDiagnostics::probeCount> multiples {
            1.0f / 3.0f, 0.5f, 2.0f / 3.0f, 1.0f, 1.5f, 2.0f, 3.0f
        };
        const auto oraclePeriod = static_cast<float> (analysisRateHz) / probeHz;

        for (size_t index = 0; index < multiples.size(); ++index)
        {
            record.probe[index] = lowestValueNear (cmndf, oraclePeriod * multiples[index], maxLag);

            if (whitening != DetectorWhitening::off)
                record.whitenedProbe[index] = lowestValueNear (whitenedDPrime, oraclePeriod * multiples[index], maxLag);
        }
    }
}

// 連続性の規則: 前のラグ L の近くの谷に留まるなら、そのラグを返す。留まらないなら currentTau を返す
int PitchDetector::chooseContinuityTau (int currentTau, float deepestValue,
                                                                 int minLag, int maxLag) const noexcept
{
    // 谷は [minLag, maxLag] にある d' の極小で、ラグは放物線補間で求める。フレーム診断の谷と同じ
    // minLag は 2 以上で d' は maxLag + 1 まであるので、両隣が必ずある
    const auto trackRatio = std::exp2 (repeatedRawCents / 1200.0f);
    const auto isDip = [this] (int tau) noexcept
    {
        const auto value = cmndf[static_cast<size_t> (tau)];
        return value < cmndf[static_cast<size_t> (tau - 1)] && value <= cmndf[static_cast<size_t> (tau + 1)];
    };
    const auto dipLag = [this] (int tau) noexcept
    {
        return static_cast<float> (tau) + getParabolicOffset (cmndf[static_cast<size_t> (tau - 1)],
                                                              cmndf[static_cast<size_t> (tau)],
                                                              cmndf[static_cast<size_t> (tau + 1)]);
    };

    // 1. 追う谷 k: L から repeatedRawCents 以内で最も深い谷。同じ深さなら短いラグ
    //    放物線補間で動くラグは半サンプルまでなので、調べるのはこの範囲だけでよい
    const auto lowLag = continuityLag / trackRatio;
    const auto highLag = continuityLag * trackRatio;
    const auto first = juce::jmax (minLag, static_cast<int> (std::floor (lowLag)) - 1);
    const auto last = juce::jmin (maxLag, static_cast<int> (std::ceil (highLag)) + 1);
    int keptTau = -1;
    auto keptLag = 0.0f;
    auto keptValue = 1.0f;

    for (auto tau = first; tau <= last; ++tau)
    {
        if (! isDip (tau))
            continue;

        const auto lag = dipLag (tau);
        const auto value = cmndf[static_cast<size_t> (tau)];

        if (lag >= lowLag && lag <= highLag && (keptTau < 0 || value < keptValue))
        {
            keptTau = tau;
            keptLag = lag;
            keptValue = value;
        }
    }

    if (keptTau < 0)
        return currentTau;

    // 2. 離れる: k より短いラグに、candidateThreshold を下回り k と同じくらい深い谷がある。本当に上へ跳んだとみなす
    const auto shorterThan = keptLag / trackRatio;
    const auto leaveLimit = continuityLeaveRatio * (keptValue + ratioRuleEpsilon);

    for (auto tau = minLag; tau <= maxLag; ++tau)
    {
        if (! isDip (tau))
            continue;

        if (dipLag (tau) >= shorterThan)
            break;

        const auto value = cmndf[static_cast<size_t> (tau)];

        if (value < candidateThreshold && value <= leaveLimit)
            return currentTau;
    }

    // 3. k に留まる: k が candidateThreshold を下回るとき
    //    または k が continuityStayThreshold を下回り、ratioRuleFactor × (最も深い谷 + ratioRuleEpsilon) 以下のとき
    //    後者は最も深い谷も浅いフレームで効く。ピッチが動いているか雑音が多いフレーム
    if (keptValue < candidateThreshold)
        return keptTau;

    if (keptValue < continuityStayThreshold && keptValue <= ratioRuleFactor * (deepestValue + ratioRuleEpsilon))
        return keptTau;

    return currentTau;
}

// 倍音補正: raw のピッチが基準の 1/2・1/3・2・3 倍の誤りに見えるとき、基準に最も近い候補に直す
// 補正の種類は harmonicCorrectionMode に書く。2 なら raw の 1/2、-2 なら 2 倍を採った
// 呼ぶのは有効な観測のフレームだけなので、rawPitchHz は検出範囲内にある
float PitchDetector::correctHarmonicPitch (float rawPitchHz) noexcept
{
    // 基準がない、補正が無効、または同じピッチが高い confidence で続いたときは補正しない
    if (correctionReferenceHz <= 0.0f)
    {
        state.harmonicCorrectionMode = 0;
        correctionCandidateMode = 0;
        correctionCandidateFrames = 0;
        return rawPitchHz;
    }

    if (! harmonicCorrectionEnabled || ! harmonicCorrectionSetting || highConfidenceRawFrames >= highConfidenceRawFramesForUnlock)
    {
        state.harmonicCorrectionMode = 0;
        correctionCandidateMode = 0;
        correctionCandidateFrames = 0;
        return rawPitchHz;
    }

    // 範囲内の候補から、基準に最も近いものを選ぶ
    struct Candidate
    {
        float pitchHz = 0.0f;
        int mode = 0;
    };

    std::array<Candidate, 5> candidates {{
        { rawPitchHz, 0 },
        { rawPitchHz * 0.5f, 2 },
        { rawPitchHz / 3.0f, 3 },
        { rawPitchHz * 2.0f, -2 },
        { rawPitchHz * 3.0f, -3 }
    }};

    auto bestCandidate = rawPitchHz;
    int bestMode = 0;
    auto bestDistance = std::numeric_limits<float>::max();

    for (const auto candidate : candidates)
    {
        if (candidate.pitchHz < minFrequencyHz || candidate.pitchHz > maxFrequencyHz)
            continue;

        const auto distance = centsBetween (candidate.pitchHz, correctionReferenceHz);

        if (distance < bestDistance)
        {
            bestDistance = distance;
            bestCandidate = candidate.pitchHz;
            bestMode = candidate.mode;
        }
    }

    // 基準から遠い候補は補正しない。raw が基準から大きく離れて confidence も高ければ新しい音とみなす
    if (bestMode != 0)
    {
        const auto rawDistance = centsBetween (rawPitchHz, correctionReferenceHz);
        const auto rawIsLikelyNewPitch = rawDistance > newNoteCents
                                      && state.confidence >= veryHighConfidenceThreshold;

        if (bestDistance > correctionNearCents || rawIsLikelyNewPitch)
            bestMode = 0;
    }

    // 同じ補正が correctionConfirmationFrames フレーム続いて初めて確定する
    if (bestMode != 0)
    {
        if (bestMode == correctionCandidateMode)
            correctionCandidateFrames = juce::jmin (correctionCandidateFrames + 1, correctionConfirmationFrames);
        else
        {
            correctionCandidateMode = bestMode;
            correctionCandidateFrames = 1;
        }

        if (correctionCandidateFrames < correctionConfirmationFrames)
            bestMode = 0;
    }
    else
    {
        correctionCandidateMode = 0;
        correctionCandidateFrames = 0;
    }

    if (bestMode == 0)
        bestCandidate = rawPitchHz;

    state.harmonicCorrectionMode = bestMode;
    return bestCandidate;
}

// フレームの RMS (dBFS)。無音は -100
float PitchDetector::computeRmsDb (const std::array<float, frameLength>& frame) noexcept
{
    auto sum = 0.0f;

    for (const auto sample : frame)
        sum += sample * sample;

    const auto rms = std::sqrt (sum / static_cast<float> (frameLength));
    return juce::Decibels::gainToDecibels (rms, -100.0f);
}

// 3 点を通る放物線の頂点の位置。中央からのずれで、±0.5 に収める
float PitchDetector::getParabolicOffset (float previous, float current, float next) noexcept
{
    const auto denominator = previous - 2.0f * current + next;

    if (std::abs (denominator) < 0.000001f)
        return 0.0f;

    return juce::jlimit (-0.5f, 0.5f, 0.5f * (previous - next) / denominator);
}

// 2 つの周波数の差 (セント、絶対値)。どちらかが 0 以下なら無限大
float PitchDetector::centsBetween (float a, float b) noexcept
{
    if (a <= 0.0f || b <= 0.0f)
        return std::numeric_limits<float>::infinity();

    return 1200.0f * std::abs (std::log2 (a / b));
}

} // namespace voxchord
