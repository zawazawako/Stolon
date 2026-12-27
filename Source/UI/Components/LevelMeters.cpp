#include "LevelMeters.h"

#include <cmath>

#include <juce_audio_basics/juce_audio_basics.h>

namespace electronica
{
namespace
{
    constexpr float scaleMarks[] = { 0.0f, -6.0f, -12.0f, -24.0f, -48.0f };
    constexpr float warningDb = -6.0f;

    juce::String formatPeak (float db, bool clipped, float floorDb)
    {
        if (clipped)
            return "Clip";

        if (db <= floorDb)
            return "-inf";

        return std::abs (db) < 0.05f ? "0.0" : (db > 0.0f ? "+" : "") + juce::String (db, 1);
    }
}

LevelMeters::LevelMeters()
    : inputReadout ("-inf"),
      outputReadout ("-inf"),
      nameFont (type::regular (11.5f)),
      scaleFont (type::regular (10.0f)),
      readoutFont (type::medium (11.0f))
{
}

// dB を目盛りの上の位置(0..1)にする。演奏でよく使う上の方ほど間隔を広く取る
float LevelMeters::positionFor (float db) noexcept
{
    struct Point { float db, position; };
    constexpr Point points[] = { { floorDb, 0.0f }, { -48.0f, 0.10f }, { -24.0f, 0.40f },
                                 { -12.0f, 0.64f }, { warningDb, 0.80f }, { 0.0f, 1.0f } };

    if (db <= floorDb)
        return 0.0f;

    for (size_t i = 1; i < std::size (points); ++i)
        if (db <= points[i].db)
            return juce::jmap (db, points[i - 1].db, points[i].db, points[i - 1].position, points[i].position);

    return 1.0f;
}

void LevelMeters::Bar::update (float peak)
{
    const auto db = juce::Decibels::gainToDecibels (peak, floorDb);
    const auto target = positionFor (db);

    level = target > level ? target : level + (target - level) * releaseCoefficient;

    if (db >= holdDb || --holdFrames <= 0)
    {
        holdDb = db;
        holdFrames = holdFrameCount;
    }
}

// バーの位置が 1px 以上動いたときだけ再描画する
void LevelMeters::repaintBar (Bar& bar, int x)
{
    const int levelPx = juce::roundToInt (bar.level * static_cast<float> (barHeight()));
    const int holdPx = juce::roundToInt (positionFor (bar.holdDb) * static_cast<float> (barHeight()));

    if (levelPx == bar.paintedLevel && holdPx == bar.paintedHold)
        return;

    bar.paintedLevel = levelPx;
    bar.paintedHold = holdPx;
    repaint (x - 3, barTop - 1, 7, barHeight() + 2);
}

void LevelMeters::setReadout (juce::String& shown, const juce::String& text, int centreX)
{
    if (shown == text)
        return;

    shown = text;
    repaint (centreX - 20, getHeight() - barBottomGap + 6, 40, 16);
}

void LevelMeters::setInput (float peak, bool isClipped)
{
    input.update (peak);
    repaintBar (input, inputX);

    if (inputClipped != isClipped)
    {
        inputClipped = isClipped;
        repaint (inputX - 4, barTop - 11, 9, 9);
    }

    setReadout (inputReadout, formatPeak (input.holdDb, inputClipped, floorDb), inputX);
}

void LevelMeters::setOutput (float leftPeak, float rightPeak, bool isClipped)
{
    // 1 本にまとめているときは、left に大きい方を入れて使う
    left.update (mono ? juce::jmax (leftPeak, rightPeak) : leftPeak);
    right.update (mono ? 0.0f : rightPeak);
    repaintBar (left, outputX());

    if (! mono)
        repaintBar (right, rightX);

    if (outputClipped != isClipped)
    {
        outputClipped = isClipped;
        repaint (leftX - 4, barTop - 11, rightX - leftX + 9, 9);
    }

    // 1 本にまとめているときの right は無音を入れているだけなので、まとめる前のピークが残っていても数値に使わない
    const auto holdDb = mono ? left.holdDb : juce::jmax (left.holdDb, right.holdDb);
    setReadout (outputReadout, formatPeak (holdDb, outputClipped, floorDb), outputReadoutX());
}

void LevelMeters::setMono (bool shouldBeMono)
{
    if (mono == shouldBeMono)
        return;

    mono = shouldBeMono;
    repaint();
}

void LevelMeters::mouseDown (const juce::MouseEvent&)
{
    if (onClick != nullptr)
        onClick();
}

// 中央の線、レベル、ピークの印、Clip の点
void LevelMeters::drawBar (juce::Graphics& g, const Bar& bar, int x, bool isClipped) const
{
    const auto& c = palette();
    const int bottom = barTop + barHeight();
    const int warningPx = juce::roundToInt (positionFor (warningDb) * static_cast<float> (barHeight()));
    const int levelPx = juce::jmax (0, bar.paintedLevel);

    g.setColour (c.line);
    g.fillRect (x, barTop, 1, barHeight());

    g.setColour (c.accent);
    g.fillRect (x - 1, bottom - juce::jmin (levelPx, warningPx), 3, juce::jmin (levelPx, warningPx));

    if (levelPx > warningPx)
    {
        g.setColour (c.warning);
        g.fillRect (x - 1, bottom - levelPx, 3, levelPx - warningPx);
    }

    if (bar.paintedHold > 1)
    {
        g.setColour (bar.paintedHold >= warningPx ? c.warning : c.ink);
        g.fillRect (x - 3, bottom - bar.paintedHold, 7, 1);
    }

    g.setColour (isClipped ? c.danger : c.line);
    g.fillEllipse (juce::Rectangle<float> { 3.6f, 3.6f }.withCentre ({ static_cast<float> (x) + 0.5f,
                                                                      static_cast<float> (barTop) - 6.5f }));
}

void LevelMeters::paint (juce::Graphics& g)
{
    const auto& c = palette();
    const auto centred = juce::Justification::horizontallyCentred;
    const auto textX = [] (int x) { return static_cast<float> (x) + 0.5f; };
    const int bottom = barTop + barHeight();

    // 名前
    g.setColour (c.sub);
    type::draw (g, nameFont, "In", textX (inputX), 19, centred);
    type::draw (g, nameFont, mono ? "Out" : "L", textX (outputX()), 19, centred);

    if (! mono)
        type::draw (g, nameFont, "R", textX (rightX), 19, centred);

    // 入力と出力の間の目盛り
    for (const auto db : scaleMarks)
    {
        const int y = bottom - juce::roundToInt (positionFor (db) * static_cast<float> (barHeight()));
        g.setColour (c.sub);
        type::draw (g, scaleFont, juce::String (juce::roundToInt (-db)), textX (scaleX), y + 4, centred);
        g.setColour (c.line);
        g.fillRect (inputX + 6, y, 3, 1);
        g.fillRect (outputX() - 9, y, 3, 1);
    }

    drawBar (g, input, inputX, inputClipped);
    drawBar (g, left, outputX(), outputClipped);

    if (! mono)
        drawBar (g, right, rightX, outputClipped);

    // 最近のピーク
    g.setColour (inputClipped ? c.danger : c.ink);
    type::draw (g, readoutFont, inputReadout, textX (inputX), bottom + 18, centred);
    g.setColour (outputClipped ? c.danger : c.ink);
    type::draw (g, readoutFont, outputReadout, textX (outputReadoutX()), bottom + 18, centred);
}

} // namespace electronica
