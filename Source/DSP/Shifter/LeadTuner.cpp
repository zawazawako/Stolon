#include "LeadTuner.h"

#include <cmath>

namespace voxchord
{
// 再生開始前の初期化。シフターの遅延線をここで確保する
void LeadTuner::prepare (double sampleRate, int maxBlockSize, float hysteresisCents)
{
    currentSampleRate = juce::jmax (1.0, sampleRate);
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

LeadTuner::BlockInfo LeadTuner::process (const juce::AudioBuffer<float>& dryInput,
                                         juce::AudioBuffer<float>& leadOutput,
                                         const PitchState& pitchState,
                                         bool enabled,
                                         float tune,
                                         int samples) noexcept
{
    // 窓の長さと、比が目標に追いつく速さ (Tune で決まる。Glide とは独立)
    const auto windowSamples = shifter.updateWindowLength (pitchState.correctionInputPitchHz, samples);
    const auto retuneCoefficient = getRetuneCoefficient (tune, currentSampleRate);

    // 目標の音を決める。平滑化していない tunePitchHz を使う
    const auto canTune = enabled && pitchState.voiced && pitchState.tunePitchHz > 0.0f;
    const auto pitchHz = canTune ? pitchState.tunePitchHz : 0.0f;

    // 音のヒステリシス。追跡器が idle に戻ると今の音を忘れ、次のフレーズは最も近い半音から始まる
    if (pitchState.trackState == TrackState::idle)
        note = -1;

    // 目標の比。補正しないときは 1
    float targetRatio = 1.0f;

    if (canTune)
    {
        if (noteHysteresisCents > 0.0f)
            targetRatio = getChromaticPitchRatioWithHysteresis (pitchHz, noteHysteresisCents, note);
        else
            targetRatio = getChromaticPitchRatio (pitchHz);
    }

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

        if (! sounding || envelope.gain <= silenceThreshold)
            stop();
    }

    // 1 サンプルずつ遅延線に書き、鳴っていればシフターの出力を dry と混ぜる
    auto* leadLeft = leadOutput.getWritePointer (0);
    auto* leadRight = leadOutput.getNumChannels() > 1 ? leadOutput.getWritePointer (1) : nullptr;

    for (int sample = 0; sample < samples; ++sample)
    {
        const auto drySample = readMonoInput (dryInput, sample);
        shifter.write (drySample);

        if (enabled || sounding)
        {
            envelope.next();

            const auto shifted = shifter.processSample (retuneCoefficient, windowSamples);
            const auto mix = juce::jlimit (0.0f, 1.0f, envelope.gain);
            const auto leadSample = drySample + (shifted - drySample) * mix;

            leadLeft[sample] = leadSample;

            if (leadRight != nullptr)
                leadRight[sample] = leadSample;

            if (! enabled && envelope.gain <= silenceThreshold)
                stop();
        }
        else
        {
            leadLeft[sample] = dryInput.getSample (0, sample);

            if (leadRight != nullptr)
                leadRight[sample] = dryInput.getNumChannels() > 1 ? dryInput.getSample (1, sample) : leadLeft[sample];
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
    if (sampleRate <= 1.0)
        return 1.0f;

    const auto safeTune = juce::jlimit (0.0f, 1.0f, tune);
    const auto settleMs = 1.0f + 199.0f * (1.0f - safeTune) * (1.0f - safeTune);
    const auto tauSamples = juce::jmax (1.0f,
                                        settleMs * 0.001f * static_cast<float> (sampleRate) / 2.302585f);
    return juce::jlimit (0.0f, 1.0f, 1.0f - std::exp (-1.0f / tauSamples));
}

// 入力のピッチを最も近い半音にする比
float LeadTuner::getChromaticPitchRatio (float inputFrequencyHz) noexcept
{
    if (inputFrequencyHz <= 0.0f)
        return 1.0f;

    const auto midiFloat = 69.0f + 12.0f * std::log2 (inputFrequencyHz / 440.0f);
    const auto nearestMidi = juce::roundToInt (midiFloat);
    const auto targetHz = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (nearestMidi));
    return juce::jlimit (WindowShifter::minPitchRatio, WindowShifter::maxPitchRatio, targetHz / inputFrequencyHz);
}

// ヒステリシスつきで半音にする比。今の音 heldNote から 50 + hysteresisCents セント離れるまで heldNote を変えない
float LeadTuner::getChromaticPitchRatioWithHysteresis (float inputFrequencyHz, float hysteresisCents, int& heldNote) noexcept
{
    if (inputFrequencyHz <= 0.0f)
        return 1.0f;

    const auto midiFloat = 69.0f + 12.0f * std::log2 (inputFrequencyHz / 440.0f);
    if (heldNote < 0 || std::abs (midiFloat - static_cast<float> (heldNote)) * 100.0f > 50.0f + hysteresisCents)
        heldNote = juce::roundToInt (midiFloat);

    const auto targetHz = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (heldNote));
    return juce::jlimit (WindowShifter::minPitchRatio, WindowShifter::maxPitchRatio, targetHz / inputFrequencyHz);
}
} // namespace voxchord
