#include "MidiVoiceState.h"

#include <cmath>
#include <limits>

namespace voxchord
{
// すべての押鍵を消す
void MidiVoiceState::reset() noexcept
{
    for (auto& voice : voices)
        clearVoice (voice);

    ageCounter = 0;
    heldNoteCount = 0;
}

// 声部数の上限より後ろのスロットを空ける
void MidiVoiceState::enforceVoiceLimit (int voiceLimit) noexcept
{
    jassert (voiceLimit >= 1 && voiceLimit <= maxVoices); // 呼ぶ側の getVoiceLimit が範囲に収めている

    for (int index = voiceLimit; index < maxVoices; ++index)
        clearVoice (voices[static_cast<size_t> (index)]);
}

// MIDI メッセージ 1 つで押鍵を更新する
void MidiVoiceState::handleMidiMessage (const juce::MidiMessage& message, int voiceLimit) noexcept
{
    // ベロシティ 0 のノートオンは isNoteOff の側に入る
    if (message.isNoteOn())
    {
        noteOn (message.getNoteNumber(), voiceLimit);
        return;
    }

    if (message.isNoteOff())
    {
        noteOff (message.getNoteNumber(), voiceLimit);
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

    for (int index = 0; index < maxVoices; ++index)
    {
        const auto& voice = voices[static_cast<size_t> (index)];
        notes[static_cast<size_t> (index)] = voice.active ? voice.midiNote : -1;
    }

    return notes;
}

// 押鍵をスロットに割り当てる
void MidiVoiceState::noteOn (int midiNote, int voiceLimit) noexcept
{
    jassert (voiceLimit >= 1 && voiceLimit <= maxVoices); // 呼ぶ側の getVoiceLimit が範囲に収めている

    pushHeldNote (midiNote);

    // 同じ音がすでに鳴っていれば、そのスロットを使い続ける
    for (int index = 0; index < voiceLimit; ++index)
    {
        auto& voice = voices[static_cast<size_t> (index)];

        if (voice.active && voice.midiNote == midiNote)
        {
            voice.age = ++ageCounter;
            return;
        }
    }

    // 空いているスロットを探す
    int selectedIndex = -1;

    for (int index = 0; index < voiceLimit; ++index)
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

        for (int index = 0; index < voiceLimit; ++index)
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
    voice.age = ++ageCounter;
}

// その音のスロットを空ける
void MidiVoiceState::noteOff (int midiNote, int voiceLimit) noexcept
{
    removeHeldNote (midiNote);

    for (auto& voice : voices)
    {
        if (voice.active && voice.midiNote == midiNote)
            clearVoice (voice);
    }

    // Mode=Singleなら、midi入力履歴で最新のものを復帰
    if (voiceLimit == 1 && ! voices[0].active && heldNoteCount > 0)
    {
        voices[0].active = true;
        voices[0].midiNote = heldNotes[heldNoteCount - 1];
        voices[0].age = ++ageCounter;
    }
}

void MidiVoiceState::clearVoice (MidiVoice& voice) noexcept
{
    voice = {};
}

// midi鍵入力履歴の末尾に新たな入力を追加
void MidiVoiceState::pushHeldNote (int midiNote) noexcept
{
    removeHeldNote (midiNote);

    // リストが満杯なら左に詰める
    if (heldNoteCount == maxHeldNotes)
    {
        for (size_t i = 0; i + 1 < heldNoteCount; ++i)
            heldNotes[i] = heldNotes[i + 1];

        --heldNoteCount;
    }

    heldNotes[heldNoteCount++] = midiNote;
}

// midi鍵入力履歴から特定の入力を削除
void MidiVoiceState::removeHeldNote (int midiNote) noexcept
{
    for (size_t i = 0; i < heldNoteCount; ++i)
    {
        if (heldNotes[i] != midiNote)
            continue;

        for (size_t j = i; j + 1 < heldNoteCount; ++j)
            heldNotes[j] = heldNotes[j + 1];

        --heldNoteCount;
        return;
    }
}

} // namespace voxchord
