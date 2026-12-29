#pragma once

#include <array>
#include <cstdint>

#include <juce_audio_basics/juce_audio_basics.h>

namespace voxchord
{
// 押鍵 1 つ分の状態
struct MidiVoice
{
    bool active = false;
    int midiNote = -1;
    std::uint64_t age = 0;
};

// MIDI の押鍵を声部のスロットに割り当てる
class MidiVoiceState final
{
public:
    static constexpr int maxVoices = 8;
    using NoteSnapshot = std::array<int, maxVoices>; // スロットごとのノート番号。空きは -1

    void reset() noexcept;
    void enforceVoiceLimit (int voiceLimit) noexcept;
    void handleMidiMessage (const juce::MidiMessage& message, int voiceLimit) noexcept;

    NoteSnapshot getActiveNotes() const noexcept;

private:
    static constexpr size_t maxHeldNotes = 32;

    void noteOn (int midiNote, int voiceLimit) noexcept;
    void noteOff (int midiNote, int voiceLimit) noexcept;
    void clearVoice (MidiVoice& voice) noexcept;
    void pushHeldNote (int midiNote) noexcept;
    void removeHeldNote (int midiNote) noexcept;

    std::array<MidiVoice, maxVoices> voices {};
    std::uint64_t ageCounter = 0; // ノートオンのたびに増える。age の比較に使う

    // midi鍵の順序つき入力履歴(Last-Note Priority実装のため)
    std::array<int, maxHeldNotes> heldNotes {};
    size_t heldNoteCount = 0;
};

// 演奏用の MIDI か。3 バイトのノートオン・ノートオフ・CC 120 (全音停止)・121 (リセット)・123 (全ノートオフ) だけを通す
// SysEx やノブの CC を MidiMessage にする前にバイト列で弾くため、生バイトでも受け取る
inline bool isPerformanceMidiBytes (const std::uint8_t* data, int numBytes) noexcept
{
    if (numBytes != 3)
        return false;

    const int type = data[0] & 0xf0;

    if (type != 0x80 && type != 0x90 && type != 0xb0)
        return false;

    // データバイトは 0〜127。外れていれば壊れたメッセージ
    if (data[1] >= 0x80 || data[2] >= 0x80)
        return false;

    if (type == 0xb0 && data[1] != 120 && data[1] != 121 && data[1] != 123)
        return false;

    return true;
}

inline bool isPerformanceMidi (const juce::MidiMessage& message) noexcept
{
    return isPerformanceMidiBytes (message.getRawData(), message.getRawDataSize());
}

} // namespace voxchord
