#include "WindowShifter.h"

#include "DSP/DspBasics.h"

#include <cmath>

namespace voxchord
{
// 再生開始前の初期化。遅延線をここで確保する
void WindowShifter::prepare (double sampleRate, int maxBlockSize)
{
    currentSampleRate = juce::jmax (1.0, sampleRate);
    pitchWindowSamples = getFixedPitchWindowSamples (currentSampleRate);
    minimumDelaySamples = juce::jlimit (32, 1024, juce::roundToInt (currentSampleRate * 0.004));
    delayBufferSize = juce::jmax (minimumDelaySamples + inputSyncedMaxWindowSamples * 2 + maxBlockSize + 8,
                                  juce::roundToInt (currentSampleRate * 0.25));

    delayBuffer.setSize (1, delayBufferSize, false, false, true);
    reset();
}

// 遅延線と状態を消す
void WindowShifter::reset() noexcept
{
    delayBuffer.clear();
    writeIndex = 0;
    windowPitchHz = 0.0f;
    clearVoice();
}

int WindowShifter::updateWindowLength (float inputPitchHz, int samples) noexcept
{
    const auto windowFrequencyHz = updateWindowPitchHz (inputPitchHz, samples);
    return getInputSyncedPitchWindowSamples (windowFrequencyHz, currentSampleRate);
}

void WindowShifter::start (float ratio, int windowSamples) noexcept
{
    phaseA = 0.0f;
    phaseB = 0.5f;
    windowSamplesA = windowSamples;
    windowSamplesB = windowSamples;
    currentPitchRatio = ratio;
}

void WindowShifter::clearVoice() noexcept
{
    phaseA = 0.0f;
    phaseB = 0.5f;
    currentPitchRatio = 1.0f;
    targetPitchRatio = 1.0f;
    windowSamplesA = pitchWindowSamples;
    windowSamplesB = pitchWindowSamples;
}

// 窓方式のシフターの固定の窓の長さ (約 18 ms)。入力のピッチがないときに使う
int WindowShifter::getFixedPitchWindowSamples (double sampleRate) noexcept
{
    return juce::jlimit (inputSyncedMinWindowSamples,
                         inputSyncedMaxWindowSamples,
                         juce::roundToInt (juce::jmax (1.0, sampleRate) * fixedPitchWindowSeconds));
}

// 入力のピッチに合わせた窓の長さ。周期の 6 倍を 256〜4096 サンプルに収める
int WindowShifter::getInputSyncedPitchWindowSamples (float inputFrequencyHz, double sampleRate) noexcept
{
    if (inputFrequencyHz <= 0.0f || sampleRate <= 1.0)
        return getFixedPitchWindowSamples (sampleRate);

    const auto periodSamples = static_cast<float> (sampleRate) / inputFrequencyHz;
    return juce::jlimit (inputSyncedMinWindowSamples,
                         inputSyncedMaxWindowSamples,
                         juce::roundToInt (inputSyncedPitchWindowCycles * periodSamples));
}

// 窓の長さを 1 グレインで変えてよい幅に制限する。急に変わるとクリックになる
int WindowShifter::getLimitedPitchWindowSamples (int currentWindowSamples, int targetWindowSamples) noexcept
{
    const auto current = juce::jlimit (inputSyncedMinWindowSamples,
                                       inputSyncedMaxWindowSamples,
                                       currentWindowSamples);
    const auto target = juce::jlimit (inputSyncedMinWindowSamples,
                                      inputSyncedMaxWindowSamples,
                                      targetWindowSamples);

    const auto ratioLimitedMin = juce::roundToInt (static_cast<float> (current) / maxWindowChangeRatioPerGrain);
    const auto ratioLimitedMax = juce::roundToInt (static_cast<float> (current) * maxWindowChangeRatioPerGrain);
    const auto sampleLimitedMin = current - maxWindowChangeSamplesPerGrain;
    const auto sampleLimitedMax = current + maxWindowChangeSamplesPerGrain;
    const auto limitedMin = juce::jmax (inputSyncedMinWindowSamples,
                                        juce::jmax (ratioLimitedMin, sampleLimitedMin));
    const auto limitedMax = juce::jmin (inputSyncedMaxWindowSamples,
                                        juce::jmin (ratioLimitedMax, sampleLimitedMax));

    return juce::jlimit (limitedMin, limitedMax, target);
}

// 窓の長さを決めるピッチの平滑化の係数 (ブロックごと)。時定数は 0.15 秒
float WindowShifter::getWindowPitchSmoothingCoefficient (int samples, double sampleRate) noexcept
{
    if (samples <= 0 || sampleRate <= 1.0)
        return 1.0f;

    return 1.0f - std::exp (-static_cast<float> (samples)
                            / (windowPitchSmoothingSeconds * static_cast<float> (sampleRate)));
}

// 窓の長さを決めるピッチを更新する。入力のピッチがなければ前の値を保つ
float WindowShifter::updateWindowPitchHz (float correctionInputPitchHz, int samples) noexcept
{
    if (correctionInputPitchHz <= 0.0f)
        return windowPitchHz;

    windowPitchHz = smoothFrequencyLog (windowPitchHz,
                                        correctionInputPitchHz,
                                        getWindowPitchSmoothingCoefficient (samples, currentSampleRate));
    return windowPitchHz;
}

// 位相を 0 以上 1 未満に収める
float WindowShifter::wrapPhase (float phase) noexcept
{
    while (phase >= 1.0f)
        phase -= 1.0f;

    while (phase < 0.0f)
        phase += 1.0f;

    return phase;
}

// Hann 窓の値
float WindowShifter::windowGain (float phase) noexcept
{
    return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * phase);
}

// 窓の位相がこのサンプルで一周したか。位相は逆向きにも進む
bool WindowShifter::didPhaseWrap (float previous, float current, float phaseDelta) noexcept
{
    if (phaseDelta > 0.0f)
        return current < previous;

    if (phaseDelta < 0.0f)
        return current > previous;

    return false;
}

// 遅延線を delaySamples だけ前から読む。端数は線形補間する
float WindowShifter::readDelayLine (float delaySamples) const noexcept
{
    auto readPosition = static_cast<float> (writeIndex) - delaySamples;

    while (readPosition < 0.0f)
        readPosition += static_cast<float> (delayBufferSize);

    while (readPosition >= static_cast<float> (delayBufferSize))
        readPosition -= static_cast<float> (delayBufferSize);

    const auto index0 = static_cast<int> (readPosition);
    const auto index1 = (index0 + 1) % delayBufferSize;
    const auto fraction = readPosition - static_cast<float> (index0);
    const auto* delay = delayBuffer.getReadPointer (0);

    return delay[index0] + (delay[index1] - delay[index0]) * fraction;
}

// 1 サンプル作る。ratioCoefficient は比が目標に追いつく一次の係数
// 位相をずらした 2 つの窓で遅延線を読み、遅れを比に応じて動かして音程を変える
float WindowShifter::processSample (float ratioCoefficient, int targetWindowSamples) noexcept
{
    // 比を目標へ近づける
    if (ratioCoefficient >= 1.0f)
        currentPitchRatio = targetPitchRatio;
    else
        currentPitchRatio = smoothFrequencyLog (currentPitchRatio, targetPitchRatio, ratioCoefficient);

    const auto ratio = juce::jlimit (minPitchRatio, maxPitchRatio, currentPitchRatio);
    const auto safeTargetWindowSamples = juce::jlimit (inputSyncedMinWindowSamples,
                                                       inputSyncedMaxWindowSamples,
                                                       targetWindowSamples);
    const auto windowA = juce::jlimit (inputSyncedMinWindowSamples, inputSyncedMaxWindowSamples, windowSamplesA);
    const auto windowB = juce::jlimit (inputSyncedMinWindowSamples, inputSyncedMaxWindowSamples, windowSamplesB);
    const auto windowAFloat = static_cast<float> (windowA);
    const auto windowBFloat = static_cast<float> (windowB);
    const auto phaseDeltaA = (1.0f - ratio) / windowAFloat;
    const auto phaseDeltaB = (1.0f - ratio) / windowBFloat;

    // 2 つの窓の読み出しを Hann 窓の重みで混ぜる
    const auto baseDelay = static_cast<float> (minimumDelaySamples);
    const auto delayA = baseDelay + phaseA * windowAFloat;
    const auto delayB = baseDelay + phaseB * windowBFloat;
    const auto gainA = windowGain (phaseA);
    const auto gainB = windowGain (phaseB);
    const auto gainSum = gainA + gainB + 0.000001f;
    const auto shifted = (readDelayLine (delayA) * gainA + readDelayLine (delayB) * gainB) / gainSum;

    // 位相を進める。窓の長さを変えるのは位相が一周したときだけ
    const auto previousPhaseA = phaseA;
    const auto previousPhaseB = phaseB;
    phaseA = wrapPhase (phaseA + phaseDeltaA);
    phaseB = wrapPhase (phaseB + phaseDeltaB);

    if (didPhaseWrap (previousPhaseA, phaseA, phaseDeltaA))
        windowSamplesA = getLimitedPitchWindowSamples (windowA, safeTargetWindowSamples);
    else
        windowSamplesA = windowA;

    if (didPhaseWrap (previousPhaseB, phaseB, phaseDeltaB))
        windowSamplesB = getLimitedPitchWindowSamples (windowB, safeTargetWindowSamples);
    else
        windowSamplesB = windowB;

    return shifted;
}

} // namespace voxchord
