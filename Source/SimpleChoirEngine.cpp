#include "SimpleChoirEngine.h"

#include <cmath>
#include <limits>

// Lead Tune の設定の既定値。変えるのは試聴用の A/B ビルド (CMake の STOLON_LEAD_TUNE_VARIANT) だけ
// 通常のビルドはプラグインの動作になる。音のヒステリシスは 20 セントで、速いピッチは無効
#ifndef STOLON_LEAD_NOTE_HYSTERESIS_DEFAULT
 #define STOLON_LEAD_NOTE_HYSTERESIS_DEFAULT 20.0f
#endif
#ifndef STOLON_LEAD_FAST_PITCH_CENTRE_MS_DEFAULT
 #define STOLON_LEAD_FAST_PITCH_CENTRE_MS_DEFAULT 0.0f
#endif

namespace voxchord
{
// プロセス全体の設定。テスト用の道具が比較のために変え、プラグインは既定値のまま使う
namespace
{
    std::atomic<int> detectorGateModeSetting { static_cast<int> (DetectorGateMode::hysteresis) };
    std::atomic<int> detectorPeriodRuleSetting { static_cast<int> (DetectorPeriodRule::continuity) };
    std::atomic<int> detectorWhiteningSetting { static_cast<int> (DetectorWhitening::off) };
    std::atomic<bool> detectorHarmonicCorrectionSetting { true };
    std::atomic<float> leadNoteHysteresisSetting { STOLON_LEAD_NOTE_HYSTERESIS_DEFAULT };
    std::atomic<float> leadFastPitchCentreSetting { STOLON_LEAD_FAST_PITCH_CENTRE_MS_DEFAULT };
    std::atomic<const float*> pitchOverrideHz { nullptr };
    std::atomic<const signed char*> pitchOverrideVoiced { nullptr };
    std::atomic<int> pitchOverrideCount { 0 };
    std::atomic<int> pitchOverrideHopSamples { 0 };
    std::atomic<bool> detectorFrameLoggingSetting { false };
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

void setLeadFastPitchCentreMs (float ms) noexcept
{
    leadFastPitchCentreSetting.store (juce::jlimit (0.0f, 30.0f, ms), std::memory_order_relaxed);
}

float getLeadFastPitchCentreMs() noexcept
{
    return leadFastPitchCentreSetting.load (std::memory_order_relaxed);
}

void setDetectorFrameLogging (bool enabled) noexcept
{
    detectorFrameLoggingSetting.store (enabled, std::memory_order_relaxed);
}

bool getDetectorFrameLogging() noexcept
{
    return detectorFrameLoggingSetting.load (std::memory_order_relaxed);
}

// フレーム診断用の正解ピッチの表を登録する。書く順序は setPitchOverrideTrack と同じ
void setDipProbeTrack (const float* hz, int count, int hopSamples) noexcept
{
    dipProbeCount.store (hz != nullptr ? count : 0, std::memory_order_relaxed);
    dipProbeHopSamples.store (hopSamples, std::memory_order_relaxed);
    dipProbeHz.store (hz, std::memory_order_release);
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

namespace
{
    // 窓の位相がこのサンプルで一周したか。位相は逆向きにも進む
    bool didPhaseWrap (float previous, float current, float phaseDelta) noexcept
    {
        if (phaseDelta > 0.0f)
            return current < previous;

        if (phaseDelta < 0.0f)
            return current > previous;

        return false;
    }

} // namespace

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
    leadFastPitchCentreMs = getLeadFastPitchCentreMs();
    leadPitchRefiner.prepare (currentSampleRate);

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

    wetZeroCrossingTrackedSlot = -1;
    wetZeroCrossingLocalSampleIndex = 0.0;
    wetZeroCrossingLastCrossingSampleIndex = -1.0;
    wetZeroCrossingPreviousSample = 0.0f;
    wetZeroCrossingEstimatedHz = 0.0f;

    for (auto& voice : voiceStates)
        resetVoice (voice);

    resetVoice (leadVoiceState);
    leadNote = -1;
    leadPitchRefiner.reset();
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

    psolaVoicedState = false;
}

// 1 ブロック分の入力から、ハーモニー (wet) と音程を直したリード (tunedLead) を作る
void SimpleChoirEngine::render (const juce::AudioBuffer<float>& dryInput,
                                juce::AudioBuffer<float>& wetOutput,
                                juce::AudioBuffer<float>& tunedLeadOutput,
                                const MidiVoiceState::NoteSnapshot& activeNotes,
                                int voiceLimit,
                                float spread,
                                float tune,
                                float glide,
                                int characterMode,
                                float characterAmountRaw,
                                float characterAmountSmoothed,
                                bool leadTuneEnabled,
                                bool psolaEnabled) noexcept
{
    // 出力を消してから足し込む
    wetOutput.clear();
    tunedLeadOutput.clear();

    const auto samples = juce::jmin (dryInput.getNumSamples(),
                                     juce::jmin (wetOutput.getNumSamples(), tunedLeadOutput.getNumSamples()));
    const auto outputChannels = wetOutput.getNumChannels();
    const auto leadOutputChannels = tunedLeadOutput.getNumChannels();

    if (samples <= 0 || outputChannels <= 0 || leadOutputChannels <= 0 || delayBufferSize <= 0)
        return;

    // 引数を範囲に収める
    const auto safeVoiceLimit = juce::jlimit (1, MidiVoiceState::maxVoices, voiceLimit);
    const auto safeGlide = juce::jlimit (0.0f, 1.0f, glide);
    const auto safeCharacterMode = sanitizeCharacterMode (characterMode);
    const auto safeCharacterAmountRaw = juce::jlimit (0.0f, 1.0f, characterAmountRaw);
    const auto safeCharacterAmount = juce::jlimit (0.0f, 1.0f, characterAmountSmoothed);
    const auto activeCount = countActiveVoices (activeNotes, safeVoiceLimit);

    // 診断: 最も低い音の声部を代表として選ぶ
    int representativeSlot = -1;
    int representativeMidiNote = -1;

    for (int slot = 0; slot < safeVoiceLimit; ++slot)
    {
        const auto note = activeNotes[static_cast<size_t> (slot)];

        if (note < 0)
            continue;

        if (representativeMidiNote < 0 || note < representativeMidiNote)
        {
            representativeMidiNote = note;
            representativeSlot = slot;
        }
    }

    if (representativeSlot != wetZeroCrossingTrackedSlot)
    {
        wetZeroCrossingTrackedSlot = representativeSlot;
        wetZeroCrossingLocalSampleIndex = 0.0;
        wetZeroCrossingLastCrossingSampleIndex = -1.0;
        wetZeroCrossingPreviousSample = 0.0f;
        wetZeroCrossingEstimatedHz = 0.0f;
    }

    // 比が目標に追いつく速さ
    const auto glideCoefficient = getGlideCoefficient (safeGlide, currentSampleRate);
    const auto transitionRatioCoefficient = getNoteTransitionRatioCoefficient (currentSampleRate);
    const auto ratioSmoothingCoefficient = safeGlide <= 0.001f
                                               ? transitionRatioCoefficient
                                               : juce::jmin (transitionRatioCoefficient, glideCoefficient);
    // リードの比の速さは Tune で決める。Glide とは独立
    const auto leadRetuneCoefficient = getLeadRetuneCoefficient (tune, currentSampleRate);

    // テスト用の道具だけが使う: フレーム診断のための正解ピッチ。プラグインでは nullptr で、検出結果は変わらない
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

    // 入力のピッチを検出する
    pitchState = pitchDetector.processBlock (dryInput);

    // リプレイのハーネス用の正解ピッチで上書きする。プラグインでは nullptr
    if (const auto* overrideHz = pitchOverrideHz.load (std::memory_order_acquire))
    {
        const auto hop = pitchOverrideHopSamples.load (std::memory_order_relaxed);
        const auto index = hop > 0 ? renderedSamples / hop : std::int64_t { -1 };

        if (index >= 0 && index < pitchOverrideCount.load (std::memory_order_relaxed))
        {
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
    }

    renderedSamples += samples;

    // 診断の値
    pitchState.ratioSmoothingCoefficient = ratioSmoothingCoefficient;
    pitchState.characterModeRaw = characterMode;
    pitchState.characterModeSanitized = safeCharacterMode;
    pitchState.characterAmountRaw = safeCharacterAmountRaw;
    pitchState.characterAmountSmoothed = safeCharacterAmount;
    pitchState.characterDeltaRms = 0.0f;
    pitchState.characterDeltaPeak = 0.0f;
    pitchState.characterDeltaRatioDb = -100.0f;

    // 入力のピッチと、窓方式のシフターの窓の長さ
    const auto inputFrequencyHz = pitchState.correctionInputPitchHz;
    lastDetectedInputFrequencyHz = inputFrequencyHz;
    const auto windowFrequencyHz = updateWindowPitchHz (inputFrequencyHz, samples);
    const auto activePitchWindowSamples = useInputSyncedPitchWindowByDefault
                                              ? getInputSyncedPitchWindowSamples (windowFrequencyHz, currentSampleRate)
                                              : pitchWindowSamples;

    // Lead Tune の目標の音を決める。平滑化していない tunePitchHz を使う
    const auto leadCanTune = leadTuneEnabled && pitchState.voiced && pitchState.tunePitchHz > 0.0f;
    // 速いピッチはテスト用の設定で、プラグインでは無効。検出器のピッチの近くで測り直す
    auto leadPitchHz = leadCanTune ? pitchState.tunePitchHz : 0.0f;
    pitchState.leadPitchFast = false;

    if (leadFastPitchCentreMs > 0.0f)
    {
        leadPitchRefiner.push (dryInput);

        if (leadCanTune)
        {
            const auto fast = leadPitchRefiner.refine (leadPitchHz,
                                                       leadFastPitchCentreMs * 0.001f * static_cast<float> (currentSampleRate));
            if (fast > 0.0f)
            {
                leadPitchHz = fast;
                pitchState.leadPitchFast = true;
            }
        }
    }

    pitchState.leadPitchHz = leadPitchHz;
    // 音のヒステリシス。追跡器が idle に戻ると今の音を忘れ、次のフレーズは最も近い半音から始まる
    if (pitchState.trackState == 0)
        leadNote = -1;
    const auto leadTargetRatio = ! leadCanTune ? 1.0f
                               : leadNoteHysteresisCents > 0.0f
                                   ? getChromaticLeadPitchRatioWithHysteresis (leadPitchHz, leadNoteHysteresisCents, leadNote)
                                   : getChromaticLeadPitchRatio (leadPitchHz);
    pitchState.leadTargetHz = leadCanTune ? leadPitchHz * leadTargetRatio : 0.0f;

    // リードの声部の開始と停止
    if (leadTuneEnabled)
    {
        if (! leadVoiceState.wasActive)
        {
            leadVoiceState.phaseA = 0.0f;
            leadVoiceState.phaseB = 0.5f;
            leadVoiceState.windowSamplesA = activePitchWindowSamples;
            leadVoiceState.windowSamplesB = activePitchWindowSamples;
            leadVoiceState.currentPitchRatio = leadTargetRatio;
            leadVoiceState.envelopeGain = 0.0f;
        }

        leadVoiceState.wasActive = true;
        leadVoiceState.targetPitchRatio = leadTargetRatio;
        leadVoiceState.targetEnvelopeGain = leadCanTune ? 1.0f : 0.0f;
    }
    else
    {
        leadVoiceState.targetEnvelopeGain = 0.0f;

        if (! leadVoiceState.wasActive || leadVoiceState.envelopeGain <= voiceEnvelopeSilenceThreshold)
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
        const auto active = slot < safeVoiceLimit && activeNotes[static_cast<size_t> (slot)] >= 0;

        // 鍵が離れた声部は、エンベロープが消えるまで鳴らす
        if (! active)
        {
            voice.targetEnvelopeGain = 0.0f;

            if (voice.wasActive && voice.envelopeGain > voiceEnvelopeSilenceThreshold)
                renderSlots[static_cast<size_t> (renderCount++)] = slot;
            else
                resetVoice (voice);

            continue;
        }

        const auto midiNote = activeNotes[static_cast<size_t> (slot)];
        const auto rawTargetRatio = getPitchRatioForNote (midiNote, inputFrequencyHz)
                                        * getCharacterPitchRatio (slot, safeCharacterMode, safeCharacterAmount);
        const auto targetRatio = juce::jlimit (minPitchRatio, maxPitchRatio, rawTargetRatio);

        // PSOLA 用の比は広い範囲で制限し、0.25 未満の深い下げも届くようにする。rawTargetRatio は制限していないので、ここが唯一の制限
        psolaTargetRatios[static_cast<size_t> (slot)] = juce::jlimit (psolaMinPitchRatio,
                                                                      psolaMaxPitchRatio,
                                                                      rawTargetRatio);

        // 診断: 上の比には影響しない。範囲は使っているエンジンのもの
        const auto diagnosticTargetFrequency = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (midiNote));
        const auto diagnosticRawRatio = inputFrequencyHz > 0.0f ? diagnosticTargetFrequency / inputFrequencyHz : 1.0f;
        const auto activeMinRatio = psolaEnabled ? psolaMinPitchRatio : minPitchRatio;
        const auto activeMaxRatio = psolaEnabled ? psolaMaxPitchRatio : maxPitchRatio;

        if (diagnosticRawRatio < activeMinRatio || diagnosticRawRatio > activeMaxRatio)
            ++ratioClampHitCount;

        if (slot == representativeSlot)
        {
            pitchState.representativeVoiceMidiNote = midiNote;
            pitchState.representativePitchRatioRaw = diagnosticRawRatio;
            pitchState.representativePitchRatioClamped = psolaEnabled ? psolaTargetRatios[static_cast<size_t> (slot)]
                                                                      : targetRatio;
        }

        // 鳴り始めの声部は目標の比から始める
        const auto wasAlreadyActive = voice.wasActive;

        if (! wasAlreadyActive || voice.lastMidiNote != midiNote)
        {
            if (! wasAlreadyActive)
            {
                voice.phaseA = 0.0f;
                voice.phaseB = 0.5f;
                voice.windowSamplesA = activePitchWindowSamples;
                voice.windowSamplesB = activePitchWindowSamples;
                voice.currentPitchRatio = targetRatio;
                voice.envelopeGain = 0.0f;
                psolaCurrentRatios[static_cast<size_t> (slot)] = psolaTargetRatios[static_cast<size_t> (slot)];
            }

            voice.targetPitchRatio = targetRatio;
            voice.wasActive = true;
            voice.lastMidiNote = midiNote;
        }
        else
        {
            voice.targetPitchRatio = targetRatio;
        }

        // パン・ゲイン・Character
        const auto pan = getPanForVoice (activeIndex, activeCount, spread);
        const auto voiceGain = baseVoiceGain * getCharacterGain (slot, safeCharacterMode, safeCharacterAmount);

        voice.targetEnvelopeGain = 1.0f;
        voice.leftGain = voiceGain * (pan <= 0.0f ? 1.0f : 1.0f - pan);
        voice.rightGain = voiceGain * (pan >= 0.0f ? 1.0f : 1.0f + pan);
        voice.monoGain = voiceGain;
        voice.delayOffsetSamples = getCharacterDelayOffsetSamples (slot,
                                                                   safeCharacterMode,
                                                                   safeCharacterAmount,
                                                                   currentSampleRate);
        configureCharacterTone (voice,
                                slot,
                                safeCharacterMode,
                                safeCharacterAmount,
                                currentSampleRate,
                                characterLfoPhases[static_cast<size_t> (slot)]);
        renderSlots[static_cast<size_t> (renderCount++)] = slot;
        ++activeIndex;
    }

    // PSOLA で声部ごとに音程を変える。
    // Character の声部ごとの遅れは PSOLA には使わない。入力側で遅らせるとピッチマークと合わなくなるため
    auto* psolaMono = psolaScratch.getWritePointer (0);

    for (int sample = 0; sample < samples; ++sample)
        psolaMono[sample] = readMonoInput (dryInput, sample);

    // 比の追従の係数をブロック単位に直す
    const auto psolaBlockAlpha = ratioSmoothingCoefficient >= 1.0f
                                     ? 1.0f
                                     : 1.0f - std::pow (1.0f - ratioSmoothingCoefficient,
                                                        static_cast<float> (samples));

    // 有声と無声の切り替え。子音や息はシフターの遅れに合わせた dry のまま通す
    psolaVoicedState = pitchState.voiced;

    const auto psolaVoicedAmount = psolaVoicedState ? 1.0f : 0.0f;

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

    // 診断: 声部 0 の PSOLA の印の数
    {
        const auto& markStats = psolaVoiceShifters[0].getMarkStats();
        pitchState.psolaMarkCount = markStats.marks;
        pitchState.psolaMarkFallbackCount = markStats.fallbacks;
        pitchState.psolaMarkSlipCount = markStats.slips;
    }

    // サンプルごとにリードと各声部を混ぜて出力する
    std::array<const float*, MidiVoiceState::maxVoices> psolaVoiceOut {};

    for (int slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
        psolaVoiceOut[static_cast<size_t> (slot)] = psolaScratch.getReadPointer (slot + 1);

    auto* delay = delayBuffer.getWritePointer (0);
    auto* left = wetOutput.getWritePointer (0);
    auto* right = outputChannels > 1 ? wetOutput.getWritePointer (1) : nullptr;
    auto* leadLeft = tunedLeadOutput.getWritePointer (0);
    auto* leadRight = leadOutputChannels > 1 ? tunedLeadOutput.getWritePointer (1) : nullptr;
    auto characterDeltaSumSquares = 0.0f;
    auto characterDeltaPeak = 0.0f;
    int characterDeltaCount = 0;
    auto characterInputSumSquares = 0.0f;
    int characterInputCount = 0;

    for (int sample = 0; sample < samples; ++sample)
    {
        const auto drySample = readMonoInput (dryInput, sample);
        delay[writeIndex] = drySample;

        // リード。Lead Tune が無効でリリースも終わっていれば dry をそのまま渡す
        if (leadTuneEnabled || leadVoiceState.wasActive)
        {
            const auto leadEnvelopeCoefficient = leadVoiceState.targetEnvelopeGain > leadVoiceState.envelopeGain
                                                     ? getEnvelopeCoefficient (leadAttackSeconds, currentSampleRate)
                                                     : getEnvelopeCoefficient (leadReleaseSeconds, currentSampleRate);
            leadVoiceState.envelopeGain += (leadVoiceState.targetEnvelopeGain - leadVoiceState.envelopeGain)
                                         * leadEnvelopeCoefficient;

            // リードは常に窓方式のシフターを使う
            const auto leadShifted = renderPitchShiftedSample (leadVoiceState,
                                                               leadRetuneCoefficient,
                                                               0.0f,
                                                               activePitchWindowSamples);
            const auto leadMix = juce::jlimit (0.0f, 1.0f, leadVoiceState.envelopeGain);
            const auto leadSample = drySample + (leadShifted - drySample) * leadMix;

            leadLeft[sample] = leadSample;

            if (leadRight != nullptr)
                leadRight[sample] = leadSample;

            if (! leadTuneEnabled && leadVoiceState.envelopeGain <= voiceEnvelopeSilenceThreshold)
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
                                                 ? getEnvelopeCoefficient (voiceAttackSeconds, currentSampleRate)
                                                 : getEnvelopeCoefficient (voiceReleaseSeconds, currentSampleRate);
            voice.envelopeGain += (voice.targetEnvelopeGain - voice.envelopeGain) * envelopeCoefficient;

            const auto shifted = psolaEnabled
                                     ? psolaVoiceOut[static_cast<size_t> (renderSlots[static_cast<size_t> (index)])][sample]
                                     : renderPitchShiftedSample (voice,
                                                                 ratioSmoothingCoefficient,
                                                                 voice.delayOffsetSamples,
                                                                 activePitchWindowSamples);
            // 診断: Character をかける前後の差を集める
            characterInputSumSquares += shifted * shifted;
            ++characterInputCount;

            const auto charactered = applyCharacterTone (voice,
                                                         shifted,
                                                         renderSlots[static_cast<size_t> (index)],
                                                         safeCharacterMode,
                                                         safeCharacterAmount);
            const auto characterDelta = charactered - shifted;
            characterDeltaSumSquares += characterDelta * characterDelta;
            characterDeltaPeak = juce::jmax (characterDeltaPeak, std::abs (characterDelta));
            ++characterDeltaCount;

            if (renderSlots[static_cast<size_t> (index)] == representativeSlot)
                updateWetZeroCrossing (charactered);

            const auto enveloped = charactered * voice.envelopeGain;

            left[sample] += enveloped * (outputChannels > 1 ? voice.leftGain : voice.monoGain);

            if (right != nullptr)
                right[sample] += enveloped * voice.rightGain;
        }

        writeIndex = (writeIndex + 1) % delayBufferSize;
    }

    // 診断: 代表の声部のシフターの状態と、wet の出力から測った周波数
    pitchState.windowPitchHz = windowPitchHz;
    pitchState.ratioClampHitCount = ratioClampHitCount;

    if (representativeSlot >= 0)
    {
        const auto& representativeVoice = voiceStates[static_cast<size_t> (representativeSlot)];
        const auto representativeTargetHz = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (representativeMidiNote));

        pitchState.representativeGrainWindowSamples = representativeVoice.windowSamplesA;
        pitchState.outputPeriodToWindowRatio = (representativeTargetHz > 0.0f && representativeVoice.windowSamplesA > 0)
            ? (static_cast<float> (currentSampleRate) / representativeTargetHz) / static_cast<float> (representativeVoice.windowSamplesA)
            : 0.0f;
        pitchState.wetZeroCrossingHz = wetZeroCrossingEstimatedHz;
        pitchState.wetZeroCrossingCentsDeviation = (wetZeroCrossingEstimatedHz > 0.0f && representativeTargetHz > 0.0f)
            ? 1200.0f * std::log2 (wetZeroCrossingEstimatedHz / representativeTargetHz)
            : 0.0f;
    }
    else
    {
        pitchState.representativeVoiceMidiNote = -1;
        pitchState.representativeGrainWindowSamples = 0;
        pitchState.representativePitchRatioRaw = 0.0f;
        pitchState.representativePitchRatioClamped = 0.0f;
        pitchState.outputPeriodToWindowRatio = 0.0f;
        pitchState.wetZeroCrossingHz = 0.0f;
        pitchState.wetZeroCrossingCentsDeviation = 0.0f;
    }

    // 診断: Character の効き具合
    if (characterDeltaCount > 0)
    {
        pitchState.characterDeltaRms = std::sqrt (characterDeltaSumSquares / static_cast<float> (characterDeltaCount));
        pitchState.characterDeltaPeak = characterDeltaPeak;

        if (characterInputCount > 0)
        {
            const auto characterInputRms = std::sqrt (characterInputSumSquares / static_cast<float> (characterInputCount));
            const auto relativeDelta = pitchState.characterDeltaRms / juce::jmax (characterInputRms, 0.000001f);
            pitchState.characterDeltaRatioDb = juce::Decibels::gainToDecibels (relativeDelta, -100.0f);
        }
    }
}

// 声部数の上限までのうち、押鍵のある声部の数
int SimpleChoirEngine::countActiveVoices (const MidiVoiceState::NoteSnapshot& activeNotes, int voiceLimit) noexcept
{
    int count = 0;

    for (int slot = 0; slot < juce::jlimit (1, MidiVoiceState::maxVoices, voiceLimit); ++slot)
    {
        if (activeNotes[static_cast<size_t> (slot)] >= 0)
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

// 検出器の初期化。fft の YIN カーネルはここで確保する
void SimpleChoirEngine::SimplePitchDetector::prepare (double sampleRate)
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
void SimpleChoirEngine::SimplePitchDetector::reset() noexcept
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

void SimpleChoirEngine::SimplePitchDetector::setHarmonicCorrectionEnabled (bool shouldBeEnabled) noexcept
{
    harmonicCorrectionEnabled = shouldBeEnabled;
}

// 1 ブロック分の入力をリングバッファに入れ、hop ごとにフレームを分析する
PitchState SimpleChoirEngine::SimplePitchDetector::processBlock (const juce::AudioBuffer<float>& input) noexcept
{
    const auto samples = input.getNumSamples();

    if (samples <= 0)
        return state;

    for (int sample = 0; sample < samples; ++sample)
    {
        // 保持の時間は間引きで捨てるサンプルも含めてホストのサンプルで数える
        if (samplesSinceAccepted <= holdSamples)
            ++samplesSinceAccepted;

        auto mono = SimpleChoirEngine::readMonoInput (input, sample);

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
void SimpleChoirEngine::SimplePitchDetector::analyseFrame() noexcept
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
void SimpleChoirEngine::SimplePitchDetector::updatePeriodicState (bool validObservation, float confidence, bool rmsGated) noexcept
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
void SimpleChoirEngine::SimplePitchDetector::acceptObservation (float candidatePitchHz) noexcept
{
    // 追跡中は対数で平滑化する。idle や保持からの最初のフレームは古いピッチから滑らせず、新しい値から始める
    if (trackState == TrackState::tracking)
        state.correctionInputPitchHz = smoothFrequencyLog (state.correctionInputPitchHz, candidatePitchHz, correctionFastAttackAlpha);
    else
        state.correctionInputPitchHz = candidatePitchHz;

    // 別名と表示用のピッチ
    state.harmonyPitchHz = state.correctionInputPitchHz;
    state.displayStablePitchHz = smoothFrequencyLog (state.displayStablePitchHz, state.correctionInputPitchHz, smoothingAlpha);
    state.stablePitchHz = state.displayStablePitchHz;
    trackState = TrackState::tracking;
    samplesSinceAccepted = 0;
}

// 保持に移る。シフターのためにピッチは残し、連続性を判断する履歴は消す
void SimpleChoirEngine::SimplePitchDetector::enterHolding() noexcept
{
    trackState = TrackState::holding;
    clearContinuityHistory();
}

// 倍音補正の基準とカウンタを消す。連続性の規則のラグ (continuityLag) は残す
void SimpleChoirEngine::SimplePitchDetector::clearContinuityHistory() noexcept
{
    correctionReferenceHz = 0.0f;
    correctionCandidateMode = 0;
    correctionCandidateFrames = 0;
    highConfidenceRawFrames = 0;
    previousRawPitchHz = 0.0f;
    lastUnproposedRawHz = 0.0f;
}

// idle に戻り、確定ピッチと履歴をすべて消す
void SimpleChoirEngine::SimplePitchDetector::clearTracking() noexcept
{
    trackState = TrackState::idle;
    clearContinuityHistory();
    continuityLag = 0.0f;
    state.correctionInputPitchHz = 0.0f;
    state.harmonyPitchHz = 0.0f;
    state.displayStablePitchHz = 0.0f;
    state.stablePitchHz = 0.0f;
}

// ラグ tau の ±3% の範囲で最も小さい d'。範囲外なら -1
float SimpleChoirEngine::SimplePitchDetector::lowestDPrimeNear (float tau, int maxLag) const noexcept
{
    if (tau <= 0.0f)
        return -1.0f;

    const auto lo = juce::jmax (2, static_cast<int> (std::floor (tau * 0.97f)));
    const auto hi = juce::jmin (maxLag + 1, static_cast<int> (std::ceil (tau * 1.03f)));

    if (lo > hi)
        return -1.0f;

    auto lowest = cmndf[static_cast<size_t> (lo)];

    for (auto t = lo + 1; t <= hi; ++t)
        lowest = juce::jmin (lowest, cmndf[static_cast<size_t> (t)]);

    return lowest;
}

// YIN でフレームのピッチを求め、confidence と診断の d' を state に書く。周期が選べなければ 0
float SimpleChoirEngine::SimplePitchDetector::detectPitchYin() noexcept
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
    state.dPrimeAtHalf = lowestDPrimeNear (interpolatedTau * 0.5f, maxLag);
    state.dPrimeAtDouble = lowestDPrimeNear (interpolatedTau * 2.0f, maxLag);
    state.dPrimeAtTriple = lowestDPrimeNear (interpolatedTau * 3.0f, maxLag);
    state.dPrimeAtPrevious = state.correctionInputPitchHz > 0.0f
                                 ? lowestDPrimeNear (static_cast<float> (analysisRateHz) / state.correctionInputPitchHz, maxLag)
                                 : -1.0f;

    if (frameLoggingEnabled)
        recordFrameDiagnostics (minLag, maxLag, bestTau, interpolatedTau, current, thresholdTau < minLag);

    if (interpolatedTau <= 0.0f)
        return 0.0f;

    return static_cast<float> (analysisRateHz) / interpolatedTau;
}

// テスト用の道具だけが使うフレーム診断を記録する
// detectPitchYin() が計算した d' を読むだけで、検出器の判定は変えない
void SimpleChoirEngine::SimplePitchDetector::recordFrameDiagnostics (int minLag, int maxLag, int bestTau, float interpolatedTau,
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
                    record.dipWhitened[index] = lowestWhitenedNear (static_cast<float> (tau), maxLag);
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
            record.probe[index] = lowestDPrimeNear (oraclePeriod * multiples[index], maxLag);

            if (whitening != DetectorWhitening::off)
                record.whitenedProbe[index] = lowestWhitenedNear (oraclePeriod * multiples[index], maxLag);
        }
    }
}

// lowestDPrimeNear と同じ範囲で、白色化した d' の最小。範囲外なら -1
float SimpleChoirEngine::SimplePitchDetector::lowestWhitenedNear (float tau, int maxLag) const noexcept
{
    if (tau <= 0.0f)
        return -1.0f;

    const auto lo = juce::jmax (2, static_cast<int> (std::floor (tau * 0.97f)));
    const auto hi = juce::jmin (maxLag + 1, static_cast<int> (std::ceil (tau * 1.03f)));

    if (lo > hi)
        return -1.0f;

    auto lowest = whitenedDPrime[static_cast<size_t> (lo)];

    for (auto t = lo + 1; t <= hi; ++t)
        lowest = juce::jmin (lowest, whitenedDPrime[static_cast<size_t> (t)]);

    return lowest;
}

// 連続性の規則: 前のラグ L の近くの谷に留まるなら、そのラグを返す。留まらないなら currentTau を返す
int SimpleChoirEngine::SimplePitchDetector::chooseContinuityTau (int currentTau, float deepestValue,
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
float SimpleChoirEngine::SimplePitchDetector::correctHarmonicPitch (float rawPitchHz) noexcept
{
    if (rawPitchHz < minFrequencyHz || rawPitchHz > maxFrequencyHz)
    {
        state.harmonicCorrectionMode = 0;
        return 0.0f;
    }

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
float SimpleChoirEngine::SimplePitchDetector::computeRmsDb (const std::array<float, frameLength>& frame) noexcept
{
    auto sum = 0.0f;

    for (const auto sample : frame)
        sum += sample * sample;

    const auto rms = std::sqrt (sum / static_cast<float> (frameLength));
    return juce::Decibels::gainToDecibels (rms, -100.0f);
}

// 3 点を通る放物線の頂点の位置。中央からのずれで、±0.5 に収める
float SimpleChoirEngine::SimplePitchDetector::getParabolicOffset (float previous, float current, float next) noexcept
{
    const auto denominator = previous - 2.0f * current + next;

    if (std::abs (denominator) < 0.000001f)
        return 0.0f;

    return juce::jlimit (-0.5f, 0.5f, 0.5f * (previous - next) / denominator);
}

// 2 つの周波数の差 (セント、絶対値)。どちらかが 0 以下なら無限大
float SimpleChoirEngine::SimplePitchDetector::centsBetween (float a, float b) noexcept
{
    if (a <= 0.0f || b <= 0.0f)
        return std::numeric_limits<float>::infinity();

    return 1200.0f * std::abs (std::log2 (a / b));
}

// 周波数を対数で target へ alpha だけ近づける。片方が 0 以下ならもう片方を返す
float SimpleChoirEngine::SimplePitchDetector::smoothFrequencyLog (float previous, float target, float alpha) noexcept
{
    if (previous <= 0.0f)
        return target;

    if (target <= 0.0f)
        return previous;

    const auto previousLog = std::log2 (previous);
    const auto targetLog = std::log2 (target);
    return std::exp2 (previousLog + juce::jlimit (0.0f, 1.0f, alpha) * (targetLog - previousLog));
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

// 比を tune の分だけ 1 から目標へ動かす
float SimpleChoirEngine::applyTuneToRatio (float pitchRatio, float tune) noexcept
{
    const auto safeTune = juce::jlimit (0.0f, 1.0f, tune);
    return juce::jlimit (minPitchRatio, maxPitchRatio, 1.0f + (pitchRatio - 1.0f) * safeTune);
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
    const auto baseAmount = mode == 0 ? 0.0f : (mode == 4 ? 1.0f : 0.55f);
    const auto effectiveAmount = baseAmount * amount;
    return juce::jmax (0.0f,
                       1.0f + gainOffsetsBySlot[static_cast<size_t> (juce::jlimit (0, MidiVoiceState::maxVoices - 1, slot))]
                                  * effectiveAmount);
}

// Character: 声部ごとの遅れ (サンプル)。Digital と Vowel だけ。PSOLA の声部には使わない
float SimpleChoirEngine::getCharacterDelayOffsetSamples (int slot,
                                                         int characterMode,
                                                         float characterAmount,
                                                         double sampleRate) noexcept
{
    static constexpr std::array<float, MidiVoiceState::maxVoices> delayMsBySlot {{
        0.0f, 1.6f, 3.2f, 4.8f, 2.4f, 4.0f, 5.6f, 7.2f
    }};

    const auto mode = sanitizeCharacterMode (characterMode);
    const auto amount = juce::jlimit (0.0f, 1.0f, characterAmount);
    const auto baseAmount = mode == 4 ? 1.0f : (mode == 3 ? 0.55f : 0.0f);
    const auto delayMs = delayMsBySlot[static_cast<size_t> (juce::jlimit (0, MidiVoiceState::maxVoices - 1, slot))]
                       * baseAmount
                       * amount;

    return delayMs * 0.001f * static_cast<float> (juce::jmax (1.0, sampleRate));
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
                                             int slot,
                                             int characterMode,
                                             float characterAmount) noexcept
{
    juce::ignoreUnused (slot);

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

    if (current <= 0)
        return target;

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

// 周波数を対数で target へ alpha だけ近づける。片方が 0 以下ならもう片方を返す
float SimpleChoirEngine::smoothFrequencyLog (float previous, float target, float alpha) noexcept
{
    if (previous <= 0.0f)
        return target;

    if (target <= 0.0f)
        return previous;

    const auto previousLog = std::log2 (previous);
    const auto targetLog = std::log2 (target);
    return std::exp2 (previousLog + juce::jlimit (0.0f, 1.0f, alpha) * (targetLog - previousLog));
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

// 診断: 代表の声部の wet の出力から、負から正へのゼロ交差の間隔で周波数を測る
// 正確なのは自己診断の正弦波だけで、実際の声では値がばらつく
void SimpleChoirEngine::updateWetZeroCrossing (float sampleValue) noexcept
{
    const auto previous = wetZeroCrossingPreviousSample;
    wetZeroCrossingPreviousSample = sampleValue;

    if (previous < 0.0f && sampleValue >= 0.0f)
    {
        const auto denominator = sampleValue - previous;
        const auto fraction = std::abs (denominator) > 0.0000001f ? (-previous) / denominator : 0.0f;
        const auto crossingIndex = wetZeroCrossingLocalSampleIndex + static_cast<double> (fraction);

        if (wetZeroCrossingLastCrossingSampleIndex >= 0.0)
        {
            const auto periodSamples = crossingIndex - wetZeroCrossingLastCrossingSampleIndex;

            if (periodSamples > 0.0)
            {
                const auto instantaneousHz = static_cast<float> (currentSampleRate / periodSamples);
                wetZeroCrossingEstimatedHz = wetZeroCrossingEstimatedHz <= 0.0f
                                                 ? instantaneousHz
                                                 : smoothFrequencyLog (wetZeroCrossingEstimatedHz, instantaneousHz, 0.35f);
            }
        }

        wetZeroCrossingLastCrossingSampleIndex = crossingIndex;
    }

    wetZeroCrossingLocalSampleIndex += 1.0;
}

// 入力の 1 サンプルをモノにする。ステレオなら L と R の平均
float SimpleChoirEngine::readMonoInput (const juce::AudioBuffer<float>& input, int sample) noexcept
{
    const auto channels = input.getNumChannels();

    if (channels <= 0)
        return 0.0f;

    if (channels == 1)
        return input.getSample (0, sample);

    return (input.getSample (0, sample) + input.getSample (1, sample)) * 0.5f;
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

// 声部の状態を消す
void SimpleChoirEngine::resetVoice (VoicePitchState& voice) noexcept
{
    voice.lastMidiNote = -1;
    voice.wasActive = false;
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
    voice.delayOffsetSamples = 0.0f;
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
float SimpleChoirEngine::renderPitchShiftedSample (VoicePitchState& voice,
                                                   float glideCoefficient,
                                                   float delayOffsetSamples,
                                                   int targetWindowSamples) noexcept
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
    const auto baseDelay = static_cast<float> (minimumDelaySamples) + juce::jmax (0.0f, delayOffsetSamples);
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

// 以下は LeadPitchRefiner。Lead Tune の速いピッチ (テスト用の設定) のために、リードのピッチを測り直す

void SimpleChoirEngine::LeadPitchRefiner::prepare (double sampleRate) noexcept
{
    sampleRateHz = juce::jmax (1.0, sampleRate);
    highpassCoefficient = static_cast<float> (std::exp (-2.0 * juce::MathConstants<double>::pi * highpassHz / sampleRateHz));
    reset();
}

void SimpleChoirEngine::LeadPitchRefiner::reset() noexcept
{
    ring.fill (0.0f);
    writePosition = 0;
    highpassPreviousInput = 0.0f;
    highpassPreviousOutput = 0.0f;
}

// 入力を高域通過フィルタに通してリングバッファに入れる
void SimpleChoirEngine::LeadPitchRefiner::push (const juce::AudioBuffer<float>& input) noexcept
{
    for (int sample = 0; sample < input.getNumSamples(); ++sample)
    {
        // 1 次の高域通過で直流と低い雑音を落とす。オクターブ誤りは探す範囲を狭くして防いでいる
        const auto x = SimpleChoirEngine::readMonoInput (input, sample);
        const auto y = x - highpassPreviousInput + highpassCoefficient * highpassPreviousOutput;
        highpassPreviousInput = x;
        highpassPreviousOutput = y;
        ring[static_cast<size_t> (writePosition)] = y;
        writePosition = (writePosition + 1) & (bufferSize - 1);
    }
}

// referenceHz の ±searchCents の範囲で周期を測り直す。測れなければ 0
float SimpleChoirEngine::LeadPitchRefiner::refine (float referenceHz, float centreSamples) noexcept
{
    if (referenceHz <= 0.0f)
        return 0.0f;

    // 探すラグの範囲と窓の長さ。窓は 1 周期か minWindowSeconds の長いほう
    const auto period = static_cast<float> (sampleRateHz) / referenceHz;
    const auto rangeFactor = std::exp2 (searchCents / 1200.0f);
    const auto minLag = juce::jmax (2, static_cast<int> (std::floor (period / rangeFactor)));
    const auto maxLag = static_cast<int> (std::ceil (period * rangeFactor));
    const auto window = juce::jmax (juce::roundToInt (period),
                                    juce::roundToInt (minWindowSeconds * static_cast<float> (sampleRateHz)));
    const auto total = window + maxLag;

    if (total + juce::roundToInt (centreSamples) >= bufferSize)
        return 0.0f;

    // 区間を取り出す。中心は最新のサンプルから区間の半分より前に置き、まだ来ていないサンプルを使わない
    const auto centre = juce::jmax (centreSamples, 0.5f * static_cast<float> (total));
    const auto startAgo = juce::roundToInt (centre + 0.5f * static_cast<float> (total));
    const auto start = (writePosition - startAgo) & (bufferSize - 1);

    for (int i = 0; i < total; ++i)
        segment[static_cast<size_t> (i)] = ring[static_cast<size_t> ((start + i) & (bufferSize - 1))];

    // 固定した窓 x[0 .. window) のエネルギー
    const auto* x = segment.data();
    auto energyFixed = 0.0f;

    for (int j = 0; j < window; ++j)
        energyFixed += x[j] * x[j];

    // ずらした窓 x[lag .. lag + window) のエネルギー。ラグを進めるたびに差分で更新する
    auto energyShifted = 0.0f;

    for (auto j = minLag; j < minLag + window; ++j)
        energyShifted += x[j] * x[j];

    // 正規化した差 nd(lag) = sum (x[j] - x[j+lag])^2 / sum (x[j]^2 + x[j+lag]^2)。0〜2 で、最も小さいラグを探す
    int bestLag = -1;
    auto bestValue = 3.0f, beforeBest = 3.0f, afterBest = 3.0f, previousValue = 3.0f;

    for (auto lag = minLag; lag <= maxLag; ++lag)
    {
        if (lag > minLag)
            energyShifted += x[lag + window - 1] * x[lag + window - 1] - x[lag - 1] * x[lag - 1];

        auto cross = 0.0f;

        for (int j = 0; j < window; ++j)
            cross += x[j] * x[j + lag];

        const auto energy = energyFixed + energyShifted;
        const auto value = energy > 1.0e-9f ? 1.0f - 2.0f * cross / energy : 3.0f;

        if (lag == bestLag + 1)
            afterBest = value;

        if (value < bestValue)
        {
            bestValue = value;
            bestLag = lag;
            beforeBest = previousValue;
        }

        previousValue = value;
    }

    // 最小が範囲の端なら本当の周期は範囲の外にある。浅すぎるときと同じく 0 を返し、呼び出し側は検出器のピッチを使う
    if (bestLag <= minLag || bestLag >= maxLag || bestValue > maxNormalisedDifference)
        return 0.0f;

    // 放物線補間でラグを細かく求める
    const auto denominator = beforeBest - 2.0f * bestValue + afterBest;
    const auto offset = denominator > 1.0e-9f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (beforeBest - afterBest) / denominator) : 0.0f;
    return static_cast<float> (sampleRateHz) / (static_cast<float> (bestLag) + offset);
}

} // namespace voxchord
