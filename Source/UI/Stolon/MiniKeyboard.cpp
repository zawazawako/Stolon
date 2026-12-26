#include "MiniKeyboard.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace voxchord
{
namespace
{
    const juce::Colour whiteKeyColour = juce::Colours::white.withAlpha (0.72f);
    const juce::Colour blackKeyColour { 0xff1e2429 };
    const juce::Colour pressedBlackColour { 0xff297c8a };

    constexpr int whiteKeyCount = 29;

    constexpr bool isBlackKey (int note)
    {
        const int n = note % 12;
        return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
    }

    // firstNote から note の手前までの白鍵の数。黒鍵では、すぐ右の白鍵の番号になる
    constexpr int whiteKeysBelow (int note)
    {
        constexpr int inOctave[] = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
        return (note - MiniKeyboard::firstNote) / 12 * 7 + inOctave[note % 12];
    }

    static_assert (MiniKeyboard::firstNote % 12 == 0 && whiteKeysBelow (MiniKeyboard::lastNote) + 1 == whiteKeyCount);
}

MiniKeyboard::MiniKeyboard() : labelFont (electronica::type::regular (10.5f))
{
    setInterceptsMouseClicks (false, false);
}

int MiniKeyboard::whiteKeyLeft (int whiteIndex) const noexcept
{
    return juce::roundToInt (static_cast<double> (whiteIndex) * getWidth() / whiteKeyCount);
}

juce::Rectangle<int> MiniKeyboard::keyArea (int note) const noexcept
{
    const int index = whiteKeysBelow (note);
    const int left = whiteKeyLeft (index);

    if (! isBlackKey (note))
        return { left, 0, whiteKeyLeft (index + 1) - left, keysHeight() };

    // 黒鍵は白鍵の境目に重ねる
    const int width = juce::roundToInt (0.52 * getWidth() / whiteKeyCount);
    return { left - width / 2, 0, width, juce::roundToInt (0.59 * keysHeight()) };
}

void MiniKeyboard::setActiveNotes (const int* notes, int count)
{
    std::bitset<128> incoming;

    for (int index = 0; index < count; ++index)
        if (notes[index] >= firstNote && notes[index] <= lastNote)
            incoming.set (static_cast<size_t> (notes[index]));

    const auto changed = incoming ^ active;
    active = incoming;

    if (changed.none())
        return;

    for (int note = firstNote; note <= lastNote; ++note)
        if (changed.test (static_cast<size_t> (note)))
            repaint (keyArea (note));
}

void MiniKeyboard::paint (juce::Graphics& g)
{
    const auto& c = electronica::palette();
    const auto isActive = [this] (int note) { return active.test (static_cast<size_t> (note)); };

    // 白鍵。押している鍵は淡い面と、下の縁の太い線で示す
    g.setColour (whiteKeyColour);
    g.fillRect (0, 0, getWidth(), keysHeight());

    for (int note = firstNote; note <= lastNote; ++note)
    {
        if (isBlackKey (note))
            continue;

        const auto key = keyArea (note);

        if (isActive (note))
        {
            g.setColour (c.accent.withAlpha (0.24f));
            g.fillRect (key);
            g.setColour (c.accent);
            g.fillRect (key.withTop (key.getBottom() - 3));
        }

        if (note != firstNote)
        {
            g.setColour (c.lineSoft);
            g.fillRect (key.withWidth (1));
        }
    }

    g.setColour (c.line);
    g.drawRect (0, 0, getWidth(), keysHeight(), 1);

    for (int note = firstNote; note <= lastNote; ++note)
    {
        if (isBlackKey (note))
        {
            g.setColour (isActive (note) ? pressedBlackColour : blackKeyColour);
            g.fillRect (keyArea (note));
        }
    }

    // C の音名
    g.setColour (c.sub);

    for (int note = firstNote; note <= lastNote; note += 12)
        electronica::type::draw (g, labelFont, juce::MidiMessage::getMidiNoteName (note, true, true, 3),
                                 static_cast<float> (keyArea (note).getX() + 2), keysHeight() + 15);
}

} // namespace voxchord
