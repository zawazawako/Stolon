#include "HarmonyVoice.h"

#include <array>
#include <cmath>

namespace voxchord
{
void HarmonyVoice::prepare (int slotIndex, double sampleRate, PsolaMarkRule markRule)
{
    slot = juce::jlimit (0, MidiVoiceState::maxVoices - 1, slotIndex);
    currentSampleRate = sampleRate;
    envelope.setTimes (attackSeconds, releaseSeconds, sampleRate);
    shifter.prepare (sampleRate, psolaMinF0Hz, minPitchRatio, psolaGrainCapPeriods, psolaRightHalfFactor, markRule);
    reset();
}

void HarmonyVoice::reset() noexcept
{
    stopSounding();
    character.lfoPhase = 0.0f;
    shifter.reset();
    targetRatio = 1.0f;
    currentRatio = 1.0f;
    highpass.setIdentity();
    highpass.reset();
}

void HarmonyVoice::stopSounding() noexcept
{
    sounding = false;
    envelope.reset();
    leftGain = 0.0f;
    rightGain = 0.0f;
    monoGain = 0.0f;
    character.reset();
}

void HarmonyVoice::advanceCharacterLfo (int samples) noexcept
{
    static constexpr std::array<float, MidiVoiceState::maxVoices> lfoRatesHz {{
        0.11f, 0.17f, 0.08f, 0.22f, 0.13f, 0.19f, 0.10f, 0.15f
    }};

    auto& phase = character.lfoPhase;
    phase += juce::MathConstants<float>::twoPi * lfoRatesHz[static_cast<size_t> (slot)]
           * static_cast<float> (samples) / static_cast<float> (currentSampleRate);

    if (phase > juce::MathConstants<float>::twoPi)
        phase -= juce::MathConstants<float>::twoPi;
}

void HarmonyVoice::play (int midiNote, float inputFrequencyHz, float pan, int characterMode, float characterAmount) noexcept
{
    // 比の制限はここだけ
    const auto rawTargetRatio = getPitchRatioForNote (midiNote, inputFrequencyHz)
                                    * CharacterState::getPitchRatio (slot, characterMode, characterAmount);
    targetRatio = juce::jlimit (minPitchRatio, maxPitchRatio, rawTargetRatio);

    if (! sounding)
    {
        envelope.gain = 0.0f;
        currentRatio = targetRatio;
        sounding = true;
    }

    const auto gain = baseGain * CharacterState::getGain (slot, characterMode, characterAmount);

    envelope.target = 1.0f;
    leftGain = gain * (pan <= 0.0f ? 1.0f : 1.0f - pan);
    rightGain = gain * (pan >= 0.0f ? 1.0f : 1.0f + pan);
    monoGain = gain;
    character.configure (slot, characterMode, characterAmount, currentSampleRate);
}

bool HarmonyVoice::release() noexcept
{
    envelope.target = 0.0f;

    if (sounding && envelope.gain > silenceThreshold)
        return true;

    stopSounding();
    return false;
}

void HarmonyVoice::processBlock (const float* monoInput, float* output, int samples,
                                 float inputFrequencyHz, float ratioAlpha, float voicedAmount) noexcept
{
    currentRatio = ratioAlpha >= 1.0f ? targetRatio
                                      : smoothFrequencyLog (currentRatio, targetRatio, ratioAlpha);

    shifter.setInputPitchHz (inputFrequencyHz);
    shifter.setTargetPitchRatio (currentRatio);
    shifter.setVoicedAmount (voicedAmount);
    shifter.processBlock (monoInput, output, samples);

    // 目標の音より十分低い成分を落とす
    if (inputFrequencyHz > 0.0f)
    {
        const auto targetHz = currentRatio * inputFrequencyHz;
        setHighPassFilter (highpass, juce::jlimit (30.0f, 1000.0f, 0.6f * targetHz), 0.707f, currentSampleRate);
    }

    for (int sample = 0; sample < samples; ++sample)
        output[sample] = highpass.process (output[sample]);
}

void HarmonyVoice::mixInto (const float* shifted, float* left, float* right, int samples,
                            int characterMode, float characterAmount) noexcept
{
    for (int sample = 0; sample < samples; ++sample)
    {
        const auto envelopeGain = envelope.next();
        const auto charactered = character.process (shifted[sample], characterMode, characterAmount);
        const auto enveloped = charactered * envelopeGain;

        left[sample] += enveloped * (right != nullptr ? leftGain : monoGain);

        if (right != nullptr)
            right[sample] += enveloped * rightGain;
    }
}

int HarmonyVoice::sanitizeCharacterMode (int characterMode) noexcept
{
    return juce::jlimit (1, 4, characterMode);
}

// 入力のピッチを MIDI ノートの音にする比。ピッチがなければ 1
float HarmonyVoice::getPitchRatioForNote (int midiNote, float inputFrequencyHz) noexcept
{
    if (inputFrequencyHz <= 0.0f)
        return 1.0f;

    const auto targetFrequency = static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (midiNote));
    return targetFrequency / inputFrequencyHz;
}

// 以下は Character

float HarmonyVoice::CharacterState::getPitchRatio (int slot, int mode, float amount) noexcept
{
    static constexpr std::array<float, MidiVoiceState::maxVoices> centsBySlot {{
        -5.0f, 4.0f, -3.0f, 6.0f, -6.0f, 3.0f, -4.0f, 5.0f
    }};

    const auto safeMode = sanitizeCharacterMode (mode);
    const auto safeAmount = juce::jlimit (0.0f, 1.0f, amount);
    // ずらす量は Vowel で最大、Warm で 4 割。Bright と Digital はずらさない
    const auto multiplier = safeMode == 3 ? 1.0f : (safeMode == 1 ? 0.4f : 0.0f);
    const auto cents = centsBySlot[static_cast<size_t> (slot)] * multiplier * safeAmount;

    return std::exp2 (cents / 1200.0f);
}

// Digital で最もばらつかせる
float HarmonyVoice::CharacterState::getGain (int slot, int mode, float amount) noexcept
{
    static constexpr std::array<float, MidiVoiceState::maxVoices> gainOffsetsBySlot {{
        -0.025f, 0.02f, -0.015f, 0.025f, -0.02f, 0.015f, -0.025f, 0.02f
    }};

    const auto safeMode = sanitizeCharacterMode (mode);
    const auto safeAmount = juce::jlimit (0.0f, 1.0f, amount);
    const auto baseAmount = safeMode == 4 ? 1.0f : 0.55f;
    const auto effectiveAmount = baseAmount * safeAmount;
    return juce::jmax (0.0f, 1.0f + gainOffsetsBySlot[static_cast<size_t> (slot)] * effectiveAmount);
}

void HarmonyVoice::CharacterState::configure (int slot, int mode, float amount, double sampleRate) noexcept
{
    static constexpr std::array<float, MidiVoiceState::maxVoices> vowelCenterHz {{
        750.0f, 1050.0f, 1350.0f, 1700.0f, 2100.0f, 2500.0f, 950.0f, 1500.0f
    }};
    static constexpr std::array<float, MidiVoiceState::maxVoices> vowelGainDbBySlot {{
        6.0f, -4.0f, 5.0f, -3.5f, 4.5f, -3.0f, 5.5f, -4.0f
    }};

    const auto safeMode = sanitizeCharacterMode (mode);
    const auto safeAmount = juce::jlimit (0.0f, 1.0f, amount);
    const auto slotIndex = static_cast<size_t> (slot);

    if (lastMode != safeMode)
    {
        filter1.reset();
        filter2.reset();
        filter3.reset();
        lastMode = safeMode;
    }

    filter1.setIdentity();
    filter2.setIdentity();
    filter3.setIdentity();

    switch (safeMode)
    {
        case 1: // Warm: 高域を削り、低い中域を持ち上げる。厚く暗い音
            setHighShelfFilter (filter1, 3500.0f, -9.0f * safeAmount, 0.7f, sampleRate);
            setPeakingFilter (filter2, 300.0f, 4.5f * safeAmount, 0.9f, sampleRate);
            break;

        case 2: // Bright: 高域とプレゼンスを持ち上げ、低い中域を削る
            setHighShelfFilter (filter1, 6000.0f, 7.0f * safeAmount, 0.7f, sampleRate);
            setPeakingFilter (filter2, 3200.0f, 4.5f * safeAmount, 1.4f, sampleRate);
            setPeakingFilter (filter3, 280.0f, -4.0f * safeAmount, 0.9f, sampleRate);
            break;

        case 3: // Vowel: 声部ごとのフォルマントを LFO でゆっくり動かす
        {
            const auto sweep = 1.0f + 0.18f * safeAmount * std::sin (lfoPhase);
            setPeakingFilter (filter1,
                              vowelCenterHz[slotIndex] * sweep,
                              vowelGainDbBySlot[slotIndex] * 2.2f * safeAmount,
                              2.5f,
                              sampleRate);
            break;
        }

        case 4: // Digital: 高域とプレゼンスを持ち上げる。サンプルホールドは process でかける
            setHighShelfFilter (filter1, 4500.0f, 6.0f * safeAmount, 0.7f, sampleRate);
            setPeakingFilter (filter2, 2400.0f, 3.0f * safeAmount, 1.2f, sampleRate);
            break;

        default:
            break;
    }
}

float HarmonyVoice::CharacterState::process (float sample, int mode, float amount) noexcept
{
    const auto safeMode = sanitizeCharacterMode (mode);
    const auto safeAmount = juce::jlimit (0.0f, 1.0f, amount);

    if (safeAmount <= 0.0001f)
        return sample;

    auto coloured = filter1.process (sample);
    coloured = filter2.process (coloured);
    coloured = filter3.process (coloured);

    if (safeMode == 1)
    {
        coloured = applySoftSaturation (coloured, 1.0f + 0.6f * safeAmount, 0.5f * safeAmount);
    }
    else if (safeMode == 4)
    {
        // サンプルホールドで粗くしてから歪ませる。Amount が 1 なら 10 サンプル保持する (44.1 kHz で約 4.4 kHz 相当)
        const auto holdLength = 1 + juce::roundToInt (9.0f * safeAmount);

        if (decimatorHoldCounter <= 0)
        {
            decimatorHoldValue = coloured;
            decimatorHoldCounter = holdLength;
        }

        --decimatorHoldCounter;
        coloured = decimatorHoldValue;
        coloured = applySoftSaturation (coloured, 1.0f + 1.2f * safeAmount, 0.65f * safeAmount);
    }

    return sample + (coloured - sample) * safeAmount;
}

// x / (1 + |x|) のソフトクリップを amount だけ混ぜる
float HarmonyVoice::CharacterState::applySoftSaturation (float sample, float drive, float amount) noexcept
{
    const auto safeAmount = juce::jlimit (0.0f, 1.0f, amount);
    const auto driven = sample * juce::jmax (1.0f, drive);
    const auto clipped = driven / (1.0f + std::abs (driven));
    return sample + (clipped - sample) * safeAmount;
}

void HarmonyVoice::CharacterState::reset() noexcept
{
    lastMode = -1;
    filter1.setIdentity();
    filter2.setIdentity();
    filter3.setIdentity();
    filter1.reset();
    filter2.reset();
    filter3.reset();
    decimatorHoldValue = 0.0f;
    decimatorHoldCounter = 0;
}
} // namespace voxchord
