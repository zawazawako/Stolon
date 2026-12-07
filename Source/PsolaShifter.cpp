#include "PsolaShifter.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace voxchord
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;

    // 分析の印の決め方。プロセス全体の設定で、prepare() が読む
    std::atomic<int> psolaMarkRuleSetting { static_cast<int> (PsolaMarkRule::correlation) };

    inline std::int64_t absDistance (std::int64_t a, std::int64_t b) noexcept
    {
        return a > b ? a - b : b - a;
    }
} // namespace

const char* getPsolaMarkRuleName (PsolaMarkRule rule) noexcept
{
    switch (rule)
    {
        case PsolaMarkRule::highestPeak: return "peak";
        case PsolaMarkRule::correlation: return "correlation";
    }
    return "correlation";
}

void setPsolaMarkRule (PsolaMarkRule rule) noexcept
{
    psolaMarkRuleSetting.store (static_cast<int> (rule), std::memory_order_relaxed);
}

PsolaMarkRule getPsolaMarkRule() noexcept
{
    return static_cast<PsolaMarkRule> (psolaMarkRuleSetting.load (std::memory_order_relaxed));
}

// 粒の最大幅とレイテンシを最悪の値から決め、リングを確保する
void PsolaShifter::prepare (double sampleRate,
                            float minInputF0Hz,
                            float minPitchRatio,
                            float grainCapInputPeriods,
                            float rightHalfWidthFactor)
{
    sampleRateHz = std::max (1.0, sampleRate);

    const auto safeMinF0 = std::max (20.0f, minInputF0Hz);
    const auto safeMinRatio = std::clamp (minPitchRatio, absoluteMinRatio, absoluteMaxRatio);
    grainCapPeriods = std::clamp (grainCapInputPeriods, 1.0f, 16.0f);
    rightFactor = std::clamp (rightHalfWidthFactor, 0.25f, 1.0f);

    maxPeriodSamples = sampleRateHz / static_cast<double> (safeMinF0);
    minPeriodSamples = std::max (8.0, sampleRateHz / 1000.0);

    const auto widestFromRatio = maxPeriodSamples / static_cast<double> (safeMinRatio);
    const auto widestFromCap = maxPeriodSamples * static_cast<double> (grainCapPeriods);
    auto widest = std::max (maxPeriodSamples, std::min (widestFromRatio, widestFromCap));

    // リングにはレイテンシの分と粒 1 つ分が入る必要がある。
    // 極端な設定では粒の幅をここで抑える。その場合は粒の間に隙間ができる
    const auto ringBudget = static_cast<double> (ringSize) * 0.45;
    widest = std::min (widest, ringBudget / 4.0);

    maxGrainHalfWidth = static_cast<int> (std::ceil (widest));
    searchHalfMax = static_cast<int> (std::ceil (maxPeriodSamples * 0.25));
    latencySamples = maxGrainHalfWidth
                   + static_cast<int> (std::ceil (rightFactor * static_cast<float> (maxGrainHalfWidth)))
                   + static_cast<int> (std::ceil (maxPeriodSamples * 0.5)) + 64;

    inputRing.assign (ringSize, 0.0f);
    guideRing.assign (ringSize, 0.0f);
    olaRing.assign (ringSize, 0.0f);
    windowSumRing.assign (ringSize, 0.0f);

    // 山の探索は約 700 Hz の 1 次ローパスを通した信号で行う。実際の声ではフォルマントの山で印が声門の周期からずれるため
    guideCoefficient = 1.0f - std::exp (static_cast<float> (-2.0 * kPi * 700.0 / sampleRateHz));

    // 有声と無声のクロスフェードは約 15 ms
    voicedSmoothingCoefficient = 1.0f - std::exp (static_cast<float> (-1.0 / (0.015 * sampleRateHz)));

    markRule = getPsolaMarkRule();

    markStats = {};
    reset();
}

// リングと状態を消す。印の統計は残す
void PsolaShifter::reset() noexcept
{
    std::fill (inputRing.begin(), inputRing.end(), 0.0f);
    std::fill (guideRing.begin(), guideRing.end(), 0.0f);
    std::fill (olaRing.begin(), olaRing.end(), 0.0f);
    std::fill (windowSumRing.begin(), windowSumRing.end(), 0.0f);

    guideState = 0.0f;
    agcInputEnergy = 0.0f;
    agcOutputEnergy = 0.0f;
    agcGain = 1.0f;
    voicedTargetAmount = 1.0f;
    voicedSmoothedAmount = 1.0f;
    storedMarkCount = 0;
    inputPeriodSamples = 0.0;
    writePos = 0;
    nextMarkGuess = -1.0;
    nextSynthMark = -1.0;
    lastAnalysisMark = -1;
}

void PsolaShifter::setTargetPitchRatio (float ratio) noexcept
{
    currentRatio = std::clamp (ratio, absoluteMinRatio, absoluteMaxRatio);
}

void PsolaShifter::setVoicedAmount (float amount) noexcept
{
    voicedTargetAmount = std::clamp (amount, 0.0f, 1.0f);
}

void PsolaShifter::setInputPitchHz (float f0Hz) noexcept
{
    if (f0Hz <= 0.0f)
        return; // 無声か、まだ検出していない。前の周期を保つ

    auto period = std::clamp (sampleRateHz / static_cast<double> (f0Hz),
                              minPeriodSamples,
                              maxPeriodSamples);

    // 周期の変化は 1 回あたり ±8% までにする。検出器が一瞬飛んだときに印の間隔が揺れ、低い周波数の雑音になるため
    if (inputPeriodSamples > 0.0)
        period = std::clamp (period, inputPeriodSamples * 0.92, inputPeriodSamples * 1.08);

    inputPeriodSamples = period;
}

// 粒の左半分の幅 H = max(P, min(出力の周期, cap × P))
int PsolaShifter::currentGrainHalfWidth() const noexcept
{
    const auto periodOut = inputPeriodSamples / static_cast<double> (currentRatio);
    const auto capped = std::min (periodOut, inputPeriodSamples * static_cast<double> (grainCapPeriods));
    const auto halfWidth = std::max (inputPeriodSamples, capped);

    return std::clamp (static_cast<int> (std::lround (halfWidth)), 8, maxGrainHalfWidth);
}

int PsolaShifter::rightHalfWidthFor (int leftHalfWidth) const noexcept
{
    return std::max (8, static_cast<int> (std::lround (rightFactor * static_cast<float> (leftHalfWidth))));
}

// 探索の範囲が書き込み済みになった分析の印を確定し、storedMarks に足す
void PsolaShifter::finalizeAnalysisMarksUpTo() noexcept
{
    const auto searchHalf = std::clamp (static_cast<int> (inputPeriodSamples * 0.25), 2, searchHalfMax);

    // 確定に要るのは山の探索の範囲だけ。粒の範囲が書き込み済みかは置くときに確かめる
    while (writePos > static_cast<std::int64_t> (std::llround (nextMarkGuess)) + searchHalf + 1)
    {
        // 印の位置を決める。相関で決まらなければガイドの最大値
        const auto guess = static_cast<std::int64_t> (std::llround (nextMarkGuess));
        auto best = markRule == PsolaMarkRule::correlation ? bestCorrelatedPeak (guess, searchHalf)
                                                           : std::int64_t { -1 };

        if (best < 0)
        {
            best = strongestGuidePeak (guess, searchHalf);

            if (markRule == PsolaMarkRule::correlation)
                ++markStats.fallbacks;
        }

        ++markStats.marks;

        if (static_cast<double> (absDistance (best, guess)) > markSlipFraction * inputPeriodSamples)
            ++markStats.slips;

        // 新しい印を足す。いっぱいなら最も古い印を捨てる
        if (storedMarkCount < maxStoredMarks)
        {
            storedMarks[storedMarkCount++] = best;
        }
        else
        {
            for (int i = 1; i < maxStoredMarks; ++i)
                storedMarks[i - 1] = storedMarks[i];

            storedMarks[maxStoredMarks - 1] = best;
        }

        lastAnalysisMark = best;
        nextMarkGuess = static_cast<double> (best) + inputPeriodSamples;
    }
}

// 探索の範囲でガイドが最大になる位置。0.6.9 より前の規則で、相関が使えないときに使う
std::int64_t PsolaShifter::strongestGuidePeak (std::int64_t guess, int searchHalf) const noexcept
{
    auto best = guess;
    auto bestValue = -1.0e30f;

    for (auto p = guess - searchHalf; p <= guess + searchHalf; ++p)
    {
        if (p < 0)
            continue;

        const auto value = guideRing[static_cast<size_t> (p & ringMask)];

        if (value > bestValue)
        {
            bestValue = value;
            best = p;
        }
    }

    return best;
}

// 探索の範囲にあるガイドの高い山のうち、直前 1 周期の入力が前の印の直前 1 周期と最も似ているもの。
// 候補をガイドの山に限るのは、印を波形に固定するため。自由に相関を探すと、1 つの音の中で最大 0.15 周期ずれた。
// 1 周期分の入力を比べるのは、高さの近い山を見分けるため。
// 例えば開いた「あ」では、声門の山の約 0.2 周期後に第 1 フォルマントの強い山がある。
// 比べるのは過去のサンプルだけなので、印が確定する時刻は最大値の規則と変わらない。
// 相関が使えなければ -1 を返す
std::int64_t PsolaShifter::bestCorrelatedPeak (std::int64_t guess, int searchHalf) const noexcept
{
    const auto length = static_cast<int> (std::lround (inputPeriodSamples));

    // 前の印がない、比べる過去が足りない、前の印がリングに残っていない
    if (lastAnalysisMark < 0 || length < 2
        || lastAnalysisMark - length < 0
        || guess - searchHalf - length < 0
        || writePos - (lastAnalysisMark - length) >= static_cast<std::int64_t> (ringSize) / 2)
        return -1;

    // 候補: ガイドの極大のうち高いもの maxMarkCandidates 個を、高い順に並べて持つ
    std::int64_t candidates[maxMarkCandidates] = {};
    float heights[maxMarkCandidates] = {};
    int count = 0;

    for (auto p = guess - searchHalf + 1; p < guess + searchHalf; ++p)
    {
        const auto value = guideRing[static_cast<size_t> (p & ringMask)];

        if (! (value >= guideRing[static_cast<size_t> ((p - 1) & ringMask)]
               && value > guideRing[static_cast<size_t> ((p + 1) & ringMask)]))
            continue;

        if (count < maxMarkCandidates)
            ++count;
        else if (value <= heights[maxMarkCandidates - 1])
            continue;

        auto slot = count - 1;

        while (slot > 0 && heights[slot - 1] < value)
        {
            heights[slot] = heights[slot - 1];
            candidates[slot] = candidates[slot - 1];
            --slot;
        }

        heights[slot] = value;
        candidates[slot] = p;
    }

    if (count == 0)
        return -1;

    // 基準: 前の印の直前 1 周期のエネルギー
    const auto referenceStart = lastAnalysisMark - length;
    auto referenceEnergy = 0.0;

    for (int k = 0; k < length; ++k)
    {
        const auto a = static_cast<double> (inputRing[static_cast<size_t> ((referenceStart + k) & ringMask)]);
        referenceEnergy += a * a;
    }

    if (referenceEnergy <= 1.0e-12)
        return -1;

    // 候補ごとに直前 1 周期と基準との正規化相関を求め、最も高いものを選ぶ
    auto best = std::int64_t { -1 };
    auto bestHeight = 0.0f;
    auto bestScore = -2.0;

    for (int c = 0; c < count; ++c)
    {
        const auto candidateStart = candidates[c] - length;
        auto cross = 0.0;
        auto energy = 0.0;

        for (int k = 0; k < length; ++k)
        {
            const auto a = static_cast<double> (inputRing[static_cast<size_t> ((referenceStart + k) & ringMask)]);
            const auto b = static_cast<double> (inputRing[static_cast<size_t> ((candidateStart + k) & ringMask)]);
            cross += a * b;
            energy += b * b;
        }

        if (energy <= 1.0e-12)
            continue;

        const auto score = cross / std::sqrt (referenceEnergy * energy);

        if (score > bestScore)
        {
            bestScore = score;
            best = candidates[c];
            bestHeight = heights[c];
        }
    }

    if (bestScore < minMarkCorrelation)
        return -1;

    // 相関だけでは、音の頭などで低い山に乗った印が音の終わりまでそこに残る。録音では安定した印の 8 % だった。
    // 最も高い山がはっきり高ければそちらに移る。高さが近ければ相関の高いほうを保つ。
    // 移った後は最も高い山が最も相関も高くなるので、元には戻らない
    if (best != candidates[0] && heights[0] >= markReanchorRatio * bestHeight)
        return candidates[0];

    return best;
}

// 粒ごとの音量の補正。下げたときの粒の隙間 (duty < 1) と、上げたときに倍音がまばらになることで wet の RMS が下がる。
// duty か比から補正する。係数は実測で合わせた
float PsolaShifter::grainGainFor (int leftHalfWidth, int rightHalfWidth, double periodOut) const noexcept
{
    if (periodOut <= 1.0)
        return 1.0f;

    const auto duty = static_cast<float> ((leftHalfWidth + rightHalfWidth) / periodOut);
    auto gain = 1.0f;

    if (duty < 1.0f)
        gain = std::pow (std::max (duty, 0.05f), -0.6f);
    else if (currentRatio > 1.0f)
        gain = std::pow (currentRatio, 0.35f);

    return std::min (gain, 2.2f); // 上限は約 +6.8 dB
}

void PsolaShifter::placeGrain (std::int64_t analysisMark,
                               double synthesisMark,
                               int leftHalfWidth,
                               int rightHalfWidth,
                               float gain) noexcept
{
    // 窓は左右で幅の違う Hann。k = 0 で 1 になり、そこでつながる。
    //
    // 粒は合成の印の小数の位置に置く。整数に丸めると粒の間隔がのこぎり波状に揺れ、割り切れない比で低い側帯波が出る。
    // 窓と中身はどちらも小数のずれの位置で求め、中身は線形補間する
    const auto invLeft = 1.0f / static_cast<float> (leftHalfWidth);
    const auto invRight = 1.0f / static_cast<float> (rightHalfWidth);
    const auto baseIndex = static_cast<std::int64_t> (std::floor (synthesisMark));
    const auto fraction = static_cast<float> (synthesisMark - static_cast<double> (baseIndex));

    for (auto j = -leftHalfWidth; j <= rightHalfWidth + 1; ++j)
    {
        const auto k = static_cast<float> (j) - fraction; // 小数の位置の印からのずれ

        if (k < static_cast<float> (-leftHalfWidth) || k > static_cast<float> (rightHalfWidth))
            continue;

        const auto destinationIndex = baseIndex + j;
        const auto sourceFloor = analysisMark + j - 1; // analysisMark + k は sourceFloor と sourceFloor + 1 の間にある

        if (destinationIndex < 0 || sourceFloor < 0)
            continue;

        const auto invHalfWidth = k <= 0.0f ? invLeft : invRight;
        const auto window = 0.5f + 0.5f * std::cos (static_cast<float> (kPi) * k * invHalfWidth);

        const auto sourceFraction = 1.0f - fraction; // (analysisMark + k) - sourceFloor
        const auto s0 = inputRing[static_cast<size_t> (sourceFloor & ringMask)];
        const auto s1 = inputRing[static_cast<size_t> ((sourceFloor + 1) & ringMask)];
        const auto sample = s0 + (s1 - s0) * sourceFraction;
        const auto cell = static_cast<size_t> (destinationIndex & ringMask);

        olaRing[cell] += window * sample * gain;
        windowSumRing[cell] += window;
    }
}

// 置ける分析の印がある所まで合成の印を進め、粒を出力のリングに足す
void PsolaShifter::placeReadyGrains() noexcept
{
    if (storedMarkCount == 0)
        return;

    const auto leftHalfWidth = currentGrainHalfWidth();
    const auto rightHalfWidth = rightHalfWidthFor (leftHalfWidth);

    // 粒の全体が書き込み済みになった印だけが置ける。待つのは右半分だけ (mark + Hr < writePos)。
    // 合成の印は最も近い印が置けるようになるのを待たず、置ける印のうち最も近いものを使う。
    // 下のループを P/2 で止めるので、その印は合成の印から半周期以内にある
    auto placeableCount = storedMarkCount;

    while (placeableCount > 0 && storedMarks[placeableCount - 1] + rightHalfWidth >= writePos)
        --placeableCount;

    if (placeableCount == 0)
        return;

    const auto newestPlaceable = storedMarks[placeableCount - 1];

    if (nextSynthMark < 0.0)
        nextSynthMark = static_cast<double> (newestPlaceable);

    const auto periodOut = std::max (2.0, inputPeriodSamples / static_cast<double> (currentRatio));

    // P ではなく P/2 で止める。どの合成の印にも半周期以内に置ける印があり、粒の中身の遅れが平均 0 になる
    while (nextSynthMark <= static_cast<double> (newestPlaceable) + inputPeriodSamples * 0.5)
    {
        // 置ける印のうち合成の印に最も近いもの
        const auto synthesisMark = static_cast<std::int64_t> (std::llround (nextSynthMark));

        auto nearest = storedMarks[0];
        auto nearestDistance = absDistance (nearest, synthesisMark);

        for (int i = 1; i < placeableCount; ++i)
        {
            const auto distance = absDistance (storedMarks[i], synthesisMark);

            if (distance < nearestDistance)
            {
                nearestDistance = distance;
                nearest = storedMarks[i];
            }
        }

        const auto gain = grainGainFor (leftHalfWidth, rightHalfWidth, periodOut);
        placeGrain (nearest, nextSynthMark, leftHalfWidth, rightHalfWidth, gain);
        nextSynthMark += periodOut;
    }
}

// 1 サンプル書くごとに、印の確定と粒の配置を進める
void PsolaShifter::onSampleWritten() noexcept
{
    if (inputPeriodSamples <= 0.0)
        return;

    // 最初の印は書き込んだばかりの位置の近くから探す。周期がわかるまでの無音の間も writePos は進むため。
    // 起動の直後は、粒の左半分と探索の範囲が 0 より後ろに収まる位置から探す
    if (nextMarkGuess < 0.0)
    {
        const auto earliest = static_cast<std::int64_t> (maxGrainHalfWidth + searchHalfMax + 2);
        nextMarkGuess = static_cast<double> (std::max (earliest, writePos - (searchHalfMax + 2)));
    }

    finalizeAnalysisMarksUpTo();
    placeReadyGrains();
}

// 入力を書き込み、レイテンシの分だけ前の位置から出力を取り出す
void PsolaShifter::processBlock (const float* input, float* output, int numSamples) noexcept
{
    auto blockInputEnergy = 0.0f;
    auto blockOutputEnergy = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        // 入力とガイドをリングに書く
        inputRing[static_cast<size_t> (writePos & ringMask)] = input[i];
        guideState += guideCoefficient * (input[i] - guideState);
        guideRing[static_cast<size_t> (writePos & ringMask)] = guideState;
        ++writePos;
        blockInputEnergy += input[i] * input[i];

        onSampleWritten();

        const auto emitPosition = writePos - static_cast<std::int64_t> (latencySamples);

        if (emitPosition < 0)
        {
            output[i] = 0.0f;
            continue;
        }

        // 足した窓の和で割って取り出し、そのセルを空ける
        const auto cell = static_cast<size_t> (emitPosition & ringMask);
        const auto windowSum = windowSumRing[cell];

        const auto shifted = olaRing[cell] / std::max (windowSum, 0.5f);
        blockOutputEnergy += shifted * shifted;

        olaRing[cell] = 0.0f;
        windowSumRing[cell] = 0.0f;

        // 無声の間は、同じ遅れの dry にクロスフェードする。子音や息のピッチは変えない。
        // 音量の正規化のゲインはピッチを変えた側にだけかける
        const auto dryDelayed = inputRing[cell];
        voicedSmoothedAmount += voicedSmoothingCoefficient * (voicedTargetAmount - voicedSmoothedAmount);
        output[i] = shifted * agcGain * voicedSmoothedAmount
                  + dryDelayed * (1.0f - voicedSmoothedAmount);
    }

    // 遅い音量の正規化。ブロックのエネルギーを時定数約 250 ms で平滑化し、ゲインを入力と同じ RMS になる値に近づける。
    // 出力のエネルギーはゲインをかける前に測る開ループなので、ポンピングしない。
    // 無声の間は止める。子音の音量で有声のゲインを動かさないため
    if (numSamples > 0 && voicedTargetAmount > 0.5f)
    {
        const auto n = static_cast<float> (numSamples);
        const auto alpha = 1.0f - std::exp (-n / (0.25f * static_cast<float> (sampleRateHz)));

        agcInputEnergy += alpha * (blockInputEnergy / n - agcInputEnergy);
        agcOutputEnergy += alpha * (blockOutputEnergy / n - agcOutputEnergy);

        if (agcInputEnergy > 1.0e-8f)
        {
            const auto target = std::clamp (std::sqrt (agcInputEnergy / std::max (agcOutputEnergy, 1.0e-12f)),
                                            0.5f,
                                            2.8f);
            agcGain += alpha * (target - agcGain);
        }
    }
}

} // namespace voxchord
