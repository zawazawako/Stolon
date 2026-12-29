#include "ParameterKnob.h"

namespace electronica
{
ParameterKnob::ParameterKnob (const juce::String& caption)
    : captionText (caption), captionFont (type::regular (12.5f))
{
    dial.setRange (0.0, 1.0, 0.001);
    addAndMakeVisible (dial);
    addAndMakeVisible (value);
}

ParameterKnob::ParameterKnob (juce::AudioProcessorValueTreeState& state,
                              const juce::String& parameterId,
                              const juce::String& caption,
                              ValueFormat format)
    : ParameterKnob (caption)
{
    value.attachTo (state, parameterId, format);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, parameterId, dial);
    resetToDefaultOnDoubleClick (dial, state, parameterId);
}

// 名前はノブの上、数値は下。大きいノブは文字と間隔も少し大きくする
void ParameterKnob::placeAt (juce::Point<int> dialCentre, int dialDiameter)
{
    const bool large = dialDiameter > Metrics::mediumDial;
    const float fontSize = large ? 12.5f : 11.5f;
    const int captionGap = large ? 13 : 10;  // ノブの上端から名前の基準線まで
    const int valueGap = large ? 18 : 15;    // ノブの下端から数値の基準線まで
    constexpr int captionRoom = 13;          // 名前の基準線より上
    constexpr int valueHeight = 18;
    constexpr int valueBaseline = 13;

    const int width = dialDiameter + 22;
    const int radius = dialDiameter / 2;
    const int dialTop = captionRoom + captionGap;

    setBounds (dialCentre.x - width / 2, dialCentre.y - radius - dialTop,
               width, dialTop + dialDiameter + valueGap + valueHeight - valueBaseline);

    captionFont = type::regular (fontSize, 0.01f);
    captionBaseline = captionRoom;

    dial.setBounds (juce::Rectangle<int> { width / 2 - radius, dialTop, dialDiameter, dialDiameter }.expanded (Dial::margin));

    constexpr int valueWidth = 64;
    value.setTextStyle (type::medium (fontSize), valueBaseline, juce::Justification::centred);
    value.setBounds ((width - valueWidth) / 2, dialTop + dialDiameter + valueGap - valueBaseline, valueWidth, valueHeight);
    repaint();
}

void ParameterKnob::paint (juce::Graphics& g)
{
    const auto& c = palette();
    g.setColour (isEnabled() ? c.sub : c.muted);
    type::draw (g, captionFont, captionText, static_cast<float> (getWidth()) * 0.5f, captionBaseline,
                juce::Justification::horizontallyCentred);
}

} // namespace electronica
