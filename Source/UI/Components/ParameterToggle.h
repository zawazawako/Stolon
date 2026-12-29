#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// パラメータにつなぐオンオフのボタン。丸の塗りと、淡い面・1px の枠でオンを示す
class ParameterToggle final : public juce::ToggleButton
{
public:
    explicit ParameterToggle (const juce::String& text)
        : juce::ToggleButton (text),
          offFont (type::regular (12.0f)),
          onFont (type::medium (12.0f)),
          frameColour (palette().accent),
          fillColour (palette().accentFill)
    {
        setMouseClickGrabsKeyboardFocus (false);
    }

    void attachTo (juce::AudioProcessorValueTreeState& state, const juce::String& parameterId)
    {
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, parameterId, *this);
    }

    // オンのときの色。既定は製品色
    void setAccentColours (juce::Colour frame, juce::Colour fill)
    {
        frameColour = frame;
        fillColour = fill;
        repaint();
    }

    // 丸と文字を、左に寄せずにまとめて中央に置く
    void setContentCentred (bool shouldBeCentred) { centred = shouldBeCentred; repaint(); }

    void paintButton (juce::Graphics& g, bool, bool) override
    {
        const auto& c = palette();
        const bool on = getToggleState();
        const auto& font = on ? onFont : offFont;

        if (on)
            g.fillAll (fillColour);

        g.setColour (on ? frameColour : c.line);
        g.drawRect (getLocalBounds(), 1);

        // 丸と文字。dotX は丸の中心
        constexpr float dotToText = 9.5f;
        constexpr float dotRadius = 3.1f;
        const auto contentWidth = dotRadius + dotToText + type::widthOf (font, getButtonText());
        const auto dotX = centred ? (static_cast<float> (getWidth()) - contentWidth) * 0.5f + dotRadius : 12.0f;
        const auto dot = juce::Rectangle<float> { dotRadius * 2.0f, dotRadius * 2.0f }
                             .withCentre ({ dotX, static_cast<float> (getHeight()) * 0.5f });

        if (on)
        {
            g.setColour (frameColour);
            g.fillEllipse (dot);
        }
        else
        {
            g.setColour (c.sub);
            g.drawEllipse (dot.reduced (0.2f), 1.0f);
        }

        g.setColour (on ? c.ink : c.sub);
        type::draw (g, font, getButtonText(), dotX + dotToText, getHeight() / 2 + 4);

        if (hasKeyboardFocus (false))
            drawFocusFrame (g, getLocalBounds());
    }

private:
    juce::Font offFont, onFont;
    juce::Colour frameColour, fillColour;
    bool centred = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterToggle)
};
} // namespace electronica
