#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 上に名前の付いたドロップダウン。選択肢が環境で変わるものだけに使い、ほかは ChoiceCells で全部並べる
class ParameterComboBox final : public juce::Component
{
public:
    explicit ParameterComboBox (const juce::String& caption)
        : captionText (caption), captionFont (type::regular (12.0f))
    {
        comboBox.setTitle (caption);
        addAndMakeVisible (comboBox);
    }

    void attachTo (juce::AudioProcessorValueTreeState& state, const juce::String& parameterId)
    {
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, parameterId, comboBox);
    }

    juce::ComboBox& box() noexcept { return comboBox; }

    // 左端 x、名前の行の上端 y、幅で配置する。y の意味は ParameterSlider と同じ
    void placeAt (int x, int y, int width)
    {
        setBounds (x, y + 7 - captionBaseline, width, captionBaseline + 4 + Metrics::fieldHeight);
        comboBox.setBounds (getLocalBounds().removeFromBottom (Metrics::fieldHeight));
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (palette().sub);
        type::draw (g, captionFont, captionText, 0.0f, captionBaseline);
    }

private:
    static constexpr int captionBaseline = 15;

    juce::String captionText;
    juce::Font captionFont;
    juce::ComboBox comboBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterComboBox)
};
} // namespace electronica
