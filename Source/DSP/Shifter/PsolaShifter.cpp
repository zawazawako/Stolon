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

    int roundToInt (double value) noexcept
    {
        return static_cast<int> (std::lround (value));
    }

    std::int64_t roundToInt64 (double value) noexcept
    {
        return static_cast<std::int64_t> (std::llround (value));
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

// 粒の最大幅とレイテンシを最悪の値から決め、リングを確保する
void PsolaShifter::prepare (double sampleRate, PsolaMarkRule markRuleToUse, double rightHalfWidthFactorToUse)
{
    assert (sampleRate >= 8000.0); // レートの下限は ChoirEngine::prepare の約束 (minPeriodSamples >= 8)
    assert (rightHalfWidthFactorToUse >= 0.25 && rightHalfWidthFactorToUse <= 1.0);
    sampleRateHz = sampleRate;
    rightHalfWidthFactor = rightHalfWidthFactorToUse;

    maxPeriodSamples = sampleRateHz / static_cast<double> (minInputF0Hz);
    minPeriodSamples = sampleRateHz / 1000.0;

    const auto maxGrainLeftHalfWidth = static_cast<int> (std::ceil (maxPeriodSamples)); // 左半分の幅は周期
    const auto maxGrainRightHalfWidth = static_cast<int> (std::ceil (rightHalfWidthFactor * maxGrainLeftHalfWidth));
    latencySamples = maxGrainLeftHalfWidth
                   + maxGrainRightHalfWidth
                   + static_cast<int> (std::ceil (maxPeriodSamples * 0.5)) + 64;

    // リングにはレイテンシの分と粒 1 つ分が入る必要がある。768 kHz でも収まる
    assert (latencySamples + maxGrainLeftHalfWidth + maxGrainRightHalfWidth < ringSize);

    inputRing.assign (ringSize, 0.0f);
    guideRing.assign (ringSize, 0.0f);
    outputRing.assign (ringSize, 0.0f);
    outputWindowSumRing.assign (ringSize, 0.0f);

    // 山の探索は約 700 Hz の 1 次ローパスを通した信号で行う。実際の声ではフォルマントの山で印が声門の周期からずれるため
    guideCoefficient = 1.0f - std::exp (static_cast<float> (-2.0 * kPi * guideLowpassHz / sampleRateHz));

    // 有声と無声のクロスフェードは約 15 ms
    voicedSmoothingCoefficient = 1.0f - std::exp (static_cast<float> (-1.0 / (voicedCrossfadeSeconds * sampleRateHz)));

    markRule = markRuleToUse;

    markStats = {};
    reset();
}

// リングと状態を消す。印の統計は残す
void PsolaShifter::reset() noexcept
{
    std::fill (inputRing.begin(), inputRing.end(), 0.0f);
    std::fill (guideRing.begin(), guideRing.end(), 0.0f);
    std::fill (outputRing.begin(), outputRing.end(), 0.0f);
    std::fill (outputWindowSumRing.begin(), outputWindowSumRing.end(), 0.0f);

    guideState = 0.0f;
    agcInputEnergy = 0.0f;
    agcOutputEnergy = 0.0f;
    agcGain = 1.0f;
    isVoiced = true;
    voicedSmoothedAmount = 1.0f;
    storedMarkCount = 0;
    inputPeriodSamples = 0.0;
    writePos = 0;
    nextMarkGuess = -1.0;
    nextSynthMark = -1.0;
}

void PsolaShifter::setPitchRatio (float ratio) noexcept
{
    currentRatio = ratio;
}

void PsolaShifter::setVoiced (bool voiced) noexcept
{
    isVoiced = voiced;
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

// 探索の範囲が書き込み済みになった分析の印を確定し、storedMarks に足す
void PsolaShifter::finalizeAnalysisMarks() noexcept
{
    // P は prepare で決めた最長の周期以下なので、探索半幅も最大値を超えない
    const auto searchHalf = std::max (2, static_cast<int> (inputPeriodSamples * 0.25));

    // 確定に要るのは山の探索の範囲だけ。粒の範囲が書き込み済みかは置くときに確かめる
    while (writePos > roundToInt64 (nextMarkGuess) + searchHalf + 1)
    {
        // 印の位置を決める
        const auto guess = roundToInt64 (nextMarkGuess);
        auto best = std::int64_t { -1 };
        auto fellBack = false;

        switch (markRule)
        {
            case PsolaMarkRule::correlation:
                best = bestCorrelatedPeak (guess, searchHalf);
                if (best < 0)
                {
                    best = strongestGuidePeak (guess, searchHalf);
                    fellBack = true;
                }
                break;
            case PsolaMarkRule::highestPeak:
                best = strongestGuidePeak (guess, searchHalf);
                break;
        }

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

        nextMarkGuess = static_cast<double> (best) + inputPeriodSamples;

        // 診断: 確定数・フォールバック数・予想からのずれを記録する（音声処理には使わない）
        ++markStats.marks;

        if (fellBack)
            ++markStats.fallbacks;

        if (static_cast<double> (std::abs (best - guess)) > markSlipFraction * inputPeriodSamples)
            ++markStats.slips;
    }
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

        const auto value = guideRing[ringIndex (p)];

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
    const auto length = roundToInt (inputPeriodSamples);
    const auto previousMark = storedMarkCount > 0 ? storedMarks[storedMarkCount - 1] : std::int64_t { -1 };

    // 前の印がない、比べる過去が足りない、前の印がリングに残っていない
    if (previousMark < 0 || length < 2
        || previousMark - length < 0
        || guess - searchHalf - length < 0
        || writePos - (previousMark - length) >= static_cast<std::int64_t> (ringSize) / 2)
        return -1;

    const auto peaks = highestGuidePeaks (guess, searchHalf);

    if (peaks.count == 0)
        return -1;

    // 基準: 前の印の直前 1 周期のエネルギー
    const auto referenceStart = previousMark - length;
    auto referenceEnergy = 0.0;

    for (int k = 0; k < length; ++k)
    {
        const auto a = static_cast<double> (inputRing[ringIndex (referenceStart + k)]);
        referenceEnergy += a * a;
    }

    if (referenceEnergy <= 1.0e-12)
        return -1;

    // 候補ごとに直前 1 周期と基準との正規化相関を求め、最も高いものを選ぶ
    auto best = std::int64_t { -1 };
    auto bestHeight = 0.0f;
    auto bestScore = -2.0;

    for (int c = 0; c < peaks.count; ++c)
    {
        const auto candidateStart = peaks.positions[c] - length;
        auto cross = 0.0;
        auto energy = 0.0;

        for (int k = 0; k < length; ++k)
        {
            const auto a = static_cast<double> (inputRing[ringIndex (referenceStart + k)]);
            const auto b = static_cast<double> (inputRing[ringIndex (candidateStart + k)]);
            cross += a * b;
            energy += b * b;
        }

        if (energy <= 1.0e-12)
            continue;

        const auto score = cross / std::sqrt (referenceEnergy * energy);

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
        const auto value = guideRing[ringIndex (p)];

        if (! (value >= guideRing[ringIndex (p - 1)] && value > guideRing[ringIndex (p + 1)]))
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
        const auto k = static_cast<float> (j) - fraction; // 合成の印(小数位置)からの相対位置

        if (k < static_cast<float> (-leftHalfWidth) || k > static_cast<float> (rightHalfWidth))
            continue;

        const auto destinationIndex = baseIndex + j;
        const auto sourceFloor = analysisMark + j - 1; // analysisMark + k は sourceFloor と sourceFloor + 1 の間にある

        if (destinationIndex < 0 || sourceFloor < 0)
            continue;

        const auto invHalfWidth = k <= 0.0f ? invLeft : invRight;
        const auto window = 0.5f + 0.5f * std::cos (static_cast<float> (kPi) * k * invHalfWidth);

        const auto s0 = inputRing[ringIndex (sourceFloor)];
        const auto s1 = inputRing[ringIndex (sourceFloor + 1)];
        const auto sample = s0 + (s1 - s0) * sourceFraction;

        const auto cell = ringIndex (destinationIndex);
        outputRing[cell] += window * sample * gain;
        outputWindowSumRing[cell] += window;
    }
}

// 置ける分析の印がある所まで合成の印を進め、粒を出力のリングに足す
void PsolaShifter::placeReadyGrains() noexcept
{
    // 左半分は入力の周期。周期は prepare で決めた範囲にあるので、8〜最大左半幅に収まる
    const auto leftHalfWidth = roundToInt (inputPeriodSamples);
    const auto rightHalfWidth = std::max (8, roundToInt (rightHalfWidthFactor * leftHalfWidth));

    // 右半分まで書き込み済みの印だけを配置対象にする
    auto placeableCount = storedMarkCount;

    while (placeableCount > 0 && storedMarks[placeableCount - 1] + rightHalfWidth >= writePos)
        --placeableCount;

    if (placeableCount == 0)
        return;

    // 合成の印の開始位置を決める
    const auto newestPlaceable = storedMarks[placeableCount - 1];

    if (nextSynthMark < 0.0)
        nextSynthMark = static_cast<double> (newestPlaceable);

    // P ではなく P/2 で止める。どの合成の印にも半周期以内に置ける印があり、粒の中身の遅れが平均 0 になる
    const auto synthStopPosition = static_cast<double> (newestPlaceable) + inputPeriodSamples * 0.5;

    // 粒を置かないサンプルでは下のゲイン計算を省く
    if (nextSynthMark > synthStopPosition)
        return;

    const auto periodOut = std::max (2.0, inputPeriodSamples / static_cast<double> (currentRatio));
    const auto gain = grainGainFor (leftHalfWidth, rightHalfWidth, periodOut); // この呼び出しで置く粒はすべて同じ幅と比

    while (nextSynthMark <= synthStopPosition)
    {
        // 置ける印のうち合成の印に最も近いもの
        const auto roundedSynthMark = roundToInt64 (nextSynthMark);

        auto nearest = storedMarks[0];
        auto nearestDistance = std::abs (nearest - roundedSynthMark);

        for (int i = 1; i < placeableCount; ++i)
        {
            const auto distance = std::abs (storedMarks[i] - roundedSynthMark);

            if (distance < nearestDistance)
            {
                nearestDistance = distance;
                nearest = storedMarks[i];
            }
        }

        placeGrain (nearest, nextSynthMark, leftHalfWidth, rightHalfWidth, gain);
        nextSynthMark += periodOut;
    }
}

// 入力を書き込み、レイテンシの分だけ前の位置から出力を取り出す
void PsolaShifter::processBlock (const float* input, float* output, int numSamples) noexcept
{
    auto blockInputEnergy = 0.0f;
    auto blockOutputEnergy = 0.0f;
    const auto voicedTarget = isVoiced ? 1.0f : 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        // 入力とガイドをリングに書く
        inputRing[ringIndex (writePos)] = input[i];
        guideState += guideCoefficient * (input[i] - guideState);
        guideRing[ringIndex (writePos)] = guideState;
        ++writePos;
        blockInputEnergy += input[i] * input[i];

        // 書き込んだ位置まで、分析の印の確定と粒の配置を進める。周期がわかるまでは何もしない
        if (inputPeriodSamples > 0.0)
        {
            // 最初の印は書き込んだばかりの位置の近くから探す。周期がわかるまでの無音の間も writePos は進むため。
            // 起動の直後は、粒の左半分と探索の範囲が 0 より後ろに収まる位置から探す
            if (nextMarkGuess < 0.0)
            {
                const auto maxGrainLeftHalfWidth = static_cast<int> (std::ceil (maxPeriodSamples));
                const auto searchHalfMax = static_cast<int> (std::ceil (maxPeriodSamples * 0.25));
                const auto earliest = static_cast<std::int64_t> (maxGrainLeftHalfWidth + searchHalfMax + 2);
                nextMarkGuess = static_cast<double> (std::max (earliest, writePos - (searchHalfMax + 2)));
            }

            finalizeAnalysisMarks();
            placeReadyGrains();
        }

        const auto emitPosition = writePos - static_cast<std::int64_t> (latencySamples);

        if (emitPosition < 0)
        {
            output[i] = 0.0f;
            continue;
        }

        // 足した窓の和で割って取り出し、そのセルを空ける
        const auto cell = ringIndex (emitPosition);
        const auto windowSum = outputWindowSumRing[cell];

        const auto shifted = outputRing[cell] / std::max (windowSum, 0.5f);
        blockOutputEnergy += shifted * shifted; // ゲイン適用前で測る (開ループ)

        outputRing[cell] = 0.0f;
        outputWindowSumRing[cell] = 0.0f;

        // 無声の間は、同じ遅れの dry にクロスフェードする。子音や息のピッチは変えない。
        // 音量の正規化のゲインはピッチを変えた側にだけかける
        const auto dryDelayed = inputRing[cell];
        voicedSmoothedAmount += voicedSmoothingCoefficient * (voicedTarget - voicedSmoothedAmount);
        output[i] = shifted * agcGain * voicedSmoothedAmount
                  + dryDelayed * (1.0f - voicedSmoothedAmount);
    }

    updateAgc (blockInputEnergy, blockOutputEnergy, numSamples);
}

// 250 ms の開ループ AGC。子音でゲインが動かないよう有声のときだけ更新する
void PsolaShifter::updateAgc (float blockInputEnergy, float blockOutputEnergy, int numSamples) noexcept
{
    if (numSamples <= 0 || ! isVoiced)
        return;

    const auto sampleCount = static_cast<float> (numSamples);
    const auto smoothingCoefficient = 1.0f - std::exp (-sampleCount / (agcTimeConstantSeconds * static_cast<float> (sampleRateHz)));

    agcInputEnergy += smoothingCoefficient * (blockInputEnergy / sampleCount - agcInputEnergy);
    agcOutputEnergy += smoothingCoefficient * (blockOutputEnergy / sampleCount - agcOutputEnergy);

    if (agcInputEnergy > 1.0e-8f)
    {
        const auto target = std::clamp (std::sqrt (agcInputEnergy / std::max (agcOutputEnergy, 1.0e-12f)), 0.5f, 2.8f);
        agcGain += smoothingCoefficient * (target - agcGain);
    }
}

} // namespace voxchord
