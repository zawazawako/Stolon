#include "ParameterSlider.h"

namespace electronica
{
namespace
{
    constexpr int overhang = ElectronicaLookAndFeel::sliderThumbRadius; // 線の両端から部品の縁まで
    constexpr int captionBaseline = 15;
    constexpr int barTop = 19;
    constexpr int barHeight = 18;
}

ParameterSlider::Bar::Bar()
{
    setSliderStyle (juce::Slider::LinearHorizontal);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setColour (juce::Slider::thumbColourId, palette().accent);
}

void ParameterSlider::Bar::paint (juce::Graphics& g)
{
    const auto& c = palette();
    const auto accent = isEnabled() ? findColour (juce::Slider::thumbColourId) : c.muted;
    const int trackY = getHeight() / 2;
    const auto lineCentre = static_cast<float> (trackY) + 0.5f;
    const auto zeroX = getPositionOfValue (0.0);
    const auto valueX = getPositionOfValue (getValue());

    // 線と、0 dB の印
    g.setColour (c.line);
    g.fillRect (overhang, trackY, getWidth() - overhang * 2, 1);
    g.setColour (c.sub);
    g.fillEllipse (juce::Rectangle<float> { 3.0f, 3.0f }.withCentre ({ zeroX, lineCentre }));

    // 0 dB からつまみまでと、つまみ
    g.setColour (accent);
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (zeroX, valueX), lineCentre - 1.05f,
                                                            juce::jmax (zeroX, valueX), lineCentre + 1.05f));
    g.fillRect (juce::roundToInt (valueX) - 2, trackY - 7, 5, 14);
}

ParameterSlider::ParameterSlider (juce::AudioProcessorValueTreeState& state,
                                  const juce::String& parameterId,
                                  const juce::String& caption)
    : captionText (caption), captionFont (type::regular (12.0f))
{
    addAndMakeVisible (bar);

    value.setTextStyle (type::medium (12.0f), captionBaseline, juce::Justification::right);
    value.attachTo (state, parameterId, ValueFormat::decibels);
    addAndMakeVisible (value);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, parameterId, bar);
    resetToDefaultOnDoubleClick (bar, state, parameterId);
}

void ParameterSlider::placeAt (int x, int y, int trackWidth)
{
    constexpr int valueWidth = 62;

    setBounds (x - overhang, y + 7 - captionBaseline, trackWidth + overhang * 2, barTop + barHeight);
    bar.setBounds (0, barTop, getWidth(), barHeight);
    value.setBounds (getWidth() - overhang - valueWidth, 0, valueWidth, barTop);
}

void ParameterSlider::paint (juce::Graphics& g)
{
    g.setColour (palette().sub);
    type::draw (g, captionFont, captionText, static_cast<float> (overhang), captionBaseline);
}

} // namespace electronica
