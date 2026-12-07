#include "LevelMeter.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace electronica
{
namespace
{
    // ピークを dB の文字列にする
    juce::String formatPeak (float gain)
    {
        if (gain <= 0.000001f)
            return "-inf dB";

        return juce::String (juce::Decibels::gainToDecibels (gain), 1) + " dB";
    }
}

void LevelMeter::setTitle (const juce::String& newTitle)
{
    if (title == newTitle)
        return;

    title = newTitle;
    repaint();
}

// ピークを -60..0 dB の範囲で 0..1 に変換する
float LevelMeter::normalisedFor (float linearPeak) noexcept
{
    const auto db = juce::Decibels::gainToDecibels (linearPeak, floorDb);
    return juce::jmap (juce::jlimit (floorDb, 0.0f, db), floorDb, 0.0f, 0.0f, 1.0f);
}

// タイマーから新しいピークを受け取り、表示を進める
void LevelMeter::setLevel (float linearPeak, bool isClipped)
{
    peak = juce::jlimit (0.0f, 1.5f, linearPeak);
    clipped = isClipped;

    const float target = normalisedFor (peak);

    // 上がるときは即座に追い、下がるときはゆっくり落とす
    displayLevel = target > displayLevel
                       ? target
                       : displayLevel + (target - displayLevel) * releaseCoefficient;

    // ピークの印。一定時間止めてから表示のレベルまで下げる
    if (target >= peakHold)
    {
        peakHold = target;
        peakHoldFrames = peakHoldFrameCount;
    }
    else if (peakHoldFrames > 0)
    {
        --peakHoldFrames;
    }
    else
    {
        peakHold = juce::jmax (displayLevel, peakHold - peakHoldDecayPerFrame);
    }

    // 見た目が変わったときだけ再描画する。音が伸びている間は毎フレーム描き直さない
    const int slots = juce::roundToInt (displayLevel * slotCount);
    const int holdSlot = peakHold > 0.001f
                             ? juce::jlimit (0, slotCount - 1, juce::roundToInt (peakHold * slotCount) - 1)
                             : -1;
    const auto readout = clipped ? juce::String ("CLIP") : formatPeak (peak);

    if (slots != paintedSlots || holdSlot != paintedHoldSlot
        || clipped != paintedClip || readout != paintedReadout)
    {
        paintedSlots = slots;
        paintedHoldSlot = holdSlot;
        paintedClip = clipped;
        paintedReadout = readout;
        repaint();
    }
}

void LevelMeter::mouseDown (const juce::MouseEvent&)
{
    if (onClick != nullptr)
        onClick();
}

// 区切りの色。高さで決まり、今のレベルには依らない。一番上は danger、その下の 2 つは warning
juce::Colour LevelMeter::colourForSlot (int index) const
{
    const auto& c = palette();

    if (index >= slotCount - 1)
        return c.danger;

    if (index >= slotCount - 3)
        return c.warning;

    return c.accent;
}

// 題、区切り、数値を描く
void LevelMeter::paint (juce::Graphics& g)
{
    const auto& c = palette();

    auto bounds = getLocalBounds();
    const auto titleArea = bounds.removeFromTop (18);
    const auto valueArea = bounds.removeFromBottom (16);
    const auto meterArea = bounds.reduced (4, 4).toFloat();

    // 題
    g.setColour (c.textSecondary);
    g.setFont (type::caption());
    g.drawFittedText (title, titleArea, juce::Justification::centred, 1);

    // 区切りを下から塗る。レベルまでは区切りの色、ピークの印は薄く、残りはトラックの色
    const auto slotGap = 1.5f;
    const float slotHeight = (meterArea.getHeight() - slotGap * (slotCount - 1)) / slotCount;

    if (slotHeight <= 0.5f)
        return;

    const int filled = juce::jlimit (0, slotCount, paintedSlots);

    for (int index = 0; index < slotCount; ++index)
    {
        const auto y = meterArea.getBottom() - (index + 1) * slotHeight - index * slotGap;
        const juce::Rectangle<float> slot { meterArea.getX(), y, meterArea.getWidth(), slotHeight };

        if (index < filled)
            g.setColour (colourForSlot (index));
        else if (index == paintedHoldSlot)
            g.setColour (colourForSlot (index).withAlpha (0.55f));
        else
            g.setColour (c.controlTrack);

        g.fillRect (slot);
    }

    // dB の数値。クリップ中は CLIP
    g.setColour (paintedClip ? c.danger : c.textSecondary);
    g.setFont (type::meterUnit());
    g.drawFittedText (paintedReadout.isEmpty() ? formatPeak (peak) : paintedReadout,
                      valueArea, juce::Justification::centred, 1);
}

} // namespace electronica
