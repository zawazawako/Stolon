#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 見出しつきのドロップダウン。attachTo でパラメータにつなぐ。
// 連続値のパラメータを数段階で見せるときなどは box() を直接操作する
class ParameterComboBox final : public juce::Component
{
public:
    enum class CaptionPlacement { above, left }; // 見出しの位置

    explicit ParameterComboBox (const juce::String& caption,
                                CaptionPlacement placement = CaptionPlacement::above)
        : captionPlacement (placement)
    {
        const auto& c = palette();

        captionLabel.setText (caption, juce::dontSendNotification);
        captionLabel.setJustificationType (placement == CaptionPlacement::above
                                               ? juce::Justification::centred
                                               : juce::Justification::centredLeft);
        captionLabel.setFont (type::caption());
        captionLabel.setColour (juce::Label::textColourId, c.textSecondary);
        addAndMakeVisible (captionLabel);
        addAndMakeVisible (comboBox);
    }

    void attachTo (juce::AudioProcessorValueTreeState& state, const juce::String& parameterId)
    {
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, parameterId, comboBox);
    }

    juce::ComboBox& box() noexcept { return comboBox; }

    // ボックスと見出しの幅。ボックスの幅が 0 なら使える幅いっぱいにする
    void setBoxWidth (int width) { boxWidth = width; resized(); }
    void setCaptionWidth (int width) { captionWidth = width; resized(); }

    void resized() override
    {
        auto area = getLocalBounds();

        // 見出しが上: 見出しの下にボックスを中央寄せで置く
        if (captionPlacement == CaptionPlacement::above)
        {
            captionLabel.setBounds (area.removeFromTop (Metrics::captionHeight));
            const auto width = boxWidth > 0 ? juce::jmin (boxWidth, area.getWidth()) : area.getWidth();
            comboBox.setBounds (area.withSizeKeepingCentre (width, Metrics::controlHeight));
        }
        else
        {
            // 見出しが左: 見出しとボックスを 1 行に並べ、組にして中央に置く
            const auto width = boxWidth > 0 ? juce::jmin (boxWidth, juce::jmax (0, area.getWidth() - captionWidth))
                                            : area.getWidth() - captionWidth;
            auto row = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), captionWidth + width),
                                                   area.getHeight());
            captionLabel.setBounds (row.removeFromLeft (captionWidth));
            comboBox.setBounds (row.withSizeKeepingCentre (row.getWidth(), Metrics::controlHeight));
        }
    }

private:
    juce::Label captionLabel;
    juce::ComboBox comboBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    CaptionPlacement captionPlacement;
    int boxWidth = 0;
    int captionWidth = 46;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterComboBox)
};
} // namespace electronica
