#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 音を止める非常用のボタン。オンオフの状態はないので、丸の印は付けない
class PanicButton final : public juce::Button
{
public:
    PanicButton() : juce::Button ("Panic"), font (type::medium (12.0f, 0.02f))
    {
        setMouseClickGrabsKeyboardFocus (false);
    }

    void paintButton (juce::Graphics& g, bool, bool down) override
    {
        const auto& c = palette();
        g.fillAll (down ? c.dangerFill.withMultipliedAlpha (2.5f) : c.dangerFill);
        g.setColour (c.danger);
        g.drawRect (getLocalBounds(), 1);
        type::draw (g, font, getName(), static_cast<float> (getWidth()) * 0.5f, getHeight() / 2 + 4,
                    juce::Justification::horizontallyCentred);

        if (hasKeyboardFocus (false))
            drawFocusFrame (g, getLocalBounds());
    }

private:
    juce::Font font;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanicButton)
};
} // namespace electronica
