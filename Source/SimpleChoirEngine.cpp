#include "SimpleChoirEngine.h"

#include "DspBasics.h"

#include <cmath>
#include <limits>

namespace voxchord
{
// プロセス全体の設定。テスト用の道具が比較のために変え、プラグインは既定値のまま使う
namespace
{
    std::atomic<float> leadNoteHysteresisSetting { 20.0f };
    std::atomic<const float*> pitchOverrideHz { nullptr };
    std::atomic<const signed char*> pitchOverrideVoiced { nullptr };
    std::atomic<int> pitchOverrideCount { 0 };
    std::atomic<int> pitchOverrideHopSamples { 0 };
    std::atomic<const float*> dipProbeHz { nullptr };
    std::atomic<int> dipProbeCount { 0 };
    std::atomic<int> dipProbeHopSamples { 0 };
}

// 以下は上の設定の読み書き

// リプレイのハーネス用の正解ピッチの表を登録する
// hz を最後に release で書くので、hz を acquire で読んだ側には残りの値もそろって見える
void setPitchOverrideTrack (const float* hz, const signed char* voiced, int count, int hopSamples) noexcept
{
    pitchOverrideCount.store (hz != nullptr ? count : 0, std::memory_order_relaxed);
    pitchOverrideHopSamples.store (hopSamples, std::memory_order_relaxed);
    pitchOverrideVoiced.store (voiced, std::memory_order_relaxed);
    pitchOverrideHz.store (hz, std::memory_order_release);
}

void setLeadNoteHysteresisCents (float cents) noexcept
{
    leadNoteHysteresisSetting.store (juce::jlimit (0.0f, 50.0f, cents), std::memory_order_relaxed);
}

float getLeadNoteHysteresisCents() noexcept
{
    return leadNoteHysteresisSetting.load (std::memory_order_relaxed);
}

// フレーム診断用の正解ピッチの表を登録する。書く順序は setPitchOverrideTrack と同じ
void setDipProbeTrack (const float* hz, int count, int hopSamples) noexcept
{
    dipProbeCount.store (hz != nullptr ? count : 0, std::memory_order_relaxed);
    dipProbeHopSamples.store (hopSamples, std::memory_order_relaxed);
    dipProbeHz.store (hz, std::memory_order_release);
}

// 再生開始前の初期化。render で使うメモリはここで確保する
void SimpleChoirEngine::prepare (double sampleRate, int maxBlockSize)
{
    // 窓方式のシフターの窓と遅延線
    currentSampleRate = juce::jmax (1.0, sampleRate);
    pitchWindowSamples = getFixedPitchWindowSamples (currentSampleRate);
    minimumDelaySamples = juce::jlimit (32, 1024, juce::roundToInt (currentSampleRate * 0.004));
    delayBufferSize = juce::jmax (minimumDelaySamples + inputSyncedMaxWindowSamples * 2 + maxBlockSize + 8,
                                  juce::roundToInt (currentSampleRate * 0.25));

    delayBuffer.setSize (1, delayBufferSize, false, false, true);

    // 検出器と Lead Tune。プロセス全体の設定はここで読む
    pitchDetector.prepare (currentSampleRate);
    leadNoteHysteresisCents = getLeadNoteHysteresisCents();

    // ハーモニーの声部の PSOLA。リードは窓方式のシフターを使う
    psolaScratch.setSize (MidiVoiceState::maxVoices + 1, juce::jmax (1, maxBlockSize), false, false, true);
    ratioClampHitCount = 0; // 診断。reset() では消さない

    for (auto& shifter : psolaVoiceShifters)
        shifter.prepare (currentSampleRate, psolaMinF0Hz, psolaMinPitchRatio,
                         psolaGrainCapPeriods, psolaRightHalfFactor);

    reset();
}

// 状態のリセット(メモリは解放しない)。PANIC とホストの reset から呼ばれる
void SimpleChoirEngine::reset() noexcept
{
    delayBuffer.clear();
    writeIndex = 0;
    pitchDetector.reset();
    lastDetectedInputFrequencyHz = 0.0f;
    windowPitchHz = 0.0f;
    renderedSamples = 0;
    pitchState = {};

    for (auto& voice : voiceStates)
        resetVoice (voice);

    resetVoice (leadVoiceState);
    leadNote = -1;
    characterLfoPhases.fill (0.0f);

    psolaScratch.clear();

    for (auto& shifter : psolaVoiceShifters)
        shifter.reset();

    psolaTargetRatios.fill (1.0f);
    psolaCurrentRatios.fill (1.0f);

    for (auto& filter : psolaHighpassFilters)
    {
        filter.setIdentity();
        filter.reset();
    }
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

    if (samples <= 0 || outputChannels <= 0 || leadOutputChannels <= 0 || delayBufferSize <= 0)
        return;

    // 引数を範囲に収める
    const auto safeGlide = juce::jlimit (0.0f, 1.0f, settings.glide);
    const auto safeCharacterMode = sanitizeCharacterMode (settings.characterMode);
    const auto safeCharacterAmount = juce::jlimit (0.0f, 1.0f, settings.characterAmountSmoothed);
    const auto activeCount = countActiveVoices (activeNotes);

    // 比が目標に追いつく速さ
    const auto glideCoefficient = getGlideCoefficient (safeGlide, currentSampleRate);
    const auto transitionRatioCoefficient = getNoteTransitionRatioCoefficient (currentSampleRate);
    const auto ratioSmoothingCoefficient = safeGlide <= 0.001f
                                               ? transitionRatioCoefficient
                                               : juce::jmin (transitionRatioCoefficient, glideCoefficient);
    // リードの比の速さは Tune で決める。Glide とは独立
    const auto leadRetuneCoefficient = getLeadRetuneCoefficient (settings.tune, currentSampleRate);

    // 入力のピッチを検出する。テスト用の道具の入口はプラグインでは何もしない
    setDetectorProbeForBlock();
    pitchState = pitchDetector.processBlock (dryInput);
    applyPitchOverride();
    renderedSamples += samples;

    // 入力のピッチと、窓方式のシフターの窓の長さ
    const auto inputFrequencyHz = pitchState.correctionInputPitchHz;
    lastDetectedInputFrequencyHz = inputFrequencyHz;
    const auto windowFrequencyHz = updateWindowPitchHz (inputFrequencyHz, samples);
    const auto activePitchWindowSamples = useInputSyncedPitchWindowByDefault
                                              ? getInputSyncedPitchWindowSamples (windowFrequencyHz, currentSampleRate)
                                              : pitchWindowSamples;

    // Lead Tune の目標の音を決める。平滑化していない tunePitchHz を使う
    const auto leadCanTune = settings.leadTuneEnabled && pitchState.voiced && pitchState.tunePitchHz > 0.0f;
    const auto leadPitchHz = leadCanTune ? pitchState.tunePitchHz : 0.0f;
    pitchState.leadPitchHz = leadPitchHz;

    // 音のヒステリシス。追跡器が idle に戻ると今の音を忘れ、次のフレーズは最も近い半音から始まる
    if (pitchState.trackState == 0)
        leadNote = -1;

    // リードの目標の比。補正しないときは 1
    float leadTargetRatio = 1.0f;

    if (leadCanTune)
    {
        if (leadNoteHysteresisCents > 0.0f)
            leadTargetRatio = getChromaticLeadPitchRatioWithHysteresis (leadPitchHz, leadNoteHysteresisCents, leadNote);
        else
            leadTargetRatio = getChromaticLeadPitchRatio (leadPitchHz);
    }

    pitchState.leadTargetHz = leadCanTune ? leadPitchHz * leadTargetRatio : 0.0f;

    // リードの声部の開始と停止
    if (settings.leadTuneEnabled)
    {
        if (! leadVoiceState.sounding)
        {
            leadVoiceState.phaseA = 0.0f;
            leadVoiceState.phaseB = 0.5f;
            leadVoiceState.windowSamplesA = activePitchWindowSamples;
            leadVoiceState.windowSamplesB = activePitchWindowSamples;
            leadVoiceState.currentPitchRatio = leadTargetRatio;
            leadVoiceState.envelopeGain = 0.0f;
        }

        leadVoiceState.sounding = true;
        leadVoiceState.targetPitchRatio = leadTargetRatio;
        leadVoiceState.targetEnvelopeGain = leadCanTune ? 1.0f : 0.0f;
    }
    else
    {
        leadVoiceState.targetEnvelopeGain = 0.0f;

        if (! leadVoiceState.sounding || leadVoiceState.envelopeGain <= voiceEnvelopeSilenceThreshold)
            resetVoice (leadVoiceState);
    }

    // Character の Vowel で使う声部ごとの LFO を進める。止めずに回すので、弾き直した音も揺れ続ける
    {
        static constexpr std::array<float, MidiVoiceState::maxVoices> lfoRatesHz {{
            0.11f, 0.17f, 0.08f, 0.22f, 0.13f, 0.19f, 0.10f, 0.15f
        }};

        for (int slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
        {
            auto& phase = characterLfoPhases[static_cast<size_t> (slot)];
            phase += juce::MathConstants<float>::twoPi * lfoRatesHz[static_cast<size_t> (slot)]
                   * static_cast<float> (samples) / static_cast<float> (currentSampleRate);

            if (phase > juce::MathConstants<float>::twoPi)
                phase -= juce::MathConstants<float>::twoPi;
        }
    }

    // 声部ごとに目標の比・パン・ゲイン・音色を決め、鳴らす声部を renderSlots に集める
    std::array<int, MidiVoiceState::maxVoices> renderSlots {};
    int activeIndex = 0;
    int renderCount = 0;

    for (int slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
    {
        auto& voice = voiceStates[static_cast<size_t> (slot)];
        const auto midiNote = activeNotes[static_cast<size_t> (slot)];

        // 鍵が離れた声部は、エンベロープが消えるまで鳴らす
        if (midiNote < 0)
        {
            voice.targetEnvelopeGain = 0.0f;

            if (voice.sounding && voice.envelopeGain > voiceEnvelopeSilenceThreshold)
                renderSlots[static_cast<size_t> (renderCount++)] = slot;
            else
                resetVoice (voice);

            continue;
        }

        // 比の制限はここだけ。0.25 未満の深い下げも届くように、PSOLA の広い範囲で制限する
        const auto rawTargetRatio = getPitchRatioForNote (midiNote, inputFrequencyHz)
                                        * getCharacterPitchRatio (slot, safeCharacterMode, safeCharacterAmount);
        psolaTargetRatios[static_cast<size_t> (slot)] = juce::jlimit (psolaMinPitchRatio,
                                                                      psolaMaxPitchRatio,
                                                                      rawTargetRatio);

        // 鳴り始めの声部は目標の比から始める
        if (! voice.sounding)
        {
            voice.envelopeGain = 0.0f;
            psolaCurrentRatios[static_cast<size_t> (slot)] = psolaTargetRatios[static_cast<size_t> (slot)];
            voice.sounding = true;
        }

        // パン・ゲイン・Character
        const auto pan = getPanForVoice (activeIndex, activeCount, settings.spread);
        const auto voiceGain = baseVoiceGain * getCharacterGain (slot, safeCharacterMode, safeCharacterAmount);

        voice.targetEnvelopeGain = 1.0f;
        voice.leftGain = voiceGain * (pan <= 0.0f ? 1.0f : 1.0f - pan);
        voice.rightGain = voiceGain * (pan >= 0.0f ? 1.0f : 1.0f + pan);
        voice.monoGain = voiceGain;
        configureCharacterTone (voice,
                                slot,
                                safeCharacterMode,
                                safeCharacterAmount,
                                currentSampleRate,
                                characterLfoPhases[static_cast<size_t> (slot)]);
        renderSlots[static_cast<size_t> (renderCount++)] = slot;
        ++activeIndex;
    }

    // PSOLA で声部ごとに音程を変える
    auto* psolaMono = psolaScratch.getWritePointer (0);

    for (int sample = 0; sample < samples; ++sample)
        psolaMono[sample] = readMonoInput (dryInput, sample);

    // 比の追従の係数をブロック単位に直す
    const auto psolaBlockAlpha = ratioSmoothingCoefficient >= 1.0f
                                     ? 1.0f
                                     : 1.0f - std::pow (1.0f - ratioSmoothingCoefficient,
                                                        static_cast<float> (samples));

    // 有声と無声の切り替え。子音や息はシフターの遅れに合わせた dry のまま通す
    const float psolaVoicedAmount = pitchState.voiced ? 1.0f : 0.0f;

    for (int slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
    {
        const auto slotIndex = static_cast<size_t> (slot);
        psolaCurrentRatios[slotIndex] = psolaBlockAlpha >= 1.0f
                                            ? psolaTargetRatios[slotIndex]
                                            : smoothFrequencyLog (psolaCurrentRatios[slotIndex],
                                                                  psolaTargetRatios[slotIndex],
                                                                  psolaBlockAlpha);

        auto& shifter = psolaVoiceShifters[slotIndex];
        shifter.setInputPitchHz (inputFrequencyHz);
        shifter.setTargetPitchRatio (psolaCurrentRatios[slotIndex]);
        shifter.setVoicedAmount (psolaVoicedAmount);

        auto* voiceOut = psolaScratch.getWritePointer (slot + 1);
        shifter.processBlock (psolaMono, voiceOut, samples);

        // 目標の音より十分低い成分を高域通過フィルタで落とす
        if (inputFrequencyHz > 0.0f)
        {
            const auto targetHz = psolaCurrentRatios[slotIndex] * inputFrequencyHz;
            setHighPassFilter (psolaHighpassFilters[slotIndex],
                               juce::jlimit (30.0f, 1000.0f, 0.6f * targetHz),
                               0.707f,
                               currentSampleRate);
        }

        auto& highpass = psolaHighpassFilters[slotIndex];

        for (int sample = 0; sample < samples; ++sample)
            voiceOut[sample] = highpass.process (voiceOut[sample]);
    }

    // サンプルごとにリードと各声部を混ぜて出力する
    std::array<const float*, MidiVoiceState::maxVoices> psolaVoiceOut {};

    for (int slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
        psolaVoiceOut[static_cast<size_t> (slot)] = psolaScratch.getReadPointer (slot + 1);

    auto* delay = delayBuffer.getWritePointer (0);
    auto* left = wetOutput.getWritePointer (0);
    auto* right = outputChannels > 1 ? wetOutput.getWritePointer (1) : nullptr;
    auto* leadLeft = leadOutput.getWritePointer (0);
    auto* leadRight = leadOutputChannels > 1 ? leadOutput.getWritePointer (1) : nullptr;

    // エンベロープの係数。サンプルレートだけで決まる
    const auto leadAttackCoefficient = getEnvelopeCoefficient (leadAttackSeconds, currentSampleRate);
    const auto leadReleaseCoefficient = getEnvelopeCoefficient (leadReleaseSeconds, currentSampleRate);
    const auto voiceAttackCoefficient = getEnvelopeCoefficient (voiceAttackSeconds, currentSampleRate);
    const auto voiceReleaseCoefficient = getEnvelopeCoefficient (voiceReleaseSeconds, currentSampleRate);

    for (int sample = 0; sample < samples; ++sample)
    {
        const auto drySample = readMonoInput (dryInput, sample);
        delay[writeIndex] = drySample;

        // リード。Lead Tune が無効でリリースも終わっていれば dry をそのまま渡す
        if (settings.leadTuneEnabled || leadVoiceState.sounding)
        {
            const auto leadEnvelopeCoefficient = leadVoiceState.targetEnvelopeGain > leadVoiceState.envelopeGain
                                                     ? leadAttackCoefficient
                                                     : leadReleaseCoefficient;
            leadVoiceState.envelopeGain += (leadVoiceState.targetEnvelopeGain - leadVoiceState.envelopeGain)
                                         * leadEnvelopeCoefficient;

            // リードは常に窓方式のシフターを使う
            const auto leadShifted = renderPitchShiftedSample (leadVoiceState, leadRetuneCoefficient, activePitchWindowSamples);
            const auto leadMix = juce::jlimit (0.0f, 1.0f, leadVoiceState.envelopeGain);
            const auto leadSample = drySample + (leadShifted - drySample) * leadMix;

            leadLeft[sample] = leadSample;

            if (leadRight != nullptr)
                leadRight[sample] = leadSample;

            if (! settings.leadTuneEnabled && leadVoiceState.envelopeGain <= voiceEnvelopeSilenceThreshold)
                resetVoice (leadVoiceState);
        }
        else
        {
            leadLeft[sample] = dryInput.getSample (0, sample);

            if (leadRight != nullptr)
                leadRight[sample] = dryInput.getNumChannels() > 1 ? dryInput.getSample (1, sample) : leadLeft[sample];
        }

        // ハーモニーの各声部: エンベロープ、音色、パン
        for (int index = 0; index < renderCount; ++index)
        {
            auto& voice = voiceStates[static_cast<size_t> (renderSlots[static_cast<size_t> (index)])];
            const auto envelopeCoefficient = voice.targetEnvelopeGain > voice.envelopeGain
                                                 ? voiceAttackCoefficient
                                                 : voiceReleaseCoefficient;
            voice.envelopeGain += (voice.targetEnvelopeGain - voice.envelopeGain) * envelopeCoefficient;

            const auto shifted = psolaVoiceOut[static_cast<size_t> (renderSlots[static_cast<size_t> (index)])][sample];
            const auto charactered = applyCharacterTone (voice,
                                                         shifted,
                                                         safeCharacterMode,
                                                         safeCharacterAmount);

            const auto enveloped = charactered * voice.envelopeGain;

            left[sample] += enveloped * (outputChannels > 1 ? voice.leftGain : voice.monoGain);

            if (right != nullptr)
                right[sample] += enveloped * voice.rightGain;
        }

        writeIndex = (writeIndex + 1) % delayBufferSize;
    }

    publishBlockDiagnostics (activeNotes, settings, inputFrequencyHz);
}

// 以下は診断とテスト用の道具の入口。プラグインの音には影響しない

// テスト用の道具だけが使う: フレームの記録のための正解ピッチを検出器に渡す。プラグインでは 0
void SimpleChoirEngine::setDetectorProbeForBlock() noexcept
{
    auto blockProbeHz = 0.0f;

    if (const auto* probeTrack = dipProbeHz.load (std::memory_order_acquire))
    {
        const auto hop = dipProbeHopSamples.load (std::memory_order_relaxed);
        const auto index = hop > 0 ? renderedSamples / hop : std::int64_t { -1 };

        if (index >= 0 && index < dipProbeCount.load (std::memory_order_relaxed))
            blockProbeHz = probeTrack[static_cast<size_t> (index)];
    }

    pitchDetector.setProbeHz (blockProbeHz);
}

// リプレイのハーネス用の正解ピッチで、検出したピッチを上書きする。プラグインでは何もしない
void SimpleChoirEngine::applyPitchOverride() noexcept
{
    const auto* overrideHz = pitchOverrideHz.load (std::memory_order_acquire);

    if (overrideHz == nullptr)
        return;

    const auto hop = pitchOverrideHopSamples.load (std::memory_order_relaxed);
    const auto index = hop > 0 ? renderedSamples / hop : std::int64_t { -1 };

    if (index < 0 || index >= pitchOverrideCount.load (std::memory_order_relaxed))
        return;

    const auto i = static_cast<size_t> (index);

    if (overrideHz[i] > 0.0f)
    {
        pitchState.correctionInputPitchHz = overrideHz[i];
        // Lead Tune は tunePitchHz を読むので、こちらも上書きする
        pitchState.tunePitchHz = overrideHz[i];
    }

    if (const auto* overrideVoiced = pitchOverrideVoiced.load (std::memory_order_relaxed))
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

        if (rawRatio < psolaMinPitchRatio || rawRatio > psolaMaxPitchRatio)
            ++ratioClampHitCount;

        if (representativeNote < 0 || note < representativeNote)
        {
            representativeNote = note;
            pitchState.representativePitchRatioRaw = rawRatio;
            pitchState.representativePitchRatioClamped = psolaTargetRatios[static_cast<size_t> (slot)];
        }
    }

    pitchState.ratioClampHitCount = ratioClampHitCount;

    // 声部 0 の PSOLA の印の数
    const auto& markStats = psolaVoiceShifters[0].getMarkStats();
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


// 入力のピッチを MIDI ノートの音にする比。ピッチがなければ 1
// ここでは範囲に収めない。窓方式のシフターと PSOLA は、それぞれ比を使う所で自分の範囲に収める
float SimpleChoirEngine::getPitchRatioForNote (int midiNote, float inputFrequencyHz) noexcept
{
    if (inputFrequencyHz <= 0.0f)
        return 1.0f;

    const auto targetFrequency = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (midiNote));
    return targetFrequency / inputFrequencyHz;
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

// Tune から、リードの比が目標に追いつく 1 次の係数 (サンプルごと)
// 90% に達する時間は Tune が 0 で約 200 ms、1 で約 1 ms: settleMs = 1 + 199 × (1 - tune)²
// 時定数は settleMs / ln(10) になる
float SimpleChoirEngine::getLeadRetuneCoefficient (float tune, double sampleRate) noexcept
{
    if (sampleRate <= 1.0)
        return 1.0f;

    const auto safeTune = juce::jlimit (0.0f, 1.0f, tune);
    const auto settleMs = 1.0f + 199.0f * (1.0f - safeTune) * (1.0f - safeTune);
    const auto tauSamples = juce::jmax (1.0f,
                                        settleMs * 0.001f * static_cast<float> (sampleRate) / 2.302585f);
    return juce::jlimit (0.0f, 1.0f, 1.0f - std::exp (-1.0f / tauSamples));
}

// 比が目標に追いつく最も速い係数。時定数は 8 ms で、Glide が 0 でも比は跳ばない
float SimpleChoirEngine::getNoteTransitionRatioCoefficient (double sampleRate) noexcept
{
    return getEnvelopeCoefficient (noteTransitionRatioSmoothingSeconds, sampleRate);
}

// 時定数 timeSeconds の 1 次の係数 (サンプルごと)
float SimpleChoirEngine::getEnvelopeCoefficient (float timeSeconds, double sampleRate) noexcept
{
    if (timeSeconds <= 0.0f || sampleRate <= 1.0)
        return 1.0f;

    return 1.0f - std::exp (-1.0f / (timeSeconds * static_cast<float> (sampleRate)));
}

// Character の種類を 1〜4 に収める。1 Warm、2 Bright、3 Vowel、4 Digital
int SimpleChoirEngine::sanitizeCharacterMode (int characterMode) noexcept
{
    return juce::jlimit (1, 4, characterMode);
}

// 入力のピッチを最も近い半音にする比
float SimpleChoirEngine::getChromaticLeadPitchRatio (float inputFrequencyHz) noexcept
{
    if (inputFrequencyHz <= 0.0f)
        return 1.0f;

    const auto midiFloat = 69.0f + 12.0f * std::log2 (inputFrequencyHz / 440.0f);
    const auto nearestMidi = juce::roundToInt (midiFloat);
    const auto targetHz = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (nearestMidi));
    return juce::jlimit (minPitchRatio, maxPitchRatio, targetHz / inputFrequencyHz);
}

// ヒステリシスつきで半音にする比。今の音 note から 50 + hysteresisCents セント離れるまで note を変えない
float SimpleChoirEngine::getChromaticLeadPitchRatioWithHysteresis (float inputFrequencyHz, float hysteresisCents, int& note) noexcept
{
    if (inputFrequencyHz <= 0.0f)
        return 1.0f;

    const auto midiFloat = 69.0f + 12.0f * std::log2 (inputFrequencyHz / 440.0f);
    if (note < 0 || std::abs (midiFloat - static_cast<float> (note)) * 100.0f > 50.0f + hysteresisCents)
        note = juce::roundToInt (midiFloat);

    const auto targetHz = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (note));
    return juce::jlimit (minPitchRatio, maxPitchRatio, targetHz / inputFrequencyHz);
}

// Character: 声部ごとに音程を少しずらす比
float SimpleChoirEngine::getCharacterPitchRatio (int slot, int characterMode, float characterAmount) noexcept
{
    static constexpr std::array<float, MidiVoiceState::maxVoices> centsBySlot {{
        -5.0f, 4.0f, -3.0f, 6.0f, -6.0f, 3.0f, -4.0f, 5.0f
    }};

    const auto mode = sanitizeCharacterMode (characterMode);
    const auto amount = juce::jlimit (0.0f, 1.0f, characterAmount);
    // ずらす量は Vowel で最大、Warm で 4 割。Bright と Digital はずらさない
    const auto multiplier = mode == 3 ? 1.0f : (mode == 1 ? 0.4f : 0.0f);
    const auto cents = centsBySlot[static_cast<size_t> (juce::jlimit (0, MidiVoiceState::maxVoices - 1, slot))]
                     * multiplier
                     * amount;

    return std::exp2 (cents / 1200.0f);
}

// Character: 声部ごとに音量を少しばらつかせる係数。Digital で最大
float SimpleChoirEngine::getCharacterGain (int slot, int characterMode, float characterAmount) noexcept
{
    static constexpr std::array<float, MidiVoiceState::maxVoices> gainOffsetsBySlot {{
        -0.025f, 0.02f, -0.015f, 0.025f, -0.02f, 0.015f, -0.025f, 0.02f
    }};

    const auto mode = sanitizeCharacterMode (characterMode);
    const auto amount = juce::jlimit (0.0f, 1.0f, characterAmount);
    const auto baseAmount = mode == 4 ? 1.0f : 0.55f;
    const auto effectiveAmount = baseAmount * amount;
    return juce::jmax (0.0f,
                       1.0f + gainOffsetsBySlot[static_cast<size_t> (juce::jlimit (0, MidiVoiceState::maxVoices - 1, slot))]
                                  * effectiveAmount);
}

// Character の種類と Amount から、声部の 3 つのフィルタの係数を決める
void SimpleChoirEngine::configureCharacterTone (VoicePitchState& voice,
                                                int slot,
                                                int characterMode,
                                                float characterAmount,
                                                double sampleRate,
                                                float lfoPhase) noexcept
{
    static constexpr std::array<float, MidiVoiceState::maxVoices> vowelCenterHz {{
        750.0f, 1050.0f, 1350.0f, 1700.0f, 2100.0f, 2500.0f, 950.0f, 1500.0f
    }};
    static constexpr std::array<float, MidiVoiceState::maxVoices> vowelGainDbBySlot {{
        6.0f, -4.0f, 5.0f, -3.5f, 4.5f, -3.0f, 5.5f, -4.0f
    }};

    const auto mode = sanitizeCharacterMode (characterMode);
    const auto amount = juce::jlimit (0.0f, 1.0f, characterAmount);
    const auto safeSlot = static_cast<size_t> (juce::jlimit (0, MidiVoiceState::maxVoices - 1, slot));

    // 種類が変わったらフィルタの状態を消す
    if (voice.lastCharacterMode != mode)
    {
        voice.characterFilter1.reset();
        voice.characterFilter2.reset();
        voice.characterFilter3.reset();
        voice.lastCharacterMode = mode;
    }

    voice.characterFilter1.setIdentity();
    voice.characterFilter2.setIdentity();
    voice.characterFilter3.setIdentity();

    switch (mode)
    {
        case 1: // Warm: 高域を削り、低い中域を持ち上げる。厚く暗い音
            setHighShelfFilter (voice.characterFilter1, 3500.0f, -9.0f * amount, 0.7f, sampleRate);
            setPeakingFilter (voice.characterFilter2, 300.0f, 4.5f * amount, 0.9f, sampleRate);
            break;

        case 2: // Bright: 高域とプレゼンスを持ち上げ、低い中域を削る
            setHighShelfFilter (voice.characterFilter1, 6000.0f, 7.0f * amount, 0.7f, sampleRate);
            setPeakingFilter (voice.characterFilter2, 3200.0f, 4.5f * amount, 1.4f, sampleRate);
            setPeakingFilter (voice.characterFilter3, 280.0f, -4.0f * amount, 0.9f, sampleRate);
            break;

        case 3: // Vowel: 声部ごとのフォルマントを LFO でゆっくり動かす
        {
            const auto sweep = 1.0f + 0.18f * amount * std::sin (lfoPhase);
            setPeakingFilter (voice.characterFilter1,
                              vowelCenterHz[safeSlot] * sweep,
                              vowelGainDbBySlot[safeSlot] * 2.2f * amount,
                              2.5f,
                              sampleRate);
            break;
        }

        case 4: // Digital: 高域とプレゼンスを持ち上げる。サンプルホールドは applyCharacterTone でかける
            setHighShelfFilter (voice.characterFilter1, 4500.0f, 6.0f * amount, 0.7f, sampleRate);
            setPeakingFilter (voice.characterFilter2, 2400.0f, 3.0f * amount, 1.2f, sampleRate);
            break;

        default:
            break;
    }
}

// 1 サンプルに Character の音色をかける。Amount で元の音と混ぜる
float SimpleChoirEngine::applyCharacterTone (VoicePitchState& voice,
                                             float sample,
                                             int characterMode,
                                             float characterAmount) noexcept
{
    const auto mode = sanitizeCharacterMode (characterMode);
    const auto amount = juce::jlimit (0.0f, 1.0f, characterAmount);

    if (amount <= 0.0001f)
        return sample;

    auto coloured = voice.characterFilter1.process (sample);
    coloured = voice.characterFilter2.process (coloured);
    coloured = voice.characterFilter3.process (coloured);

    if (mode == 1)
    {
        coloured = applySoftSaturation (coloured, 1.0f + 0.6f * amount, 0.5f * amount);
    }
    else if (mode == 4)
    {
        // サンプルホールドで粗くしてから歪ませる。Amount が 1 なら 10 サンプル保持する (44.1 kHz で約 4.4 kHz 相当)
        const auto holdLength = 1 + juce::roundToInt (9.0f * amount);

        if (voice.decimatorHoldCounter <= 0)
        {
            voice.decimatorHoldValue = coloured;
            voice.decimatorHoldCounter = holdLength;
        }

        --voice.decimatorHoldCounter;
        coloured = voice.decimatorHoldValue;
        coloured = applySoftSaturation (coloured, 1.0f + 1.2f * amount, 0.65f * amount);
    }

    return sample + (coloured - sample) * amount;
}

// 以下の 3 つは RBJ の cookbook の式で biquad の係数を決める

// ピーキング。ゲインがほぼ 0 なら素通し
void SimpleChoirEngine::setPeakingFilter (VoicePitchState::CharacterBiquad& filter,
                                          float frequencyHz,
                                          float gainDb,
                                          float q,
                                          double sampleRate) noexcept
{
    if (sampleRate <= 1.0 || std::abs (gainDb) < 0.001f)
    {
        filter.setIdentity();
        return;
    }

    const auto safeFrequency = juce::jlimit (20.0f,
                                             static_cast<float> (sampleRate * 0.45),
                                             frequencyHz);
    const auto safeQ = juce::jmax (0.1f, q);
    const auto a = std::pow (10.0f, gainDb / 40.0f);
    const auto omega = juce::MathConstants<float>::twoPi * safeFrequency / static_cast<float> (sampleRate);
    const auto sinOmega = std::sin (omega);
    const auto cosOmega = std::cos (omega);
    const auto alpha = sinOmega / (2.0f * safeQ);
    const auto b0 = 1.0f + alpha * a;
    const auto b1 = -2.0f * cosOmega;
    const auto b2 = 1.0f - alpha * a;
    const auto a0 = 1.0f + alpha / a;
    const auto a1 = -2.0f * cosOmega;
    const auto a2 = 1.0f - alpha / a;

    filter.b0 = b0 / a0;
    filter.b1 = b1 / a0;
    filter.b2 = b2 / a0;
    filter.a1 = a1 / a0;
    filter.a2 = a2 / a0;
}

// ハイシェルフ。ゲインがほぼ 0 なら素通し
void SimpleChoirEngine::setHighShelfFilter (VoicePitchState::CharacterBiquad& filter,
                                            float frequencyHz,
                                            float gainDb,
                                            float q,
                                            double sampleRate) noexcept
{
    if (sampleRate <= 1.0 || std::abs (gainDb) < 0.001f)
    {
        filter.setIdentity();
        return;
    }

    const auto safeFrequency = juce::jlimit (20.0f,
                                             static_cast<float> (sampleRate * 0.45),
                                             frequencyHz);
    const auto safeQ = juce::jmax (0.1f, q);
    const auto a = std::pow (10.0f, gainDb / 40.0f);
    const auto omega = juce::MathConstants<float>::twoPi * safeFrequency / static_cast<float> (sampleRate);
    const auto sinOmega = std::sin (omega);
    const auto cosOmega = std::cos (omega);
    const auto beta = std::sqrt (a) / safeQ;
    const auto twoSqrtAAlpha = beta * sinOmega;
    const auto aPlusOne = a + 1.0f;
    const auto aMinusOne = a - 1.0f;
    const auto b0 = a * (aPlusOne + aMinusOne * cosOmega + twoSqrtAAlpha);
    const auto b1 = -2.0f * a * (aMinusOne + aPlusOne * cosOmega);
    const auto b2 = a * (aPlusOne + aMinusOne * cosOmega - twoSqrtAAlpha);
    const auto a0 = aPlusOne - aMinusOne * cosOmega + twoSqrtAAlpha;
    const auto a1 = 2.0f * (aMinusOne - aPlusOne * cosOmega);
    const auto a2 = aPlusOne - aMinusOne * cosOmega - twoSqrtAAlpha;

    filter.b0 = b0 / a0;
    filter.b1 = b1 / a0;
    filter.b2 = b2 / a0;
    filter.a1 = a1 / a0;
    filter.a2 = a2 / a0;
}

// 高域通過
void SimpleChoirEngine::setHighPassFilter (VoicePitchState::CharacterBiquad& filter,
                                           float frequencyHz,
                                           float q,
                                           double sampleRate) noexcept
{
    if (sampleRate <= 1.0)
    {
        filter.setIdentity();
        return;
    }

    const auto safeFrequency = juce::jlimit (20.0f,
                                             static_cast<float> (sampleRate * 0.45),
                                             frequencyHz);
    const auto safeQ = juce::jmax (0.1f, q);
    const auto omega = juce::MathConstants<float>::twoPi * safeFrequency / static_cast<float> (sampleRate);
    const auto sinOmega = std::sin (omega);
    const auto cosOmega = std::cos (omega);
    const auto alpha = sinOmega / (2.0f * safeQ);
    const auto b0 = (1.0f + cosOmega) * 0.5f;
    const auto b1 = -(1.0f + cosOmega);
    const auto b2 = (1.0f + cosOmega) * 0.5f;
    const auto a0 = 1.0f + alpha;
    const auto a1 = -2.0f * cosOmega;
    const auto a2 = 1.0f - alpha;

    filter.b0 = b0 / a0;
    filter.b1 = b1 / a0;
    filter.b2 = b2 / a0;
    filter.a1 = a1 / a0;
    filter.a2 = a2 / a0;
}

// x / (1 + |x|) のソフトクリップを amount だけ混ぜる
float SimpleChoirEngine::applySoftSaturation (float sample, float drive, float amount) noexcept
{
    const auto safeAmount = juce::jlimit (0.0f, 1.0f, amount);
    const auto driven = sample * juce::jmax (1.0f, drive);
    const auto clipped = driven / (1.0f + std::abs (driven));
    return sample + (clipped - sample) * safeAmount;
}

// 窓方式のシフターの固定の窓の長さ (約 18 ms)。入力のピッチがないときに使う
int SimpleChoirEngine::getFixedPitchWindowSamples (double sampleRate) noexcept
{
    return juce::jlimit (inputSyncedMinWindowSamples,
                         inputSyncedMaxWindowSamples,
                         juce::roundToInt (juce::jmax (1.0, sampleRate) * fixedPitchWindowSeconds));
}

// 入力のピッチに合わせた窓の長さ。周期の 6 倍を 256〜4096 サンプルに収める
int SimpleChoirEngine::getInputSyncedPitchWindowSamples (float inputFrequencyHz, double sampleRate) noexcept
{
    if (inputFrequencyHz <= 0.0f || sampleRate <= 1.0)
        return getFixedPitchWindowSamples (sampleRate);

    const auto periodSamples = static_cast<float> (sampleRate) / inputFrequencyHz;
    return juce::jlimit (inputSyncedMinWindowSamples,
                         inputSyncedMaxWindowSamples,
                         juce::roundToInt (inputSyncedPitchWindowCycles * periodSamples));
}

// 窓の長さを 1 グレインで変えてよい幅に制限する。急に変わるとクリックになる
int SimpleChoirEngine::getLimitedPitchWindowSamples (int currentWindowSamples, int targetWindowSamples) noexcept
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
float SimpleChoirEngine::getWindowPitchSmoothingCoefficient (int samples, double sampleRate) noexcept
{
    if (samples <= 0 || sampleRate <= 1.0)
        return 1.0f;

    return 1.0f - std::exp (-static_cast<float> (samples)
                            / (windowPitchSmoothingSeconds * static_cast<float> (sampleRate)));
}

// 窓の長さを決めるピッチを更新する。入力のピッチがなければ前の値を保つ
float SimpleChoirEngine::updateWindowPitchHz (float correctionInputPitchHz, int samples) noexcept
{
    if (correctionInputPitchHz <= 0.0f)
        return windowPitchHz;

    windowPitchHz = smoothFrequencyLog (windowPitchHz,
                                        correctionInputPitchHz,
                                        getWindowPitchSmoothingCoefficient (samples, currentSampleRate));
    return windowPitchHz;
}

// 位相を 0 以上 1 未満に収める
float SimpleChoirEngine::wrapPhase (float phase) noexcept
{
    while (phase >= 1.0f)
        phase -= 1.0f;

    while (phase < 0.0f)
        phase += 1.0f;

    return phase;
}

// Hann 窓の値
float SimpleChoirEngine::windowGain (float phase) noexcept
{
    return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * phase);
}

// 窓の位相がこのサンプルで一周したか。位相は逆向きにも進む
bool SimpleChoirEngine::didPhaseWrap (float previous, float current, float phaseDelta) noexcept
{
    if (phaseDelta > 0.0f)
        return current < previous;

    if (phaseDelta < 0.0f)
        return current > previous;

    return false;
}

// 声部の状態を消す
void SimpleChoirEngine::resetVoice (VoicePitchState& voice) noexcept
{
    voice.sounding = false;
    voice.lastCharacterMode = -1;
    voice.phaseA = 0.0f;
    voice.phaseB = 0.5f;
    voice.currentPitchRatio = 1.0f;
    voice.targetPitchRatio = 1.0f;
    voice.envelopeGain = 0.0f;
    voice.targetEnvelopeGain = 0.0f;
    voice.leftGain = 0.0f;
    voice.rightGain = 0.0f;
    voice.monoGain = 0.0f;
    voice.characterFilter1.setIdentity();
    voice.characterFilter2.setIdentity();
    voice.characterFilter3.setIdentity();
    voice.characterFilter1.reset();
    voice.characterFilter2.reset();
    voice.characterFilter3.reset();
    voice.decimatorHoldValue = 0.0f;
    voice.decimatorHoldCounter = 0;
    voice.windowSamplesA = pitchWindowSamples;
    voice.windowSamplesB = pitchWindowSamples;
}

// 遅延線を delaySamples だけ前から読む。端数は線形補間する
float SimpleChoirEngine::readDelayLine (float delaySamples) const noexcept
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

// 窓方式のシフターで 1 サンプル作る
// 位相をずらした 2 つの窓で遅延線を読み、遅れを比に応じて動かして音程を変える
float SimpleChoirEngine::renderPitchShiftedSample (VoicePitchState& voice, float glideCoefficient, int targetWindowSamples) noexcept
{
    // 比を目標へ近づける
    if (glideCoefficient >= 1.0f)
        voice.currentPitchRatio = voice.targetPitchRatio;
    else
        voice.currentPitchRatio = smoothFrequencyLog (voice.currentPitchRatio,
                                                      voice.targetPitchRatio,
                                                      glideCoefficient);

    const auto ratio = juce::jlimit (minPitchRatio, maxPitchRatio, voice.currentPitchRatio);
    const auto safeTargetWindowSamples = juce::jlimit (inputSyncedMinWindowSamples,
                                                       inputSyncedMaxWindowSamples,
                                                       targetWindowSamples);
    const auto windowSamplesA = juce::jlimit (inputSyncedMinWindowSamples,
                                              inputSyncedMaxWindowSamples,
                                              voice.windowSamplesA);
    const auto windowSamplesB = juce::jlimit (inputSyncedMinWindowSamples,
                                              inputSyncedMaxWindowSamples,
                                              voice.windowSamplesB);
    const auto windowSamplesAFloat = static_cast<float> (windowSamplesA);
    const auto windowSamplesBFloat = static_cast<float> (windowSamplesB);
    const auto phaseDeltaA = (1.0f - ratio) / windowSamplesAFloat;
    const auto phaseDeltaB = (1.0f - ratio) / windowSamplesBFloat;

    // 2 つの窓の読み出しを Hann 窓の重みで混ぜる
    const auto baseDelay = static_cast<float> (minimumDelaySamples);
    const auto delayA = baseDelay + voice.phaseA * windowSamplesAFloat;
    const auto delayB = baseDelay + voice.phaseB * windowSamplesBFloat;
    const auto gainA = windowGain (voice.phaseA);
    const auto gainB = windowGain (voice.phaseB);
    const auto gainSum = gainA + gainB + 0.000001f;
    const auto shifted = (readDelayLine (delayA) * gainA + readDelayLine (delayB) * gainB) / gainSum;

    // 位相を進める。窓の長さを変えるのは位相が一周したときだけ
    const auto previousPhaseA = voice.phaseA;
    const auto previousPhaseB = voice.phaseB;
    voice.phaseA = wrapPhase (voice.phaseA + phaseDeltaA);
    voice.phaseB = wrapPhase (voice.phaseB + phaseDeltaB);

    if (didPhaseWrap (previousPhaseA, voice.phaseA, phaseDeltaA))
        voice.windowSamplesA = getLimitedPitchWindowSamples (windowSamplesA, safeTargetWindowSamples);
    else
        voice.windowSamplesA = windowSamplesA;

    if (didPhaseWrap (previousPhaseB, voice.phaseB, phaseDeltaB))
        voice.windowSamplesB = getLimitedPitchWindowSamples (windowSamplesB, safeTargetWindowSamples);
    else
        voice.windowSamplesB = windowSamplesB;

    return shifted;
}

} // namespace voxchord
