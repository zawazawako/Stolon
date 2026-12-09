#include "PsolaShifter.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>

namespace voxchord
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;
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

// 粒の最大幅とレイテンシを最悪の値から決め、リングを確保する
void PsolaShifter::prepare (double sampleRate,
                            float minInputF0Hz,
                            float minPitchRatio,
                            float grainCapInputPeriods,
                            float rightHalfWidthFactor,
                            PsolaMarkRule markRuleToUse)
{
    sampleRateHz = sampleRate;

    // 引数は HarmonyVoice の定数で、この範囲にある。JUCE を使わないファイルなので標準の assert で確かめる
    assert (minInputF0Hz >= 20.0f);
    assert (minPitchRatio >= absoluteMinRatio && minPitchRatio <= absoluteMaxRatio);
    assert (grainCapInputPeriods >= 1.0f && grainCapInputPeriods <= 16.0f);
    assert (rightHalfWidthFactor >= 0.25f && rightHalfWidthFactor <= 1.0f);
    grainCapPeriods = grainCapInputPeriods;
    rightFactor = rightHalfWidthFactor;

    maxPeriodSamples = sampleRateHz / static_cast<double> (minInputF0Hz);
    minPeriodSamples = std::max (8.0, sampleRateHz / 1000.0);

    const auto widestFromRatio = maxPeriodSamples / static_cast<double> (minPitchRatio);
    const auto widestFromCap = maxPeriodSamples * static_cast<double> (grainCapPeriods);
    const auto widest = std::max (maxPeriodSamples, std::min (widestFromRatio, widestFromCap));

    // リングにはレイテンシの分と粒 1 つ分が入る必要がある。プラグインの設定なら 768 kHz でも収まる
    assert (widest <= static_cast<double> (ringSize) * 0.45 / 4.0);

    maxGrainHalfWidth = static_cast<int> (std::ceil (widest));
    searchHalfMax = static_cast<int> (std::ceil (maxPeriodSamples * 0.25));
    latencySamples = maxGrainHalfWidth
                   + static_cast<int> (std::ceil (rightFactor * static_cast<float> (maxGrainHalfWidth)))
                   + static_cast<int> (std::ceil (maxPeriodSamples * 0.5)) + 64;

    inputRing.allocate();
    guideRing.allocate();
    outputRing.allocate();
    outputWindowSumRing.allocate();

    // 山の探索は約 700 Hz の 1 次ローパスを通した信号で行う。実際の声ではフォルマントの山で印が声門の周期からずれるため
    guideCoefficient = 1.0f - std::exp (static_cast<float> (-2.0 * kPi * 700.0 / sampleRateHz));

    // 有声と無声のクロスフェードは約 15 ms
    voiced.coefficient = 1.0f - std::exp (static_cast<float> (-1.0 / (0.015 * sampleRateHz)));

    markRule = markRuleToUse;

    markStats = {};
    reset();
}

// リングと状態を消す。印の統計は残す
void PsolaShifter::reset() noexcept
{
    inputRing.clear();
    guideRing.clear();
    outputRing.clear();
    outputWindowSumRing.clear();

    guideState = 0.0f;
    levelMatcher.reset();
    voiced.reset();
    analysisMarks.clear();
    inputPeriodSamples = 0.0;
    writePos = 0;
    nextMarkGuess = -1.0;
    nextSynthMark = -1.0;
}

void PsolaShifter::setTargetPitchRatio (float ratio) noexcept
{
    currentRatio = ratio;
}

void PsolaShifter::setVoicedAmount (float amount) noexcept
{
    voiced.target = amount;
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

    // 周期は prepare で決めた範囲にあるので、幅は 8〜maxGrainHalfWidth に収まる
    return static_cast<int> (std::lround (halfWidth));
}

int PsolaShifter::rightHalfWidthFor (int leftHalfWidth) const noexcept
{
    return std::max (8, static_cast<int> (std::lround (rightFactor * static_cast<float> (leftHalfWidth))));
}

// 探索の範囲が書き込み済みになった分析の印を確定し、analysisMarks に足す
void PsolaShifter::finalizeReadyMarks() noexcept
{
    // P は prepare で決めた最長の周期以下なので、searchHalfMax を超えない
    const auto searchHalf = std::max (2, static_cast<int> (inputPeriodSamples * 0.25));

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

        if (static_cast<double> (std::abs (best - guess)) > markSlipFraction * inputPeriodSamples)
            ++markStats.slips;

        analysisMarks.push (best);
        nextMarkGuess = static_cast<double> (best) + inputPeriodSamples;
    }
}

void PsolaShifter::MarkHistory::push (std::int64_t mark) noexcept
{
    if (count < maxStoredMarks)
    {
        positions[count++] = mark;
        return;
    }

    for (int i = 1; i < maxStoredMarks; ++i)
        positions[i - 1] = positions[i];

    positions[maxStoredMarks - 1] = mark;
}

// 右半分まで書き込み済みの印の数。印は古い順に並ぶので、新しい側から除いていく
int PsolaShifter::MarkHistory::countPlaceable (int rightHalfWidth, std::int64_t writePos) const noexcept
{
    auto placeable = count;

    while (placeable > 0 && positions[placeable - 1] + rightHalfWidth >= writePos)
        --placeable;

    return placeable;
}

// 置ける印 (古いほうから placeableCount 個) のうち position に最も近いもの。距離が同じなら古いほう
std::int64_t PsolaShifter::MarkHistory::nearestPlaceable (std::int64_t position, int placeableCount) const noexcept
{
    auto nearest = positions[0];
    auto nearestDistance = std::abs (nearest - position);

    for (int i = 1; i < placeableCount; ++i)
    {
        const auto distance = std::abs (positions[i] - position);

        if (distance < nearestDistance)
        {
            nearestDistance = distance;
            nearest = positions[i];
        }
    }

    return nearest;
}

// 探索の範囲でガイドが最大になる位置。0.6.9 より前の規則で、相関が使えないときに使う
std::int64_t PsolaShifter::strongestGuidePeak (std::int64_t guess, int searchHalf) const noexcept
{
    auto best = guess;
    auto bestValue = -1.0e30f;

    for (std::int64_t p = guess - searchHalf; p <= guess + searchHalf; ++p)
    {
        if (p < 0)
            continue;

        const auto value = guideRing[p];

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
    const auto previousMark = analysisMarks.latest();

    // 前の印がない、比べる過去が足りない、前の印がリングに残っていない
    if (previousMark < 0 || length < 2
        || previousMark - length < 0
        || guess - searchHalf - length < 0
        || writePos - (previousMark - length) >= static_cast<std::int64_t> (ringSize) / 2)
        return -1;

    const auto peaks = highestGuidePeaks (guess, searchHalf);

    if (peaks.count == 0)
        return -1;

    // 基準: 前の印の直前 1 周期
    const auto referenceStart = previousMark - length;
    const auto referenceEnergy = inputEnergy (referenceStart, length);

    if (referenceEnergy <= 1.0e-12)
        return -1;

    // 候補ごとに直前 1 周期と基準との正規化相関を求め、最も高いものを選ぶ
    auto best = std::int64_t { -1 };
    auto bestHeight = 0.0f;
    auto bestScore = -2.0;

    for (int c = 0; c < peaks.count; ++c)
    {
        const auto score = normalizedCorrelation (referenceStart, referenceEnergy, peaks.positions[c] - length, length);

        if (score > bestScore)
        {
            bestScore = score;
            best = peaks.positions[c];
            bestHeight = peaks.heights[c];
        }
    }

    if (bestScore < minMarkCorrelation)
        return -1;

    // 相関だけでは、音の頭などで低い山に乗った印が音の終わりまでそこに残る。録音では安定した印の 8 % だった。
    // 最も高い山がはっきり高ければそちらに移る。高さが近ければ相関の高いほうを保つ。
    // 移った後は最も高い山が最も相関も高くなるので、元には戻らない
    if (best != peaks.positions[0] && peaks.heights[0] >= markReanchorRatio * bestHeight)
        return peaks.positions[0];

    return best;
}

// 探索の範囲にあるガイドの極大のうち高いもの maxMarkCandidates 個を、高い順に返す
PsolaShifter::GuidePeaks PsolaShifter::highestGuidePeaks (std::int64_t guess, int searchHalf) const noexcept
{
    GuidePeaks peaks;

    for (std::int64_t p = guess - searchHalf + 1; p < guess + searchHalf; ++p)
    {
        const auto value = guideRing[p];

        if (! (value >= guideRing[p - 1] && value > guideRing[p + 1]))
            continue;

        if (peaks.count < maxMarkCandidates)
            ++peaks.count;
        else if (value <= peaks.heights[maxMarkCandidates - 1])
            continue;

        // 挿入ソート。低い山を 1 つずつ後ろにずらす
        auto slot = peaks.count - 1;

        while (slot > 0 && peaks.heights[slot - 1] < value)
        {
            peaks.heights[slot] = peaks.heights[slot - 1];
            peaks.positions[slot] = peaks.positions[slot - 1];
            --slot;
        }

        peaks.heights[slot] = value;
        peaks.positions[slot] = p;
    }

    return peaks;
}

// 入力の start から length サンプルのエネルギー
double PsolaShifter::inputEnergy (std::int64_t start, int length) const noexcept
{
    auto energy = 0.0;

    for (int k = 0; k < length; ++k)
    {
        const auto a = static_cast<double> (inputRing[start + k]);
        energy += a * a;
    }

    return energy;
}

// 入力の candidateStart からの length サンプルと基準との正規化相関。
// 候補のエネルギーがほぼ 0 なら、どの相関 (-1〜1) にも負ける -2 を返す
double PsolaShifter::normalizedCorrelation (std::int64_t referenceStart,
                                            double referenceEnergy,
                                            std::int64_t candidateStart,
                                            int length) const noexcept
{
    auto cross = 0.0;
    auto energy = 0.0;

    for (int k = 0; k < length; ++k)
    {
        const auto a = static_cast<double> (inputRing[referenceStart + k]);
        const auto b = static_cast<double> (inputRing[candidateStart + k]);
        cross += a * b;
        energy += b * b;
    }

    if (energy <= 1.0e-12)
        return -2.0;

    return cross / std::sqrt (referenceEnergy * energy);
}

// 粒ごとの音量の補正。下げたときの粒の隙間 (duty < 1) と、上げたときに倍音がまばらになることで wet の RMS が下がる。
// duty か比から補正する。係数は実測で合わせた
float PsolaShifter::grainGainFor (int leftHalfWidth, int rightHalfWidth, double periodOut) const noexcept
{
    const auto duty = static_cast<float> ((leftHalfWidth + rightHalfWidth) / periodOut);
    auto gain = 1.0f;

    if (duty < 1.0f)
        gain = std::pow (std::max (duty, 0.05f), -0.6f);
    else if (currentRatio > 1.0f)
        gain = std::pow (currentRatio, 0.35f);

    return std::min (gain, 2.2f); // 上限は約 +6.8 dB
}

void PsolaShifter::placeGrain (std::int64_t analysisMark,
                               double synthMark,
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
    const auto baseIndex = static_cast<std::int64_t> (std::floor (synthMark));
    const auto fraction = static_cast<float> (synthMark - static_cast<double> (baseIndex));
    const auto sourceFraction = 1.0f - fraction; // (analysisMark + k) - sourceFloor

    for (int j = -leftHalfWidth; j <= rightHalfWidth + 1; ++j)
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

        const auto s0 = inputRing[sourceFloor];
        const auto s1 = inputRing[sourceFloor + 1];
        const auto sample = s0 + (s1 - s0) * sourceFraction;

        outputRing[destinationIndex] += window * sample * gain;
        outputWindowSumRing[destinationIndex] += window;
    }
}

// 置ける分析の印がある所まで合成の印を進め、粒を出力のリングに足す
void PsolaShifter::placeReadyGrains() noexcept
{
    const auto leftHalfWidth = currentGrainHalfWidth();
    const auto rightHalfWidth = rightHalfWidthFor (leftHalfWidth);

    // 粒の全体が書き込み済みになった印だけが置ける。待つのは右半分だけ (mark + Hr < writePos)。
    // 合成の印は最も近い印が置けるようになるのを待たず、置ける印のうち最も近いものを使う。
    // 下のループを P/2 で止めるので、その印は合成の印から半周期以内にある
    const auto placeableCount = analysisMarks.countPlaceable (rightHalfWidth, writePos);

    if (placeableCount == 0)
        return;

    const auto newestPlaceable = analysisMarks.positions[placeableCount - 1];

    if (nextSynthMark < 0.0)
        nextSynthMark = static_cast<double> (newestPlaceable);

    const auto periodOut = std::max (2.0, inputPeriodSamples / static_cast<double> (currentRatio));
    const auto gain = grainGainFor (leftHalfWidth, rightHalfWidth, periodOut); // この呼び出しで置く粒はすべて同じ幅と比

    // P ではなく P/2 で止める。どの合成の印にも半周期以内に置ける印があり、粒の中身の遅れが平均 0 になる
    while (nextSynthMark <= static_cast<double> (newestPlaceable) + inputPeriodSamples * 0.5)
    {
        const auto roundedSynthMark = static_cast<std::int64_t> (std::llround (nextSynthMark));
        const auto nearest = analysisMarks.nearestPlaceable (roundedSynthMark, placeableCount);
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

    finalizeReadyMarks();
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
        inputRing[writePos] = input[i];
        guideState += guideCoefficient * (input[i] - guideState);
        guideRing[writePos] = guideState;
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
        const auto windowSum = outputWindowSumRing[emitPosition];

        const auto shifted = outputRing[emitPosition] / std::max (windowSum, 0.5f);
        blockOutputEnergy += shifted * shifted;

        outputRing[emitPosition] = 0.0f;
        outputWindowSumRing[emitPosition] = 0.0f;

        // 無声の間は、同じ遅れの dry にクロスフェードする。子音や息のピッチは変えない。
        // 音量の正規化のゲインはピッチを変えた側にだけかける
        const auto dryDelayed = inputRing[emitPosition];
        const auto voicedAmount = voiced.next();
        output[i] = shifted * levelMatcher.gain * voicedAmount
                  + dryDelayed * (1.0f - voicedAmount);
    }

    // 無声の間は音量の正規化を止める。子音の音量で有声のゲインを動かさないため
    if (numSamples > 0 && voiced.target > 0.5f)
        levelMatcher.update (blockInputEnergy, blockOutputEnergy, numSamples, sampleRateHz);
}

// ブロックのエネルギーを時定数約 250 ms で平滑化し、ゲインを入力と同じ RMS になる値に近づける。
// 出力のエネルギーはゲインをかける前に測る開ループなので、ポンピングしない
void PsolaShifter::LevelMatcher::update (float blockInputEnergy,
                                         float blockOutputEnergy,
                                         int numSamples,
                                         double sampleRate) noexcept
{
    const auto n = static_cast<float> (numSamples);
    const auto alpha = 1.0f - std::exp (-n / (0.25f * static_cast<float> (sampleRate)));

    inputEnergy += alpha * (blockInputEnergy / n - inputEnergy);
    outputEnergy += alpha * (blockOutputEnergy / n - outputEnergy);

    if (inputEnergy > 1.0e-8f)
    {
        const auto target = std::clamp (std::sqrt (inputEnergy / std::max (outputEnergy, 1.0e-12f)), 0.5f, 2.8f);
        gain += alpha * (target - gain);
    }
}

} // namespace voxchord
