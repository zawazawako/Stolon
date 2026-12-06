#include "MiniKeyboard.h"

#include <algorithm>

#include <juce_audio_basics/juce_audio_basics.h>

namespace electronica
{
// 押鍵を受け取る。負の値は空きとして飛ばす
void MiniKeyboard::setActiveNotes (const int* notes, int count)
{
    std::array<int, maxActiveNotes> incoming {};
    int incomingCount = 0;

    for (int index = 0; index < count && incomingCount < maxActiveNotes; ++index)
    {
        if (notes[index] >= 0)
            incoming[static_cast<size_t> (incomingCount++)] = notes[index];
    }

    if (incomingCount == activeCount
        && std::equal (incoming.begin(), incoming.begin() + incomingCount, active.begin()))
    {
        return; // 変わっていない
    }

    active = incoming;
    activeCount = incomingCount;
    repaint();
}

bool MiniKeyboard::isBlackKey (int midiNote) noexcept
{
    const auto note = midiNote % 12;
    return note == 1 || note == 3 || note == 6 || note == 8 || note == 10;
}

// firstNote から数えて何番目の白鍵か。黒鍵にはすぐ右の白鍵の番号を返す
int MiniKeyboard::whiteIndexForNote (int midiNote) noexcept
{
    int whiteIndex = 0;

    for (auto note = firstNote; note < midiNote; ++note)
    {
        if (! isBlackKey (note))
            ++whiteIndex;
    }

    return whiteIndex;
}

bool MiniKeyboard::isActive (int midiNote) const noexcept
{
    for (int index = 0; index < activeCount; ++index)
    {
        if (active[static_cast<size_t> (index)] == midiNote)
            return true;
    }

    return false;
}

// 白鍵、黒鍵、C の音名の順に描く
void MiniKeyboard::paint (juce::Graphics& g)
{
    const auto& c = palette();

    auto bounds = getLocalBounds().toFloat();
    const auto labelStrip = bounds.removeFromBottom (14.0f); // 音名の行
    bounds = bounds.reduced (1.0f, 0.0f);

    // 鍵の寸法。白鍵の幅は幅いっぱいに白鍵を並べて決める
    int whiteKeyCount = 0;

    for (auto note = firstNote; note <= lastNote; ++note)
    {
        if (! isBlackKey (note))
            ++whiteKeyCount;
    }

    const auto whiteKeyWidth = bounds.getWidth() / static_cast<float> (juce::jmax (1, whiteKeyCount));
    const auto blackHeight = bounds.getHeight() * 0.62f;
    const auto blackWidth = whiteKeyWidth * 0.54f;

    // 白鍵
    for (auto note = firstNote; note <= lastNote; ++note)
    {
        if (isBlackKey (note))
            continue;

        const auto x = bounds.getX() + static_cast<float> (whiteIndexForNote (note)) * whiteKeyWidth;
        const juce::Rectangle<float> key { x, bounds.getY(), whiteKeyWidth, bounds.getHeight() };

        g.setColour (isActive (note) ? c.accent : c.keyWhite);
        g.fillRect (key.reduced (0.5f, 0.0f));
        g.setColour (c.border);
        g.drawRect (key.reduced (0.5f, 0.0f), Metrics::borderWidth);
    }

    // 黒鍵。白鍵の境目に重ねる
    for (auto note = firstNote; note <= lastNote; ++note)
    {
        if (! isBlackKey (note))
            continue;

        const auto x = bounds.getX() + static_cast<float> (whiteIndexForNote (note)) * whiteKeyWidth;
        const juce::Rectangle<float> key { x - blackWidth * 0.5f, bounds.getY(), blackWidth, blackHeight };

        // 押された黒鍵は白鍵と同じ系統の色にして、和音がまとまって見えるようにする
        g.setColour (isActive (note) ? c.accentStrong : c.keyBlack);
        g.fillRect (key);
    }

    // C の音名
    g.setColour (c.textSecondary);
    g.setFont (type::keyLabel());

    for (auto octaveNote : { 36, 48, 60, 72, 84 })
    {
        const auto x = bounds.getX() + static_cast<float> (whiteIndexForNote (octaveNote)) * whiteKeyWidth;
        g.drawFittedText (juce::MidiMessage::getMidiNoteName (octaveNote, true, true, 3),
                          juce::Rectangle<float> { x, labelStrip.getY(), 30.0f, labelStrip.getHeight() }.toNearestInt(),
                          juce::Justification::centredLeft, 1);
    }
}

} // namespace electronica
