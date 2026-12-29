#include "HarmonyVoice.h"

#include <array>
#include <cmath>

namespace voxchord
{
void HarmonyVoice::prepare (int slotIndex, double sampleRate, PsolaMarkRule markRule, double psolaRightHalfWidthFactor)
{
    jassert (slotIndex >= 0 && slotIndex < MidiVoiceState::maxVoices);
    slot = slotIndex;
    currentSampleRate = sampleRate;
    envelope.setTimes (attackSeconds, releaseSeconds, sampleRate);
    shifter.prepare (sampleRate, markRule, psolaRightHalfWidthFactor);
    reset();
}

void HarmonyVoice::reset() noexcept
{
    stopSounding();
    character.resetLfo();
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
    character.reset();
}

void HarmonyVoice::advanceCharacterLfo (int samples) noexcept
{
    character.advanceLfo (slot, samples, currentSampleRate);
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

    envelope.target = 1.0f;
    leftGain = baseGain * (pan <= 0.0f ? 1.0f : 1.0f - pan);
    rightGain = baseGain * (pan >= 0.0f ? 1.0f : 1.0f + pan);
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
                                 float inputFrequencyHz, float ratioAlpha, bool voiced) noexcept
{
    currentRatio = ratioAlpha >= 1.0f ? targetRatio
                                      : smoothFrequencyLog (currentRatio, targetRatio, ratioAlpha);

    shifter.setInputPitchHz (inputFrequencyHz);
    shifter.setPitchRatio (currentRatio);
    shifter.setVoiced (voiced);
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
    const auto outputLeftGain = right != nullptr ? leftGain : baseGain;

    for (int sample = 0; sample < samples; ++sample)
    {
        const auto envelopeGain = envelope.next();
        const auto charactered = character.process (shifted[sample], characterMode, characterAmount);
        const auto enveloped = charactered * envelopeGain;

        left[sample] += enveloped * outputLeftGain;

        if (right != nullptr)
            right[sample] += enveloped * rightGain;
    }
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

    // ずらす量は Vowel で最大、Warm で 4 割。Bright と Digital はずらさない
    const auto multiplier = mode == modeVowel ? 1.0f : (mode == modeWarm ? 0.4f : 0.0f);
    const auto cents = centsBySlot[static_cast<size_t> (slot)] * multiplier * amount;

    return std::exp2 (cents / 1200.0f);
}

void HarmonyVoice::CharacterState::advanceLfo (int slot, int samples, double sampleRate) noexcept
{
    static constexpr std::array<float, MidiVoiceState::maxVoices> lfoRatesHz {{
        0.11f, 0.17f, 0.08f, 0.22f, 0.13f, 0.19f, 0.10f, 0.15f
    }};

    lfoPhase += juce::MathConstants<float>::twoPi * lfoRatesHz[static_cast<size_t> (slot)]
              * static_cast<float> (samples) / static_cast<float> (sampleRate);

    if (lfoPhase > juce::MathConstants<float>::twoPi)
        lfoPhase -= juce::MathConstants<float>::twoPi;
}

void HarmonyVoice::CharacterState::configure (int slot, int mode, float amount, double sampleRate) noexcept
{
    static constexpr std::array<float, MidiVoiceState::maxVoices> vowelCenterHz {{
        750.0f, 1050.0f, 1350.0f, 1700.0f, 2100.0f, 2500.0f, 950.0f, 1500.0f
    }};
    static constexpr std::array<float, MidiVoiceState::maxVoices> vowelGainDbBySlot {{
        6.0f, -4.0f, 5.0f, -3.5f, 4.5f, -3.0f, 5.5f, -4.0f
    }};

    const auto slotIndex = static_cast<size_t> (slot);

    if (lastMode != mode)
    {
        filter1.reset();
        filter2.reset();
        filter3.reset();
        lastMode = mode;
    }

    filter1.setIdentity();
    filter2.setIdentity();
    filter3.setIdentity();

    switch (mode)
    {
        case modeWarm: // Warm: 高域を削り、低い中域を持ち上げる。厚く暗い音
            setHighShelfFilter (filter1, 3500.0f, -9.0f * amount, 0.7f, sampleRate);
            setPeakingFilter (filter2, 300.0f, 4.5f * amount, 0.9f, sampleRate);
            break;

        case modeBright: // Bright: 高域とプレゼンスを持ち上げ、低い中域を削る
            setHighShelfFilter (filter1, 6000.0f, 7.0f * amount, 0.7f, sampleRate);
            setPeakingFilter (filter2, 3200.0f, 4.5f * amount, 1.4f, sampleRate);
            setPeakingFilter (filter3, 280.0f, -4.0f * amount, 0.9f, sampleRate);
            break;

        case modeVowel: // Vowel: 声部ごとのフォルマントを LFO でゆっくり動かす
        {
            const auto sweep = 1.0f + 0.18f * amount * std::sin (lfoPhase);
            setPeakingFilter (filter1,
                              vowelCenterHz[slotIndex] * sweep,
                              vowelGainDbBySlot[slotIndex] * 2.2f * amount,
                              2.5f,
                              sampleRate);
            break;
        }

        case modeDigital: // Digital: 高域とプレゼンスを持ち上げる。サンプルホールドは process でかける
            setHighShelfFilter (filter1, 4500.0f, 6.0f * amount, 0.7f, sampleRate);
            setPeakingFilter (filter2, 2400.0f, 3.0f * amount, 1.2f, sampleRate);
            break;

        default:
            break;
    }
}

float HarmonyVoice::CharacterState::process (float sample, int mode, float amount) noexcept
{
    if (amount <= 0.0001f)
        return sample;

    auto coloured = filter1.process (sample);
    coloured = filter2.process (coloured);
    coloured = filter3.process (coloured);

    if (mode == modeWarm)
    {
        coloured = applySoftSaturation (coloured, 1.0f + 0.6f * amount, 0.5f * amount);
    }
    else if (mode == modeDigital)
    {
        // サンプルホールドで粗くしてから歪ませる。Amount が 1 なら 10 サンプル保持する (44.1 kHz で約 4.4 kHz 相当)
        const auto holdLength = 1 + juce::roundToInt (9.0f * amount);

        if (decimatorHoldCounter <= 0)
        {
            decimatorHoldValue = coloured;
            decimatorHoldCounter = holdLength;
        }

        --decimatorHoldCounter;
        coloured = decimatorHoldValue;
        coloured = applySoftSaturation (coloured, 1.0f + 1.2f * amount, 0.65f * amount);
    }

    return sample + (coloured - sample) * amount;
}

// x / (1 + |x|) のソフトクリップを amount だけ混ぜる
float HarmonyVoice::CharacterState::applySoftSaturation (float sample, float drive, float amount) noexcept
{
    const auto driven = sample * drive;
    const auto clipped = driven / (1.0f + std::abs (driven));
    return sample + (clipped - sample) * amount;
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
