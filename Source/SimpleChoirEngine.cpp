#include "SimpleChoirEngine.h"

#include <cmath>
#include <limits>

// Build-time defaults of the Lead Tune settings. Only the A/B builds for listening (CMake
// STOLON_LEAD_TUNE_VARIANT) set them; a normal build keeps the plugin behaviour: note
// hysteresis 20 cents (since 0.7.3), fast pitch off.
#ifndef STOLON_LEAD_NOTE_HYSTERESIS_DEFAULT
 #define STOLON_LEAD_NOTE_HYSTERESIS_DEFAULT 20.0f
#endif
#ifndef STOLON_LEAD_FAST_PITCH_CENTRE_MS_DEFAULT
 #define STOLON_LEAD_FAST_PITCH_CENTRE_MS_DEFAULT 0.0f
#endif

namespace voxchord
{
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
    bool didPhaseWrap (float previous, float current, float phaseDelta) noexcept
    {
        if (phaseDelta > 0.0f)
            return current < previous;

        if (phaseDelta < 0.0f)
            return current > previous;

        return false;
    }

} // namespace

void SimpleChoirEngine::prepare (double sampleRate, int maxBlockSize)
{
    currentSampleRate = juce::jmax (1.0, sampleRate);
    pitchWindowSamples = getFixedPitchWindowSamples (currentSampleRate);
    minimumDelaySamples = juce::jlimit (32, 1024, juce::roundToInt (currentSampleRate * 0.004));
    delayBufferSize = juce::jmax (minimumDelaySamples + inputSyncedMaxWindowSamples * 2 + maxBlockSize + 8,
                                  juce::roundToInt (currentSampleRate * 0.25));

    delayBuffer.setSize (1, delayBufferSize, false, false, true);
    pitchDetector.prepare (currentSampleRate);
    leadNoteHysteresisCents = getLeadNoteHysteresisCents();
    leadFastPitchCentreMs = getLeadFastPitchCentreMs();
    leadPitchRefiner.prepare (currentSampleRate);

    // D3 A/B experiment: PSOLA bank for the harmony voices (see
    // directions/0708_4.md); the lead uses the window shifter (0708_9.md).
    psolaScratch.setSize (MidiVoiceState::maxVoices + 1, juce::jmax (1, maxBlockSize), false, false, true);

    for (auto& shifter : psolaVoiceShifters)
        shifter.prepare (currentSampleRate, psolaMinF0Hz, psolaMinPitchRatio,
                         psolaGrainCapPeriods, psolaRightHalfFactor);

    reset();
}

void SimpleChoirEngine::reset() noexcept
{
    delayBuffer.clear();
    writeIndex = 0;
    pitchDetector.reset();
    lastDetectedInputFrequencyHz = 0.0f;
    windowPitchHz = 0.0f;
    renderedSamples = 0;
    pitchState = {};

    ratioClampHitCounter.store (0, std::memory_order_relaxed);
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
    wetOutput.clear();
    tunedLeadOutput.clear();

    const auto samples = juce::jmin (dryInput.getNumSamples(),
                                     juce::jmin (wetOutput.getNumSamples(), tunedLeadOutput.getNumSamples()));
    const auto outputChannels = wetOutput.getNumChannels();
    const auto leadOutputChannels = tunedLeadOutput.getNumChannels();

    if (samples <= 0 || outputChannels <= 0 || leadOutputChannels <= 0 || delayBufferSize <= 0)
        return;


    const auto safeVoiceLimit = juce::jlimit (1, MidiVoiceState::maxVoices, voiceLimit);
    const auto safeGlide = juce::jlimit (0.0f, 1.0f, glide);
    const auto safeCharacterMode = sanitizeCharacterMode (characterMode);
    const auto safeCharacterAmountRaw = juce::jlimit (0.0f, 1.0f, characterAmountRaw);
    const auto safeCharacterAmount = juce::jlimit (0.0f, 1.0f, characterAmountSmoothed);
    const auto activeCount = countActiveVoices (activeNotes, safeVoiceLimit);

    // D1 low-pitch diagnostics: track the lowest-target active voice (see directions/0703_1.md, item 2/3).
    auto representativeSlot = -1;
    auto representativeMidiNote = -1;

    for (auto slot = 0; slot < safeVoiceLimit; ++slot)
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

    const auto glideCoefficient = getGlideCoefficient (safeGlide, currentSampleRate);
    const auto transitionRatioCoefficient = getNoteTransitionRatioCoefficient (currentSampleRate);
    const auto ratioSmoothingCoefficient = safeGlide <= 0.001f
                                               ? transitionRatioCoefficient
                                               : juce::jmin (transitionRatioCoefficient, glideCoefficient);
    // Retune Speed: the tuned lead's ratio snap time is driven by `tune`
    // (independent of Glide), so hard-tune is snappy and low `tune` is gentle
    // (directions/0708_9.md item 3).
    const auto leadRetuneCoefficient = getLeadRetuneCoefficient (tune, currentSampleRate);

    // Test tools only (setDipProbeTrack): the oracle pitch for the frame diagnostics'
    // probes. Off (nullptr) in the plugin; it never changes the detector's output.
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

    pitchState = pitchDetector.processBlock (dryInput);

    // Replay harness oracle pitch (setPitchOverrideTrack); off (nullptr) in the plugin.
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
                // The Lead Tune reads tunePitchHz; the oracle drives it too (2026-12-06 Lead Tune
                // diagnosis). Lead Tune is off in every earlier oracle run, so they are unchanged.
                pitchState.tunePitchHz = overrideHz[i];
            }

            if (const auto* overrideVoiced = pitchOverrideVoiced.load (std::memory_order_relaxed))
                if (overrideVoiced[i] >= 0)
                    pitchState.voiced = overrideVoiced[i] > 0;
        }
    }

    renderedSamples += samples;
    pitchState.ratioSmoothingCoefficient = ratioSmoothingCoefficient;
    pitchState.characterModeRaw = characterMode;
    pitchState.characterModeSanitized = safeCharacterMode;
    pitchState.characterAmountRaw = safeCharacterAmountRaw;
    pitchState.characterAmountSmoothed = safeCharacterAmount;
    pitchState.characterDeltaRms = 0.0f;
    pitchState.characterDeltaPeak = 0.0f;
    pitchState.characterDeltaRatioDb = -100.0f;
    const auto inputFrequencyHz = pitchState.correctionInputPitchHz;
    lastDetectedInputFrequencyHz = inputFrequencyHz;
    const auto windowFrequencyHz = updateWindowPitchHz (inputFrequencyHz, samples);
    const auto activePitchWindowSamples = useInputSyncedPitchWindowByDefault
                                              ? getInputSyncedPitchWindowSamples (windowFrequencyHz, currentSampleRate)
                                              : pitchWindowSamples;
    // Lead Tune uses the un-smoothed tune pitch path (directions/0708_9.md).
    const auto leadCanTune = leadTuneEnabled && pitchState.voiced && pitchState.tunePitchHz > 0.0f;
    // Fast pitch (a test setting, off in the plugin): re-measure near the detector's pitch.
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
    // Note hysteresis (20 cents in the plugin since 0.7.3): the note is forgotten when the
    // tracker returns to idle, so a new phrase starts at its nearest semitone.
    if (pitchState.trackState == 0)
        leadNote = -1;
    const auto leadTargetRatio = ! leadCanTune ? 1.0f
                               : leadNoteHysteresisCents > 0.0f
                                   ? getChromaticLeadPitchRatioWithHysteresis (leadPitchHz, leadNoteHysteresisCents, leadNote)
                                   : getChromaticLeadPitchRatio (leadPitchHz);
    pitchState.leadTargetHz = leadCanTune ? leadPitchHz * leadTargetRatio : 0.0f;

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

    // Advance the per-slot Character "Vowel" formant LFOs once per block
    // (free-running so re-triggered notes keep drifting; directions/0708_6.md).
    {
        static constexpr std::array<float, MidiVoiceState::maxVoices> lfoRatesHz {{
            0.11f, 0.17f, 0.08f, 0.22f, 0.13f, 0.19f, 0.10f, 0.15f
        }};

        for (auto slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
        {
            auto& phase = characterLfoPhases[static_cast<size_t> (slot)];
            phase += juce::MathConstants<float>::twoPi * lfoRatesHz[static_cast<size_t> (slot)]
                   * static_cast<float> (samples) / static_cast<float> (currentSampleRate);

            if (phase > juce::MathConstants<float>::twoPi)
                phase -= juce::MathConstants<float>::twoPi;
        }
    }

    std::array<int, MidiVoiceState::maxVoices> renderSlots {};
    auto activeIndex = 0;
    auto renderCount = 0;

    for (auto slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
    {
        auto& voice = voiceStates[static_cast<size_t> (slot)];
        const auto active = slot < safeVoiceLimit && activeNotes[static_cast<size_t> (slot)] >= 0;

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

        // D3 A/B: the PSOLA path gets the wider clamp so deep downshifts (the
        // D1 low-MIDI failure at ratio < 0.25) actually reach pitch
        // (directions/0708_4.md). rawTargetRatio is unclamped since 0.6.11
        // (directions/2026-11-30-pitch-ratio-clamp.md), so this is the only clamp.
        psolaTargetRatios[static_cast<size_t> (slot)] = juce::jlimit (psolaMinPitchRatio,
                                                                      psolaMaxPitchRatio,
                                                                      rawTargetRatio);

        // D1 low-pitch diagnostics only: does not feed back into the ratios above.
        // They follow the active engine's range and the ratio it actually uses.
        const auto diagnosticTargetFrequency = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (midiNote));
        const auto diagnosticRawRatio = inputFrequencyHz > 0.0f ? diagnosticTargetFrequency / inputFrequencyHz : 1.0f;
        const auto activeMinRatio = psolaEnabled ? psolaMinPitchRatio : minPitchRatio;
        const auto activeMaxRatio = psolaEnabled ? psolaMaxPitchRatio : maxPitchRatio;

        if (diagnosticRawRatio < activeMinRatio || diagnosticRawRatio > activeMaxRatio)
            ratioClampHitCounter.fetch_add (1, std::memory_order_relaxed);

        if (slot == representativeSlot)
        {
            pitchState.representativeVoiceMidiNote = midiNote;
            pitchState.representativePitchRatioRaw = diagnosticRawRatio;
            pitchState.representativePitchRatioClamped = psolaEnabled ? psolaTargetRatios[static_cast<size_t> (slot)]
                                                                      : targetRatio;
        }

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

    // D3 A/B experiment: run the PSOLA bank every block regardless of mode so
    // A/B switching is instant and warm (CPU cost ~0.7% total); only the
    // per-sample source selection below depends on psolaEnabled
    // (directions/0708_4.md). Note the Character per-slot delay offsets are
    // not applied on the PSOLA path (input-side delays would fight the pitch
    // marks); Character pitch offsets, gains and tone filters apply as usual.
    auto* psolaMono = psolaScratch.getWritePointer (0);

    for (auto sample = 0; sample < samples; ++sample)
        psolaMono[sample] = readMonoInput (dryInput, sample);

    const auto psolaBlockAlpha = ratioSmoothingCoefficient >= 1.0f
                                     ? 1.0f
                                     : 1.0f - std::pow (1.0f - ratioSmoothingCoefficient,
                                                        static_cast<float> (samples));

    // Voiced/unvoiced split (directions/0708_8.md): consonants and breath pass
    // through the shifters as latency-matched dry audio. The detector's periodic
    // state decides it (directions/2026-11-29-tracker-two-axes.md).
    psolaVoicedState = pitchState.voiced;

    const auto psolaVoicedAmount = psolaVoicedState ? 1.0f : 0.0f;

    for (auto slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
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

        if (inputFrequencyHz > 0.0f)
        {
            const auto targetHz = psolaCurrentRatios[slotIndex] * inputFrequencyHz;
            setHighPassFilter (psolaHighpassFilters[slotIndex],
                               juce::jlimit (30.0f, 1000.0f, 0.6f * targetHz),
                               0.707f,
                               currentSampleRate);
        }

        auto& highpass = psolaHighpassFilters[slotIndex];

        for (auto sample = 0; sample < samples; ++sample)
            voiceOut[sample] = highpass.process (voiceOut[sample]);
    }

    {
        const auto& markStats = psolaVoiceShifters[0].getMarkStats();
        pitchState.psolaMarkCount = markStats.marks;
        pitchState.psolaMarkFallbackCount = markStats.fallbacks;
        pitchState.psolaMarkSlipCount = markStats.slips;
    }

    std::array<const float*, MidiVoiceState::maxVoices> psolaVoiceOut {};

    for (auto slot = 0; slot < MidiVoiceState::maxVoices; ++slot)
        psolaVoiceOut[static_cast<size_t> (slot)] = psolaScratch.getReadPointer (slot + 1);

    auto* delay = delayBuffer.getWritePointer (0);
    auto* left = wetOutput.getWritePointer (0);
    auto* right = outputChannels > 1 ? wetOutput.getWritePointer (1) : nullptr;
    auto* leadLeft = tunedLeadOutput.getWritePointer (0);
    auto* leadRight = leadOutputChannels > 1 ? tunedLeadOutput.getWritePointer (1) : nullptr;
    auto characterDeltaSumSquares = 0.0f;
    auto characterDeltaPeak = 0.0f;
    auto characterDeltaCount = 0;
    auto characterInputSumSquares = 0.0f;
    auto characterInputCount = 0;

    for (auto sample = 0; sample < samples; ++sample)
    {
        const auto drySample = readMonoInput (dryInput, sample);
        delay[writeIndex] = drySample;

        if (leadTuneEnabled || leadVoiceState.wasActive)
        {
            const auto leadEnvelopeCoefficient = leadVoiceState.targetEnvelopeGain > leadVoiceState.envelopeGain
                                                     ? getEnvelopeCoefficient (leadAttackSeconds, currentSampleRate)
                                                     : getEnvelopeCoefficient (leadReleaseSeconds, currentSampleRate);
            leadVoiceState.envelopeGain += (leadVoiceState.targetEnvelopeGain - leadVoiceState.envelopeGain)
                                         * leadEnvelopeCoefficient;

            // The tuned lead always uses the window shifter (both engine modes),
            // with the Retune-controlled ratio snap (directions/0708_9.md).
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

        for (auto index = 0; index < renderCount; ++index)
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

    // D1 low-pitch diagnostics: publish shifter internal state and wet-output
    // frequency estimate for the representative (lowest-target) active voice
    // (see directions/0703_1.md, item 2/3).
    pitchState.windowPitchHz = windowPitchHz;
    pitchState.ratioClampHitCount = ratioClampHitCounter.load (std::memory_order_relaxed);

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

int SimpleChoirEngine::countActiveVoices (const MidiVoiceState::NoteSnapshot& activeNotes, int voiceLimit) noexcept
{
    auto count = 0;

    for (auto slot = 0; slot < juce::jlimit (1, MidiVoiceState::maxVoices, voiceLimit); ++slot)
    {
        if (activeNotes[static_cast<size_t> (slot)] >= 0)
            ++count;
    }

    return count;
}

float SimpleChoirEngine::getPanForVoice (int activeIndex, int activeCount, float spread) noexcept
{
    const auto safeSpread = juce::jlimit (0.0f, 1.0f, spread);

    if (activeCount <= 1)
        return 0.0f;

    const auto normalized = static_cast<float> (activeIndex) / static_cast<float> (activeCount - 1);
    return (normalized * 2.0f - 1.0f) * safeSpread;
}

void SimpleChoirEngine::SimplePitchDetector::prepare (double sampleRate)
{
    sampleRateHz = juce::jmax (1.0, sampleRate);
    holdSamples = juce::jmax (1, juce::roundToInt (sampleRateHz * holdTimeMs * 0.001));

    decimationFactor = 1;
    while (sampleRateHz / decimationFactor >= maxAnalysisRateHz)
        decimationFactor *= 2;
    analysisRateHz = sampleRateHz / decimationFactor;

    // RBJ cookbook biquads, one per Butterworth Q.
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

PitchState SimpleChoirEngine::SimplePitchDetector::processBlock (const juce::AudioBuffer<float>& input) noexcept
{
    const auto samples = input.getNumSamples();

    if (samples <= 0)
        return state;

    for (auto sample = 0; sample < samples; ++sample)
    {
        // The hold counts host samples, including the ones decimation drops.
        if (samplesSinceAccepted <= holdSamples)
            ++samplesSinceAccepted;

        auto mono = SimpleChoirEngine::readMonoInput (input, sample);

        if (decimationFactor > 1)
        {
            for (auto& biquad : antiAliasLowpass)
                mono = biquad.process (mono);

            if (++decimationPhase < decimationFactor)
                continue;

            decimationPhase = 0;
        }

        auto filtered = mono;

        for (auto& biquad : detectorHighpass)
            filtered = biquad.process (filtered);

        rawRingBuffer[static_cast<size_t> (writeIndex)] = mono;
        ringBuffer[static_cast<size_t> (writeIndex)] = filtered;
        writeIndex = (writeIndex + 1) % frameLength;

        // Hop and frame count analysis-rate samples.
        if (--samplesUntilAnalysis <= 0)
        {
            analyseFrame();
            samplesUntilAnalysis += hopSize;
        }
    }

    // 100 ms without a valid observation ends the run: forget the pitch and all history.
    if (samplesSinceAccepted > holdSamples && trackState != TrackState::idle)
        clearTracking();

    state.trackState = static_cast<int> (trackState);
    state.voiced = periodicOn && trackState != TrackState::idle;
    return state;
}

void SimpleChoirEngine::SimplePitchDetector::analyseFrame() noexcept
{
    for (auto index = 0; index < frameLength; ++index)
        analysisFrame[static_cast<size_t> (index)] = ringBuffer[static_cast<size_t> ((writeIndex + index) % frameLength)];

    // The gate reads the unfiltered input (sample order does not matter for RMS).
    state.inputRmsDb = computeRmsDb (rawRingBuffer);

    const auto rmsGated = state.inputRmsDb < rmsGateDb;
    auto rawPitch = 0.0f;

    if (frameLoggingEnabled)
    {
        // Test tools only: start this frame's record (detectPitchYin() fills the YIN part).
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

    // A valid observation updates the pitch; the periodic state (axis A) is
    // decided from RMS and confidence only (directions/2026-11-29-tracker-two-axes.md).
    const auto inRange = rawPitch >= minFrequencyHz && rawPitch <= maxFrequencyHz;
    const auto valid = ! rmsGated && inRange && state.confidence >= confidenceThreshold;
    updatePeriodicState (valid, state.confidence, rmsGated);

    // DetectorPeriodRule::continuity's L. Invalid frames leave it as it is.
    if (valid)
        continuityLag = static_cast<float> (analysisRateHz) / rawPitch;

    if (! valid)
    {
        state.correctedPitchHz = 0.0f;
        state.tunePitchHz = 0.0f;
        state.harmonicCorrectionMode = 0;

        if (trackState == TrackState::tracking)
            enterHolding();

        return;
    }

    // Counter for the harmonic correction's unlock rule (unchanged rule).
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

    // Only frames for which no correction was even proposed may become the
    // reference: a frame waiting for confirmation must not move it, or the
    // first frame of an octave error would become the reference and the
    // correction could never confirm. A correction never supports itself.
    // Two agreeing frames are needed, so a single wrong frame at the start of a
    // run cannot become the reference (replay: open-gate errors 2.18 -> 1.67% on
    // 0040 snr6, 2.33 -> 2.11% on 0128 snr6).
    if (correctionCandidateMode == 0)
    {
        if (lastUnproposedRawHz > 0.0f && centsBetween (rawPitch, lastUnproposedRawHz) <= repeatedRawCents)
            correctionReferenceHz = rawPitch;

        lastUnproposedRawHz = rawPitch;
    }

    // Lead Tune reads the candidate directly (no smoothing).
    state.tunePitchHz = candidate;
    acceptObservation (candidate);
}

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

void SimpleChoirEngine::SimplePitchDetector::acceptObservation (float candidatePitchHz) noexcept
{
    // The first frame of a run, or the first after a gap, starts from the new
    // value instead of gliding from the old pitch.
    if (trackState == TrackState::tracking)
        state.correctionInputPitchHz = smoothFrequencyLog (state.correctionInputPitchHz, candidatePitchHz, correctionFastAttackAlpha);
    else
        state.correctionInputPitchHz = candidatePitchHz;

    state.harmonyPitchHz = state.correctionInputPitchHz;
    state.displayStablePitchHz = smoothFrequencyLog (state.displayStablePitchHz, state.correctionInputPitchHz, smoothingAlpha);
    state.stablePitchHz = state.displayStablePitchHz;
    trackState = TrackState::tracking;
    samplesSinceAccepted = 0;
}

void SimpleChoirEngine::SimplePitchDetector::enterHolding() noexcept
{
    // Keep the pitch for the shifters; drop the history that judges continuity.
    trackState = TrackState::holding;
    clearContinuityHistory();
}

void SimpleChoirEngine::SimplePitchDetector::clearContinuityHistory() noexcept
{
    correctionReferenceHz = 0.0f;
    correctionCandidateMode = 0;
    correctionCandidateFrames = 0;
    highConfidenceRawFrames = 0;
    previousRawPitchHz = 0.0f;
    lastUnproposedRawHz = 0.0f;
}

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

float SimpleChoirEngine::SimplePitchDetector::detectPitchYin() noexcept
{
    const auto minLag = juce::jlimit (2,
                                      frameLength - 2,
                                      static_cast<int> (std::floor (analysisRateHz / maxFrequencyHz)));
    const auto maxLag = juce::jlimit (minLag + 1,
                                      frameLength - 2,
                                      static_cast<int> (std::ceil (analysisRateHz / minFrequencyHz)));

    difference[0] = 0.0f;
    cmndf[0] = 1.0f;

    // The difference function is the only O(frame x lag) step; it is computed
    // by the selected kernel (directions/2026-11-28-yin-kernels.md). Everything
    // after it is unchanged.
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

    auto runningSum = 0.0f;

    for (auto tau = 1; tau <= maxLag + 1; ++tau)
    {
        runningSum += difference[static_cast<size_t> (tau)];
        cmndf[static_cast<size_t> (tau)] = runningSum > 0.0f
                                               ? difference[static_cast<size_t> (tau)] * static_cast<float> (tau) / runningSum
                                               : 1.0f;
    }

    // Test setting only: whitened d' for the frame log. Nothing below reads it.
    if (whitening != DetectorWhitening::off)
        whitened.compute (analysisFrame.data(), frameLength, maxTau,
                          whitening == DetectorWhitening::cut, whitenedDPrime.data());

    // Voicing: the deepest dip in range (same decision as before 0.6.5).
    // Period: the first dip below candidateThreshold, descended to its minimum.
    auto deepestValue = 1.0f;

    for (auto tau = minLag; tau <= maxLag; ++tau)
        deepestValue = juce::jmin (deepestValue, cmndf[static_cast<size_t> (tau)]);

    auto thresholdTau = -1;
    // Test setting only (the plugin always uses firstBelowThreshold): the ratio rule
    // also requires the dip to be within ratioRuleFactor x (deepest + epsilon).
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

    // The plugin's rule since 0.7.1 (continuity): keep the dip near the last valid
    // frame's lag instead, while it stays deep enough
    // (directions/2026-12-04-k1-continuity-listening.md item 1, adopted in
    // directions/2026-12-04-k2-continuity-adoption.md).
    if (periodRule == DetectorPeriodRule::continuity && continuityLag > 0.0f && bestTau >= minLag)
        bestTau = chooseContinuityTau (bestTau, deepestValue, minLag, maxLag);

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

    const auto previous = cmndf[static_cast<size_t> (juce::jmax (minLag, bestTau - 1))];
    const auto current = cmndf[static_cast<size_t> (bestTau)];
    const auto next = cmndf[static_cast<size_t> (juce::jmin (maxLag + 1, bestTau + 1))];
    const auto interpolatedTau = static_cast<float> (bestTau) + getParabolicOffset (previous, current, next);

    state.confidence = juce::jlimit (0.0f, 1.0f, 1.0f - deepestValue);

    // d' around the chosen period's multiples and the current pitch, for logging only.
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

void SimpleChoirEngine::SimplePitchDetector::recordFrameDiagnostics (int minLag, int maxLag, int bestTau, float interpolatedTau,
                                                                     float selectedValue, bool fallbackUsed) noexcept
{
    // Test tools only (directions/2026-12-03-detector-dip-logging.md). Reads the d'
    // computed by detectPitchYin(); changes nothing the detector decides.
    auto& record = frameDiagnostics;
    record.minLag = minLag;
    record.maxLag = maxLag;
    record.fallbackUsed = fallbackUsed;
    record.selectedLag = bestTau >= minLag ? interpolatedTau : -1.0f;
    record.selectedValue = bestTau >= minLag ? selectedValue : -1.0f;

    auto deepestTau = minLag;

    for (auto tau = minLag + 1; tau <= maxLag; ++tau)
        if (cmndf[static_cast<size_t> (tau)] < cmndf[static_cast<size_t> (deepestTau)])
            deepestTau = tau;

    record.deepestLag = deepestTau;
    record.deepestValue = cmndf[static_cast<size_t> (deepestTau)];

    // Local minima below the ceiling, in lag order. minLag >= 2 and d' is computed up
    // to maxLag + 1, so both neighbours exist.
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

int SimpleChoirEngine::SimplePitchDetector::chooseContinuityTau (int currentTau, float deepestValue,
                                                                 int minLag, int maxLag) const noexcept
{
    // DetectorPeriodRule::continuity (the plugin's rule since 0.7.1;
    // directions/2026-12-04-k1-continuity-listening.md item 1, the K0 rule). A dip is a local minimum of d' in [minLag, maxLag], as in the
    // frame log, with its lag refined by the parabola. minLag >= 2 and d' is computed up
    // to maxLag + 1, so both neighbours exist.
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

    // 1. The tracked dip k: the deepest dip within repeatedRawCents of L (the shorter on a tie).
    //    The parabola moves a lag by at most half a sample, so only this span can qualify.
    const auto lowLag = continuityLag / trackRatio;
    const auto highLag = continuityLag * trackRatio;
    const auto first = juce::jmax (minLag, static_cast<int> (std::floor (lowLag)) - 1);
    const auto last = juce::jmin (maxLag, static_cast<int> (std::ceil (highLag)) + 1);
    auto keptTau = -1;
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

    // 2. Leave: a shorter dip below candidateThreshold about as deep as k (a real upward leap).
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

    // 3. Stay on k: (a) below the entry threshold, or (b) in the hysteresis zone while the
    //    frame's deepest dip is shallow enough (the pitch is moving or the frame is noisy).
    if (keptValue < candidateThreshold)
        return keptTau;

    if (keptValue < continuityStayThreshold && keptValue <= ratioRuleFactor * (deepestValue + ratioRuleEpsilon))
        return keptTau;

    return currentTau;
}

float SimpleChoirEngine::SimplePitchDetector::correctHarmonicPitch (float rawPitchHz) noexcept
{
    if (rawPitchHz < minFrequencyHz || rawPitchHz > maxFrequencyHz)
    {
        state.harmonicCorrectionMode = 0;
        return 0.0f;
    }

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
    auto bestMode = 0;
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

    if (bestMode != 0)
    {
        const auto rawDistance = centsBetween (rawPitchHz, correctionReferenceHz);
        const auto rawIsLikelyNewPitch = rawDistance > newNoteCents
                                      && state.confidence >= veryHighConfidenceThreshold;

        if (bestDistance > correctionNearCents || rawIsLikelyNewPitch)
            bestMode = 0;
    }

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

float SimpleChoirEngine::SimplePitchDetector::computeRmsDb (const std::array<float, frameLength>& frame) noexcept
{
    auto sum = 0.0f;

    for (const auto sample : frame)
        sum += sample * sample;

    const auto rms = std::sqrt (sum / static_cast<float> (frameLength));
    return juce::Decibels::gainToDecibels (rms, -100.0f);
}

float SimpleChoirEngine::SimplePitchDetector::getParabolicOffset (float previous, float current, float next) noexcept
{
    const auto denominator = previous - 2.0f * current + next;

    if (std::abs (denominator) < 0.000001f)
        return 0.0f;

    return juce::jlimit (-0.5f, 0.5f, 0.5f * (previous - next) / denominator);
}

float SimpleChoirEngine::SimplePitchDetector::centsBetween (float a, float b) noexcept
{
    if (a <= 0.0f || b <= 0.0f)
        return std::numeric_limits<float>::infinity();

    return 1200.0f * std::abs (std::log2 (a / b));
}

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

float SimpleChoirEngine::getPitchRatioForNote (int midiNote, float inputFrequencyHz) noexcept
{
    if (inputFrequencyHz <= 0.0f)
        return 1.0f;

    // Unclamped: each engine applies its own range once, where the ratio is used
    // (Classic 0.25-8, PSOLA 1/16-8; directions/2026-11-30-pitch-ratio-clamp.md).
    // Until 0.6.10 this returned the Classic range, so the PSOLA path could never go
    // more than two octaves below the voice.
    const auto targetFrequency = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (midiNote));
    return targetFrequency / inputFrequencyHz;
}

float SimpleChoirEngine::applyTuneToRatio (float pitchRatio, float tune) noexcept
{
    const auto safeTune = juce::jlimit (0.0f, 1.0f, tune);
    return juce::jlimit (minPitchRatio, maxPitchRatio, 1.0f + (pitchRatio - 1.0f) * safeTune);
}

float SimpleChoirEngine::getGlideCoefficient (float glide, double sampleRate) noexcept
{
    const auto safeGlide = juce::jlimit (0.0f, 1.0f, glide);

    if (safeGlide <= 0.001f || sampleRate <= 1.0)
        return 1.0f;

    const auto glideSeconds = 0.005f + safeGlide * safeGlide * 0.495f;
    return 1.0f - std::exp (-1.0f / (glideSeconds * static_cast<float> (sampleRate)));
}

float SimpleChoirEngine::getLeadRetuneCoefficient (float tune, double sampleRate) noexcept
{
    // `tune` (Retune Speed) sets the lead's 90%-settling time from ~200 ms at 0
    // to ~1 ms at 1.0: settleMs = 1 + 199*(1 - tune)^2 (directions/0708_9.md).
    // Convert to a per-sample first-order log-domain coefficient via
    // tau = settleMs / ln(10), alpha = 1 - exp(-1 / tauSamples).
    if (sampleRate <= 1.0)
        return 1.0f;

    const auto safeTune = juce::jlimit (0.0f, 1.0f, tune);
    const auto settleMs = 1.0f + 199.0f * (1.0f - safeTune) * (1.0f - safeTune);
    const auto tauSamples = juce::jmax (1.0f,
                                        settleMs * 0.001f * static_cast<float> (sampleRate) / 2.302585f);
    return juce::jlimit (0.0f, 1.0f, 1.0f - std::exp (-1.0f / tauSamples));
}

float SimpleChoirEngine::getNoteTransitionRatioCoefficient (double sampleRate) noexcept
{
    return getEnvelopeCoefficient (noteTransitionRatioSmoothingSeconds, sampleRate);
}

float SimpleChoirEngine::getEnvelopeCoefficient (float timeSeconds, double sampleRate) noexcept
{
    if (timeSeconds <= 0.0f || sampleRate <= 1.0)
        return 1.0f;

    return 1.0f - std::exp (-1.0f / (timeSeconds * static_cast<float> (sampleRate)));
}

int SimpleChoirEngine::sanitizeCharacterMode (int characterMode) noexcept
{
    return juce::jlimit (1, 4, characterMode);
}

float SimpleChoirEngine::getChromaticLeadPitchRatio (float inputFrequencyHz) noexcept
{
    if (inputFrequencyHz <= 0.0f)
        return 1.0f;

    const auto midiFloat = 69.0f + 12.0f * std::log2 (inputFrequencyHz / 440.0f);
    const auto nearestMidi = juce::roundToInt (midiFloat);
    const auto targetHz = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (nearestMidi));
    return juce::jlimit (minPitchRatio, maxPitchRatio, targetHz / inputFrequencyHz);
}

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

float SimpleChoirEngine::getCharacterPitchRatio (int slot, int characterMode, float characterAmount) noexcept
{
    static constexpr std::array<float, MidiVoiceState::maxVoices> centsBySlot {{
        -5.0f, 4.0f, -3.0f, 6.0f, -6.0f, 3.0f, -4.0f, 5.0f
    }};

    const auto mode = sanitizeCharacterMode (characterMode);
    const auto amount = juce::jlimit (0.0f, 1.0f, characterAmount);
    // Per-mode detune identity (directions/0708_6.md): Warm gets a light
    // ensemble spread, Vowel a full one; Bright and Digital stay hard-locked
    // (clean vs robotic).
    const auto multiplier = mode == 3 ? 1.0f : (mode == 1 ? 0.4f : 0.0f);
    const auto cents = centsBySlot[static_cast<size_t> (juce::jlimit (0, MidiVoiceState::maxVoices - 1, slot))]
                     * multiplier
                     * amount;

    return std::exp2 (cents / 1200.0f);
}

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

    // directions/0708_6.md: sharpen each mode's identity.
    switch (mode)
    {
        case 1: // Warm: dark, thick, tape/tube-ish
            setHighShelfFilter (voice.characterFilter1, 3500.0f, -9.0f * amount, 0.7f, sampleRate);
            setPeakingFilter (voice.characterFilter2, 300.0f, 4.5f * amount, 0.9f, sampleRate);
            break;

        case 2: // Bright: hard, airy, cutting
            setHighShelfFilter (voice.characterFilter1, 6000.0f, 7.0f * amount, 0.7f, sampleRate);
            setPeakingFilter (voice.characterFilter2, 3200.0f, 4.5f * amount, 1.4f, sampleRate);
            setPeakingFilter (voice.characterFilter3, 280.0f, -4.0f * amount, 0.9f, sampleRate);
            break;

        case 3: // Vowel: "moving mouths" — slot formants slowly swept by an LFO
        {
            const auto sweep = 1.0f + 0.18f * amount * std::sin (lfoPhase);
            setPeakingFilter (voice.characterFilter1,
                              vowelCenterHz[safeSlot] * sweep,
                              vowelGainDbBySlot[safeSlot] * 2.2f * amount,
                              2.5f,
                              sampleRate);
            break;
        }

        case 4: // Digital: robotic / lo-fi (decimator lives in applyCharacterTone)
            setHighShelfFilter (voice.characterFilter1, 4500.0f, 6.0f * amount, 0.7f, sampleRate);
            setPeakingFilter (voice.characterFilter2, 2400.0f, 3.0f * amount, 1.2f, sampleRate);
            break;

        default:
            break;
    }
}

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
        // Sample-hold decimator (amount -> hold up to 10 samples, ~4.4 kHz
        // effective rate @44.1 kHz): the iconic lo-fi/robotic digital artifact
        // (directions/0708_6.md). Then hard-ish saturation.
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

float SimpleChoirEngine::applySoftSaturation (float sample, float drive, float amount) noexcept
{
    const auto safeAmount = juce::jlimit (0.0f, 1.0f, amount);
    const auto driven = sample * juce::jmax (1.0f, drive);
    const auto clipped = driven / (1.0f + std::abs (driven));
    return sample + (clipped - sample) * safeAmount;
}

int SimpleChoirEngine::getFixedPitchWindowSamples (double sampleRate) noexcept
{
    return juce::jlimit (inputSyncedMinWindowSamples,
                         inputSyncedMaxWindowSamples,
                         juce::roundToInt (juce::jmax (1.0, sampleRate) * fixedPitchWindowSeconds));
}

int SimpleChoirEngine::getInputSyncedPitchWindowSamples (float inputFrequencyHz, double sampleRate) noexcept
{
    if (inputFrequencyHz <= 0.0f || sampleRate <= 1.0)
        return getFixedPitchWindowSamples (sampleRate);

    const auto periodSamples = static_cast<float> (sampleRate) / inputFrequencyHz;
    return juce::jlimit (inputSyncedMinWindowSamples,
                         inputSyncedMaxWindowSamples,
                         juce::roundToInt (inputSyncedPitchWindowCycles * periodSamples));
}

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

float SimpleChoirEngine::getWindowPitchSmoothingCoefficient (int samples, double sampleRate) noexcept
{
    if (samples <= 0 || sampleRate <= 1.0)
        return 1.0f;

    return 1.0f - std::exp (-static_cast<float> (samples)
                            / (windowPitchSmoothingSeconds * static_cast<float> (sampleRate)));
}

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

float SimpleChoirEngine::updateWindowPitchHz (float correctionInputPitchHz, int samples) noexcept
{
    if (correctionInputPitchHz <= 0.0f)
        return windowPitchHz;

    windowPitchHz = smoothFrequencyLog (windowPitchHz,
                                        correctionInputPitchHz,
                                        getWindowPitchSmoothingCoefficient (samples, currentSampleRate));
    return windowPitchHz;
}

void SimpleChoirEngine::updateWetZeroCrossing (float sampleValue) noexcept
{
    // D1 low-pitch diagnostics: lightweight positive-going zero-crossing frequency
    // estimator for the representative voice's wet output (see directions/0703_1.md,
    // item 3). Only accurate for the sine-wave self test; real vocal input is noisy
    // by nature here, which is expected.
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

float SimpleChoirEngine::readMonoInput (const juce::AudioBuffer<float>& input, int sample) noexcept
{
    const auto channels = input.getNumChannels();

    if (channels <= 0)
        return 0.0f;

    if (channels == 1)
        return input.getSample (0, sample);

    return (input.getSample (0, sample) + input.getSample (1, sample)) * 0.5f;
}

float SimpleChoirEngine::wrapPhase (float phase) noexcept
{
    while (phase >= 1.0f)
        phase -= 1.0f;

    while (phase < 0.0f)
        phase += 1.0f;

    return phase;
}

float SimpleChoirEngine::windowGain (float phase) noexcept
{
    return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * phase);
}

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

float SimpleChoirEngine::renderPitchShiftedSample (VoicePitchState& voice,
                                                   float glideCoefficient,
                                                   float delayOffsetSamples,
                                                   int targetWindowSamples) noexcept
{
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

    const auto baseDelay = static_cast<float> (minimumDelaySamples) + juce::jmax (0.0f, delayOffsetSamples);
    const auto delayA = baseDelay + voice.phaseA * windowSamplesAFloat;
    const auto delayB = baseDelay + voice.phaseB * windowSamplesBFloat;
    const auto gainA = windowGain (voice.phaseA);
    const auto gainB = windowGain (voice.phaseB);
    const auto gainSum = gainA + gainB + 0.000001f;
    const auto shifted = (readDelayLine (delayA) * gainA + readDelayLine (delayB) * gainB) / gainSum;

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

void SimpleChoirEngine::LeadPitchRefiner::push (const juce::AudioBuffer<float>& input) noexcept
{
    for (auto sample = 0; sample < input.getNumSamples(); ++sample)
    {
        // One-pole high-pass (DC and rumble only; the search range already rules out the octaves).
        const auto x = SimpleChoirEngine::readMonoInput (input, sample);
        const auto y = x - highpassPreviousInput + highpassCoefficient * highpassPreviousOutput;
        highpassPreviousInput = x;
        highpassPreviousOutput = y;
        ring[static_cast<size_t> (writePosition)] = y;
        writePosition = (writePosition + 1) & (bufferSize - 1);
    }
}

float SimpleChoirEngine::LeadPitchRefiner::refine (float referenceHz, float centreSamples) noexcept
{
    if (referenceHz <= 0.0f)
        return 0.0f;

    const auto period = static_cast<float> (sampleRateHz) / referenceHz;
    const auto rangeFactor = std::exp2 (searchCents / 1200.0f);
    const auto minLag = juce::jmax (2, static_cast<int> (std::floor (period / rangeFactor)));
    const auto maxLag = static_cast<int> (std::ceil (period * rangeFactor));
    const auto window = juce::jmax (juce::roundToInt (period),
                                    juce::roundToInt (minWindowSeconds * static_cast<float> (sampleRateHz)));
    const auto total = window + maxLag;

    if (total + juce::roundToInt (centreSamples) >= bufferSize)
        return 0.0f;

    // The segment's centre may not be later than half its length before the newest sample.
    const auto centre = juce::jmax (centreSamples, 0.5f * static_cast<float> (total));
    const auto startAgo = juce::roundToInt (centre + 0.5f * static_cast<float> (total));
    const auto start = (writePosition - startAgo) & (bufferSize - 1);

    for (auto i = 0; i < total; ++i)
        segment[static_cast<size_t> (i)] = ring[static_cast<size_t> ((start + i) & (bufferSize - 1))];

    const auto* x = segment.data();
    auto energyFixed = 0.0f;

    for (auto j = 0; j < window; ++j)
        energyFixed += x[j] * x[j];

    // Energy of the shifted window x[lag .. lag + window), slid along with the lag.
    auto energyShifted = 0.0f;

    for (auto j = minLag; j < minLag + window; ++j)
        energyShifted += x[j] * x[j];

    // Normalised difference nd(lag) = sum (x[j] - x[j+lag])^2 / sum (x[j]^2 + x[j+lag]^2), 0..2.
    auto bestLag = -1;
    auto bestValue = 3.0f, beforeBest = 3.0f, afterBest = 3.0f, previousValue = 3.0f;

    for (auto lag = minLag; lag <= maxLag; ++lag)
    {
        if (lag > minLag)
            energyShifted += x[lag + window - 1] * x[lag + window - 1] - x[lag - 1] * x[lag - 1];

        auto cross = 0.0f;

        for (auto j = 0; j < window; ++j)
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

    // At the edge of the range the true period is probably outside it (the voice moved further
    // than the range since the detector's frame): keep the detector's pitch.
    if (bestLag <= minLag || bestLag >= maxLag || bestValue > maxNormalisedDifference)
        return 0.0f;

    const auto denominator = beforeBest - 2.0f * bestValue + afterBest;
    const auto offset = denominator > 1.0e-9f ? juce::jlimit (-0.5f, 0.5f, 0.5f * (beforeBest - afterBest) / denominator) : 0.0f;
    return static_cast<float> (sampleRateHz) / (static_cast<float> (bestLag) + offset);
}

} // namespace voxchord
