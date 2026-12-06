#include "MidiVoiceState.h"

#include <cmath>
#include <limits>

namespace voxchord
{
namespace
{
    int clampVoiceLimit (int voiceLimit) noexcept
    {
        return juce::jlimit (1, MidiVoiceState::maxVoices, voiceLimit);
    }

    float midiNoteToFrequency (int midiNote) noexcept
    {
        return static_cast<float> (juce::MidiMessage::getMidiNoteInHertz (midiNote));
    }
}

// すべての押鍵を消す
void MidiVoiceState::reset() noexcept
{
    for (auto& voice : voices)
        clearVoice (voice);

    ageCounter = 0;
}

// 声部数の上限より後ろのスロットを空ける
void MidiVoiceState::enforceVoiceLimit (int voiceLimit) noexcept
{
    const auto limit = clampVoiceLimit (voiceLimit);

    for (auto index = limit; index < maxVoices; ++index)
        clearVoice (voices[static_cast<size_t> (index)]);
}

// MIDI メッセージ 1 つで押鍵を更新する
void MidiVoiceState::handleMidiMessage (const juce::MidiMessage& message, int voiceLimit) noexcept
{
    // ベロシティ 0 のノートオンは isNoteOff の側に入る
    if (message.isNoteOn())
    {
        noteOn (message.getNoteNumber(), message.getFloatVelocity(), voiceLimit);
        return;
    }

    if (message.isNoteOff())
    {
        noteOff (message.getNoteNumber());
        return;
    }

    // CC 123・120・121 は押鍵をすべて消す
    if (message.isAllNotesOff() || message.isAllSoundOff() || message.isResetAllControllers())
        reset();
}

// スロットごとの押鍵のノート番号。空きは -1
MidiVoiceState::NoteSnapshot MidiVoiceState::getActiveNotes() const noexcept
{
    NoteSnapshot notes {};
    notes.fill (-1);

    for (int index = 0; index < maxVoices; ++index)
    {
        const auto& voice = voices[static_cast<size_t> (index)];
        notes[static_cast<size_t> (index)] = voice.active ? voice.midiNote : -1;
    }

    return notes;
}

// 押鍵をスロットに割り当てる
void MidiVoiceState::noteOn (int midiNote, float velocity, int voiceLimit) noexcept
{
    const auto limit = clampVoiceLimit (voiceLimit);

    // 同じ音がすでに鳴っていれば、そのスロットを使い続ける
    for (int index = 0; index < limit; ++index)
    {
        auto& voice = voices[static_cast<size_t> (index)];

        if (voice.active && voice.midiNote == midiNote)
        {
            voice.gain = velocity;
            voice.targetFrequency = midiNoteToFrequency (midiNote);
            voice.currentFrequency = voice.targetFrequency;
            voice.age = ++ageCounter;
            return;
        }
    }

    // 空いているスロットを探す
    int selectedIndex = -1;

    for (int index = 0; index < limit; ++index)
    {
        if (! voices[static_cast<size_t> (index)].active)
        {
            selectedIndex = index;
            break;
        }
    }

    // 空きがなければ、音程の最も近い声部を奪う。同じ距離なら古いほう
    if (selectedIndex < 0)
    {
        auto bestDistance = std::numeric_limits<int>::max();
        auto oldestAge = std::numeric_limits<std::uint64_t>::max();

        for (int index = 0; index < limit; ++index)
        {
            const auto& candidate = voices[static_cast<size_t> (index)];
            const auto distance = std::abs (candidate.midiNote - midiNote);

            if (distance < bestDistance || (distance == bestDistance && candidate.age < oldestAge))
            {
                selectedIndex = index;
                bestDistance = distance;
                oldestAge = candidate.age;
            }
        }
    }

    // 選んだスロットに新しい音を入れる
    auto& voice = voices[static_cast<size_t> (selectedIndex)];
    voice.active = true;
    voice.midiNote = midiNote;
    voice.targetFrequency = midiNoteToFrequency (midiNote);
    voice.currentFrequency = voice.targetFrequency;
    voice.pitchRatio = 1.0f;
    voice.gain = velocity;
    voice.pan = 0.0f;
    voice.delayOffsetSamples = 0.0f;
    voice.detuneCents = 0.0f;
    voice.character = 0.0f;
    voice.age = ++ageCounter;
}

// その音のスロットを空ける
void MidiVoiceState::noteOff (int midiNote) noexcept
{
    for (auto& voice : voices)
    {
        if (voice.active && voice.midiNote == midiNote)
            clearVoice (voice);
    }
}

void MidiVoiceState::clearVoice (MidiVoice& voice) noexcept
{
    voice = {};
}

} // namespace voxchord
