#include "MiniKeyboard.h"

#include <algorithm>

#include <juce_audio_basics/juce_audio_basics.h>

namespace electronica
{
void MiniKeyboard::setActiveNotes (const int* notes, int count)
{
    std::array<int, maxActiveNotes> incoming {};
    auto incomingCount = 0;

    for (auto index = 0; index < count && incomingCount < maxActiveNotes; ++index)
    {
        if (notes[index] >= 0)
            incoming[static_cast<size_t> (incomingCount++)] = notes[index];
    }

    if (incomingCount == activeCount
        && std::equal (incoming.begin(), incoming.begin() + incomingCount, active.begin()))
    {
        return; // nothing visible changed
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

int MiniKeyboard::whiteIndexForNote (int midiNote) noexcept
{
    auto whiteIndex = 0;

    for (auto note = firstNote; note < midiNote; ++note)
    {
        if (! isBlackKey (note))
            ++whiteIndex;
    }

    return whiteIndex;
}

bool MiniKeyboard::isActive (int midiNote) const noexcept
{
    for (auto index = 0; index < activeCount; ++index)
    {
        if (active[static_cast<size_t> (index)] == midiNote)
            return true;
    }

    return false;
}

void MiniKeyboard::paint (juce::Graphics& g)
{
    const auto& c = palette();

    auto bounds = getLocalBounds().toFloat();
    const auto labelStrip = bounds.removeFromBottom (14.0f);
    bounds = bounds.reduced (1.0f, 0.0f);

    auto whiteKeyCount = 0;

    for (auto note = firstNote; note <= lastNote; ++note)
    {
        if (! isBlackKey (note))
            ++whiteKeyCount;
    }

    const auto whiteKeyWidth = bounds.getWidth() / static_cast<float> (juce::jmax (1, whiteKeyCount));
    const auto blackHeight = bounds.getHeight() * 0.62f;
    const auto blackWidth = whiteKeyWidth * 0.54f;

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

    for (auto note = firstNote; note <= lastNote; ++note)
    {
        if (! isBlackKey (note))
            continue;

        const auto x = bounds.getX() + static_cast<float> (whiteIndexForNote (note)) * whiteKeyWidth;
        const juce::Rectangle<float> key { x - blackWidth * 0.5f, bounds.getY(), blackWidth, blackHeight };

        // Held notes use the same accent on both key colours, so a chord reads
        // as one shape rather than two.
        g.setColour (isActive (note) ? c.accentStrong : c.keyBlack);
        g.fillRect (key);
    }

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
