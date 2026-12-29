#include "Dial.h"

#include <cmath>

namespace electronica
{
namespace
{
    constexpr float orbitInset = 3.0f;   // 直径の縁から軌道まで
    constexpr float curveAccuracy = 4.0f; // 拡大表示でも弧が角張らない細かさ

    // 円弧を、太さ thickness の塗れる形にする
    juce::Path makeArc (juce::Point<float> centre, float radius, float from, float to, float thickness)
    {
        juce::Path line, outline;
        line.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, from, to, true);
        juce::PathStrokeType (thickness).createStrokedPath (outline, line, {}, curveAccuracy);
        return outline;
    }

    juce::Rectangle<float> circle (juce::Point<float> centre, float radius)
    {
        return juce::Rectangle<float> { radius * 2.0f, radius * 2.0f }.withCentre (centre);
    }
}

Dial::Dial()
{
    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
}

void Dial::setOrigin (double value)
{
    origin = value;
    valueArcAngle = std::numeric_limits<float>::quiet_NaN();
    repaint();
}

float Dial::angleFor (double value)
{
    const auto range = getRotaryParameters();
    return range.startAngleRadians
         + static_cast<float> (valueToProportionOfLength (value)) * (range.endAngleRadians - range.startAngleRadians);
}

// 角度は真上が 0 で時計回り
juce::Point<float> Dial::pointAt (float angle, float radius) const
{
    return getLocalBounds().toFloat().getCentre()
         + juce::Point<float> { std::sin (angle) * radius, -std::cos (angle) * radius };
}

void Dial::resized()
{
    juce::Slider::resized();

    const auto range = getRotaryParameters();
    const auto radius = static_cast<float> (getWidth()) * 0.5f - margin - orbitInset;
    track = makeArc (getLocalBounds().toFloat().getCentre(), radius,
                     range.startAngleRadians, range.endAngleRadians, 1.0f);
    valueArcAngle = std::numeric_limits<float>::quiet_NaN();
}

void Dial::rebuildValueArc (float angle)
{
    valueArcAngle = angle;
    valueArc.clear();

    const auto from = origin.has_value() ? angleFor (*origin) : getRotaryParameters().startAngleRadians;

    if (std::abs (angle - from) > 0.01f)
        valueArc = makeArc (getLocalBounds().toFloat().getCentre(),
                            static_cast<float> (getWidth()) * 0.5f - margin - orbitInset,
                            juce::jmin (from, angle), juce::jmax (from, angle), 2.1f);
}

void Dial::paint (juce::Graphics& g)
{
    const auto& c = palette();
    const auto range = getRotaryParameters();
    const auto centre = getLocalBounds().toFloat().getCentre();
    const auto radius = static_cast<float> (getWidth()) * 0.5f - margin - orbitInset;
    const auto angle = angleFor (getValue());
    const bool enabled = isEnabled();

    if (! juce::approximatelyEqual (angle, valueArcAngle))
        rebuildValueArc (angle);

    // 盤面と軌道
    g.setColour (c.lens);
    g.fillEllipse (circle (centre, radius));
    g.setColour (c.line);
    g.fillPath (track);

    // 両端の印。起点が途中にあるときは、そこにも置く
    g.setColour (c.sub.withAlpha (0.72f));
    g.fillEllipse (circle (pointAt (range.startAngleRadians, radius), 1.2f));
    g.fillEllipse (circle (pointAt (range.endAngleRadians, radius), 1.2f));

    if (origin.has_value())
        g.fillEllipse (circle (pointAt (angleFor (*origin), radius), 1.6f));

    // 値の弧、針、動く点
    const auto tip = pointAt (angle, radius);
    const auto tipRadius = getWidth() > Metrics::mediumDial + margin * 2 ? 4.5f : 3.6f;

    g.setColour (enabled ? c.accent : c.muted);
    g.fillPath (valueArc);
    g.fillEllipse (circle (tip, tipRadius));

    g.setColour (enabled ? c.ink.withAlpha (0.48f) : c.muted.withAlpha (0.4f));
    g.drawLine ({ centre, pointAt (angle, radius - tipRadius) }, 1.0f);
    g.setColour (enabled ? c.ink : c.muted);
    g.fillEllipse (circle (centre, 1.4f));
}

} // namespace electronica
