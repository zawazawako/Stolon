#include "LeadTuner.h"

#include <cmath>

namespace voxchord
{
// 再生開始前の初期化。シフターの遅延線をここで確保する
void LeadTuner::prepare (double sampleRate, int maxBlockSize, float hysteresisCents)
{
    currentSampleRate = sampleRate;
    noteHysteresisCents = hysteresisCents;
    shifter.prepare (currentSampleRate, maxBlockSize);
    envelope.setTimes (attackSeconds, releaseSeconds, currentSampleRate);
    reset();
}

void LeadTuner::reset() noexcept
{
    shifter.reset();
    stop();
    note = -1;
}

// 鳴っていない状態に戻す。遅延線には書き続ける
void LeadTuner::stop() noexcept
{
    sounding = false;
    envelope.reset();
    shifter.clearVoice();
}

LeadTuner::BlockInfo LeadTuner::process (const float* dryInput,
                                         float* leadOutput,
                                         const PitchState& pitchState,
                                         bool enabled,
                                         float tune,
                                         int samples) noexcept
{
    // 窓の長さを更新する (比の追従は鳴っているときだけ計算)
    const auto windowSamples = shifter.updateWindowLength (pitchState.correctionInputPitchHz, samples);

    // 目標の音を決める。平滑化していない tunePitchHz を使う
    const auto canTune = enabled && pitchState.voiced && pitchState.tunePitchHz > 0.0f;
    const auto pitchHz = canTune ? pitchState.tunePitchHz : 0.0f;

    // 音のヒステリシス。追跡器が idle に戻ると今の音を忘れ、次のフレーズは最も近い半音から始まる
    if (pitchState.trackState == TrackState::idle)
        note = -1;

    // 目標の比。補正しないときは 1
    const auto targetRatio = canTune ? getChromaticPitchRatio (pitchHz, noteHysteresisCents, note) : 1.0f;

    const BlockInfo info { pitchHz, canTune ? pitchHz * targetRatio : 0.0f };

    // 開始と停止
    if (enabled)
    {
        if (! sounding)
        {
            shifter.start (targetRatio, windowSamples);
            envelope.gain = 0.0f;
        }

        sounding = true;
        shifter.setTargetRatio (targetRatio);
        envelope.target = canTune ? 1.0f : 0.0f;
    }
    else
    {
        envelope.target = 0.0f;

        if (sounding && envelope.gain <= silenceThreshold)
            stop();
    }

    const auto retuneCoefficient = sounding ? getRetuneCoefficient (tune, currentSampleRate) : 0.0f;

    // 1 サンプルずつ遅延線に書き、鳴っていればシフターの出力を dry と混ぜる
    for (int sample = 0; sample < samples; ++sample)
    {
        const auto drySample = dryInput[sample];
        shifter.write (drySample);

        if (sounding)
        {
            envelope.next();

            const auto shifted = shifter.processSample (retuneCoefficient, windowSamples);
            const auto leadSample = drySample + (shifted - drySample) * envelope.gain;

            leadOutput[sample] = leadSample;

            if (! enabled && envelope.gain <= silenceThreshold)
                stop();
        }
        else
        {
            leadOutput[sample] = drySample;
        }

        shifter.advance();
    }

    return info;
}

// Tune から、リードの比が目標に追いつく 1 次の係数 (サンプルごと)
// 90% に達する時間は Tune が 0 で約 200 ms、1 で約 1 ms: settleMs = 1 + 199 × (1 - tune)²
// 時定数は settleMs / ln(10) になる
float LeadTuner::getRetuneCoefficient (float tune, double sampleRate) noexcept
{
    const auto settleMs = 1.0f + 199.0f * (1.0f - tune) * (1.0f - tune);
    const auto tauSamples = settleMs * 0.001f * static_cast<float> (sampleRate) / 2.302585f;
    return 1.0f - std::exp (-1.0f / tauSamples);
}

// 入力のピッチを最も近い半音にする比。hysteresisCents > 0 なら、今の音 heldNote から 50 + hysteresisCents セント離れるまで変えない
float LeadTuner::getChromaticPitchRatio (float inputFrequencyHz, float hysteresisCents, int& heldNote) noexcept
{
    const auto midiFloat = 69.0f + 12.0f * std::log2 (inputFrequencyHz / 440.0f);
    int targetMidi = juce::roundToInt (midiFloat);

    if (hysteresisCents > 0.0f)
    {
        if (heldNote < 0 || std::abs (midiFloat - static_cast<float> (heldNote)) * 100.0f > 50.0f + hysteresisCents)
            heldNote = targetMidi;

        targetMidi = heldNote;
    }

    const auto targetHz = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (targetMidi));
    return juce::jlimit (WindowShifter::minPitchRatio, WindowShifter::maxPitchRatio, targetHz / inputFrequencyHz);
}
} // namespace voxchord
