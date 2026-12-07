#include "SimpleChoirEngine.h"

#include "DspBasics.h"

#include <cmath>
#include <limits>

namespace voxchord
{
// 再生開始前の初期化。render で使うメモリはここで確保する
void SimpleChoirEngine::prepare (double sampleRate, int maxBlockSize, const EngineTestSettings& settings)
{
    currentSampleRate = juce::jmax (1.0, sampleRate);
    testSettings = settings;

    // 検出器と Lead Tune
    pitchDetector.prepare (currentSampleRate, testSettings.detector);
    leadTuner.prepare (currentSampleRate, maxBlockSize, juce::jlimit (0.0f, 50.0f, testSettings.leadNoteHysteresisCents));

    // ハーモニーの声部
    for (int slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
        harmonyVoices[static_cast<size_t> (slot)].prepare (slot, currentSampleRate, testSettings.psolaMarkRule);

    harmonyScratch.setSize (2, juce::jmax (1, maxBlockSize), false, false, true);
    ratioClampHitCount = 0; // 診断。reset() では消さない

    prepared = true;
    reset();
}

// 状態のリセット(メモリは解放しない)。PANIC とホストの reset から呼ばれる
void SimpleChoirEngine::reset() noexcept
{
    pitchDetector.reset();
    leadTuner.reset();
    renderedSamples = 0;
    pitchState = {};

    for (auto& voice : harmonyVoices)
        voice.reset();

    harmonyScratch.clear();
}

// 1 ブロック分の入力から、ハーモニー (wet) と音程を直したリード (lead) を作る
void SimpleChoirEngine::render (const juce::AudioBuffer<float>& dryInput,
                                juce::AudioBuffer<float>& wetOutput,
                                juce::AudioBuffer<float>& leadOutput,
                                const MidiVoiceState::NoteSnapshot& activeNotes,
                                const RenderSettings& settings) noexcept
{
    // 出力を消してから足し込む
    wetOutput.clear();
    leadOutput.clear();

    const auto samples = juce::jmin (dryInput.getNumSamples(),
                                     juce::jmin (wetOutput.getNumSamples(), leadOutput.getNumSamples()));
    const auto outputChannels = wetOutput.getNumChannels();
    const auto leadOutputChannels = leadOutput.getNumChannels();

    if (samples <= 0 || outputChannels <= 0 || leadOutputChannels <= 0 || ! prepared)
        return;

    // 引数を範囲に収める
    const auto safeGlide = juce::jlimit (0.0f, 1.0f, settings.glide);
    const auto safeCharacterMode = HarmonyVoice::sanitizeCharacterMode (settings.characterMode);
    const auto safeCharacterAmount = juce::jlimit (0.0f, 1.0f, settings.characterAmountSmoothed);
    const auto activeCount = countActiveVoices (activeNotes);

    // 比が目標に追いつく速さ
    const auto glideCoefficient = getGlideCoefficient (safeGlide, currentSampleRate);
    const auto transitionRatioCoefficient = getNoteTransitionRatioCoefficient (currentSampleRate);
    const auto ratioSmoothingCoefficient = safeGlide <= 0.001f
                                               ? transitionRatioCoefficient
                                               : juce::jmin (transitionRatioCoefficient, glideCoefficient);

    // 入力のピッチを検出する。テスト用の道具の入口はプラグインでは何もしない
    setDetectorProbeForBlock();
    pitchState = pitchDetector.processBlock (dryInput);
    applyPitchOverride();
    renderedSamples += samples;

    // Lead Tune
    const auto lead = leadTuner.process (dryInput, leadOutput, pitchState, settings.leadTuneEnabled, settings.tune, samples);
    pitchState.leadPitchHz = lead.pitchHz;
    pitchState.leadTargetHz = lead.targetHz;

    const auto inputFrequencyHz = pitchState.correctionInputPitchHz;

    // ハーモニーの声部を 1 つずつ処理して出力に足す
    auto* monoInput = harmonyScratch.getWritePointer (0);
    auto* voiceOutput = harmonyScratch.getWritePointer (1);

    for (int sample = 0; sample < samples; ++sample)
        monoInput[sample] = readMonoInput (dryInput, sample);

    // 比の追従の係数をブロック単位に直す
    const auto ratioBlockAlpha = ratioSmoothingCoefficient >= 1.0f
                                     ? 1.0f
                                     : 1.0f - std::pow (1.0f - ratioSmoothingCoefficient,
                                                        static_cast<float> (samples));

    // 有声と無声の切り替え。子音や息はシフターの遅れに合わせた dry のまま通す
    const float voicedAmount = pitchState.voiced ? 1.0f : 0.0f;

    auto* left = wetOutput.getWritePointer (0);
    auto* right = outputChannels > 1 ? wetOutput.getWritePointer (1) : nullptr;
    int activeIndex = 0;

    for (int slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
    {
        auto& voice = harmonyVoices[static_cast<size_t> (slot)];
        const auto midiNote = activeNotes[static_cast<size_t> (slot)];
        voice.advanceCharacterLfo (samples);

        // 鍵が離れた声部は、エンベロープが消えるまで鳴らす
        auto audible = true;

        if (midiNote < 0)
        {
            audible = voice.release();
        }
        else
        {
            const auto pan = getPanForVoice (activeIndex++, activeCount, settings.spread);
            voice.play (midiNote, inputFrequencyHz, pan, safeCharacterMode, safeCharacterAmount);
        }

        voice.processBlock (monoInput, voiceOutput, samples, inputFrequencyHz, ratioBlockAlpha, voicedAmount);

        if (audible)
            voice.mixInto (voiceOutput, left, right, samples, safeCharacterMode, safeCharacterAmount);
    }

    publishBlockDiagnostics (activeNotes, settings, inputFrequencyHz);
}

// 以下は診断とテスト用の道具の入口。プラグインの音には影響しない

// テスト用の道具だけが使う: フレームの記録のための正解ピッチを検出器に渡す。プラグインでは 0
void SimpleChoirEngine::setDetectorProbeForBlock() noexcept
{
    auto blockProbeHz = 0.0f;

    if (const auto* probeTrack = testSettings.dipProbeHz)
    {
        const auto hop = testSettings.dipProbeHopSamples;
        const auto index = hop > 0 ? renderedSamples / hop : std::int64_t { -1 };

        if (index >= 0 && index < testSettings.dipProbeCount)
            blockProbeHz = probeTrack[static_cast<size_t> (index)];
    }

    pitchDetector.setProbeHz (blockProbeHz);
}

// リプレイのハーネス用の正解ピッチで、検出したピッチを上書きする。プラグインでは何もしない
void SimpleChoirEngine::applyPitchOverride() noexcept
{
    const auto* overrideHz = testSettings.pitchOverrideHz;

    if (overrideHz == nullptr)
        return;

    const auto hop = testSettings.pitchOverrideHopSamples;
    const auto index = hop > 0 ? renderedSamples / hop : std::int64_t { -1 };

    if (index < 0 || index >= testSettings.pitchOverrideCount)
        return;

    const auto i = static_cast<size_t> (index);

    if (overrideHz[i] > 0.0f)
    {
        pitchState.correctionInputPitchHz = overrideHz[i];
        // Lead Tune は tunePitchHz を読むので、こちらも上書きする
        pitchState.tunePitchHz = overrideHz[i];
    }

    if (const auto* overrideVoiced = testSettings.pitchOverrideVoiced)
        if (overrideVoiced[i] >= 0)
            pitchState.voiced = overrideVoiced[i] > 0;
}

// ブロックの終わりに診断の値を pitchState に書く
void SimpleChoirEngine::publishBlockDiagnostics (const MidiVoiceState::NoteSnapshot& activeNotes,
                                                 const RenderSettings& settings,
                                                 float inputFrequencyHz) noexcept
{
    pitchState.characterAmountRaw = juce::jlimit (0.0f, 1.0f, settings.characterAmountRaw);
    pitchState.characterAmountSmoothed = juce::jlimit (0.0f, 1.0f, settings.characterAmountSmoothed);

    // 比が PSOLA の範囲を外れた声部を数え、最も低い音の声部 (代表) の比を書く
    // 比は Character でずらす前の値。鳴っている声部がなければ代表の比は 0
    int representativeNote = -1;
    pitchState.representativePitchRatioRaw = 0.0f;
    pitchState.representativePitchRatioClamped = 0.0f;

    for (int slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
    {
        const auto note = activeNotes[static_cast<size_t> (slot)];

        if (note < 0)
            continue;

        const auto targetHz = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (note));
        const auto rawRatio = inputFrequencyHz > 0.0f ? targetHz / inputFrequencyHz : 1.0f;

        if (rawRatio < HarmonyVoice::minPitchRatio || rawRatio > HarmonyVoice::maxPitchRatio)
            ++ratioClampHitCount;

        if (representativeNote < 0 || note < representativeNote)
        {
            representativeNote = note;
            pitchState.representativePitchRatioRaw = rawRatio;
            pitchState.representativePitchRatioClamped = harmonyVoices[static_cast<size_t> (slot)].getTargetRatio();
        }
    }

    pitchState.ratioClampHitCount = ratioClampHitCount;

    // 声部 0 の PSOLA の印の数
    const auto& markStats = harmonyVoices[0].getMarkStats();
    pitchState.psolaMarkCount = markStats.marks;
    pitchState.psolaMarkFallbackCount = markStats.fallbacks;
    pitchState.psolaMarkSlipCount = markStats.slips;
}

// 押鍵のある声部の数
int SimpleChoirEngine::countActiveVoices (const MidiVoiceState::NoteSnapshot& activeNotes) noexcept
{
    int count = 0;

    for (const auto note : activeNotes)
    {
        if (note >= 0)
            ++count;
    }

    return count;
}

// 鳴っている声部を左から右へ等間隔に並べ、Spread で幅を決める。1 声部なら中央
float SimpleChoirEngine::getPanForVoice (int activeIndex, int activeCount, float spread) noexcept
{
    const auto safeSpread = juce::jlimit (0.0f, 1.0f, spread);

    if (activeCount <= 1)
        return 0.0f;

    const auto normalized = static_cast<float> (activeIndex) / static_cast<float> (activeCount - 1);
    return (normalized * 2.0f - 1.0f) * safeSpread;
}

// Glide から、比が目標に追いつく 1 次の係数 (サンプルごと)。時定数は 5〜500 ms で、Glide が 0 なら即座に追いつく
float SimpleChoirEngine::getGlideCoefficient (float glide, double sampleRate) noexcept
{
    const auto safeGlide = juce::jlimit (0.0f, 1.0f, glide);

    if (safeGlide <= 0.001f || sampleRate <= 1.0)
        return 1.0f;

    const auto glideSeconds = 0.005f + safeGlide * safeGlide * 0.495f;
    return 1.0f - std::exp (-1.0f / (glideSeconds * static_cast<float> (sampleRate)));
}

// 比が目標に追いつく最も速い係数。時定数は 8 ms で、Glide が 0 でも比は跳ばない
float SimpleChoirEngine::getNoteTransitionRatioCoefficient (double sampleRate) noexcept
{
    return getOnePoleCoefficient (noteTransitionRatioSmoothingSeconds, sampleRate);
}

} // namespace voxchord
