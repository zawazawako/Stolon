#include "ElectronicaLookAndFeel.h"

#include <cmath>

namespace electronica
{
namespace
{
    // ノブの弧の太さ。大きさに比例させ、最小値を決める
    constexpr float trackStrokeMin = 3.0f;
    constexpr float trackStrokeRatio = 0.065f;
}

// JUCE の標準の部品の色を配色から設定する
ElectronicaLookAndFeel::ElectronicaLookAndFeel()
{
    const auto& c = palette();

    setColourScheme (getLightColourScheme());

    setColour (juce::ResizableWindow::backgroundColourId, c.background);
    setColour (juce::Label::textColourId, c.textPrimary);

    setColour (juce::TextButton::buttonColourId, c.panel);
    setColour (juce::TextButton::buttonOnColourId, c.accentSoft);
    setColour (juce::TextButton::textColourOffId, c.textPrimary);
    setColour (juce::TextButton::textColourOnId, c.textPrimary);

    setColour (juce::ComboBox::backgroundColourId, c.panel);
    setColour (juce::ComboBox::textColourId, c.textPrimary);
    setColour (juce::ComboBox::arrowColourId, c.textSecondary);
    setColour (juce::ComboBox::outlineColourId, c.borderStrong);

    setColour (juce::PopupMenu::backgroundColourId, c.panel);
    setColour (juce::PopupMenu::textColourId, c.textPrimary);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, c.accentSoft);
    setColour (juce::PopupMenu::highlightedTextColourId, c.textPrimary);

    setColour (juce::TextEditor::backgroundColourId, c.valueBox);
    setColour (juce::TextEditor::textColourId, c.textPrimary);
    setColour (juce::TextEditor::highlightColourId, c.accentSoft);
    setColour (juce::TextEditor::highlightedTextColourId, c.textPrimary);
    setColour (juce::TextEditor::focusedOutlineColourId, c.accentStrong);
    setColour (juce::TextEditor::outlineColourId, c.border);

    setColour (juce::ToggleButton::textColourId, c.textPrimary);
    setColour (juce::ToggleButton::tickColourId, c.accent);

    setColour (juce::TooltipWindow::backgroundColourId, c.panel);
    setColour (juce::TooltipWindow::textColourId, c.textPrimary);
    setColour (juce::TooltipWindow::outlineColourId, c.border);

    setColour (juce::AlertWindow::backgroundColourId, c.background);
    setColour (juce::AlertWindow::textColourId, c.textPrimary);
    setColour (juce::AlertWindow::outlineColourId, c.border);
}

// ノブ: 外周の弧で値を示し、内側の盤面に針を描く
void ElectronicaLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                               float sliderPosProportional, float rotaryStartAngle,
                                               float rotaryEndAngle, juce::Slider& slider)
{
    const auto& c = palette();
    const auto enabled = slider.isEnabled();

    const auto area = juce::Rectangle<int> { x, y, width, height }.toFloat().reduced (3.0f);
    const auto size = juce::jmin (area.getWidth(), area.getHeight());
    const auto centre = area.getCentre();
    const auto stroke = juce::jmax (trackStrokeMin, size * trackStrokeRatio);
    const auto arcRadius = size * 0.5f - stroke * 0.5f;
    const auto angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    // 弧。全体をトラックの色で描き、値の分をアクセント色で重ねる
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                         rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (c.controlTrack);
    g.strokePath (track, { stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });

    if (sliderPosProportional > 0.003f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                             rotaryStartAngle, angle, true);
        g.setColour (enabled ? c.accent : c.accent.withAlpha (0.35f));
        g.strokePath (value, { stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    }

    // 盤面。平らな円と細い枠
    const auto bodyRadius = arcRadius - stroke * 1.15f;
    const auto body = juce::Rectangle<float> { bodyRadius * 2.0f, bodyRadius * 2.0f }.withCentre (centre);
    g.setColour (c.knobBody);
    g.fillEllipse (body);
    g.setColour (c.border);
    g.drawEllipse (body.reduced (0.5f), Metrics::borderWidth);

    // 針。中心の少し外から縁の近くまで
    const auto tipRadius = bodyRadius - 2.5f;
    const auto baseRadius = bodyRadius * 0.34f;
    const juce::Point<float> tip { centre.x + std::sin (angle) * tipRadius,
                                   centre.y - std::cos (angle) * tipRadius };
    const juce::Point<float> base { centre.x + std::sin (angle) * baseRadius,
                                    centre.y - std::cos (angle) * baseRadius };
    g.setColour (enabled ? c.textPrimary : c.textDisabled);
    g.drawLine ({ base, tip }, 1.8f);
}

// 横のスライダー: 細いトラック、値の分の塗り、丸いつまみ。ほかの向きは JUCE の既定のまま
void ElectronicaLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                               float sliderPos, float minSliderPos, float maxSliderPos,
                                               juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearHorizontal)
    {
        juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos,
                                                minSliderPos, maxSliderPos, style, slider);
        return;
    }

    const auto& c = palette();
    const auto enabled = slider.isEnabled();
    const auto bounds = juce::Rectangle<int> { x, y, width, height }.toFloat();
    constexpr auto trackHeight = 4.0f;
    const auto track = bounds.withSizeKeepingCentre (bounds.getWidth() - 10.0f, trackHeight);

    g.setColour (c.controlTrack);
    g.fillRoundedRectangle (track, trackHeight * 0.5f);

    const auto fillRight = juce::jlimit (track.getX(), track.getRight(), sliderPos);
    g.setColour (enabled ? c.accent : c.accent.withAlpha (0.35f));
    g.fillRoundedRectangle (track.withRight (fillRight), trackHeight * 0.5f);

    // つまみ。中を塗ってトラックの上でも見えるようにする
    constexpr auto thumbRadius = 6.0f;
    const juce::Rectangle<float> thumb { fillRight - thumbRadius, bounds.getCentreY() - thumbRadius,
                                         thumbRadius * 2.0f, thumbRadius * 2.0f };
    g.setColour (c.knobBody);
    g.fillEllipse (thumb);
    g.setColour (enabled ? c.accentStrong : c.textDisabled);
    g.drawEllipse (thumb.reduced (0.75f), 1.4f);
}

// ドロップダウン: 角の丸い枠と右端の下向きの矢印
void ElectronicaLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                           int, int, int, int, juce::ComboBox& box)
{
    const auto& c = palette();
    auto bounds = juce::Rectangle<int> { 0, 0, width, height }.toFloat().reduced (0.5f);
    const auto enabled = box.isEnabled();
    const auto focused = box.hasKeyboardFocus (true);

    g.setColour (enabled ? c.panel : c.panelTint);
    g.fillRoundedRectangle (bounds, Metrics::controlRadius);

    // 枠はパネルの枠より濃くして、操作できると分かるようにする。フォーカス中とマウスが乗ったときはアクセント色
    g.setColour (! enabled ? c.border
                           : focused ? c.accentStrong
                                     : box.isMouseOver() ? c.accentStrong.withAlpha (0.7f)
                                                         : c.borderStrong);
    g.drawRoundedRectangle (bounds, Metrics::controlRadius, focused ? 1.4f : Metrics::borderWidth);

    // 矢印
    const auto arrowZone = bounds.removeFromRight (22.0f);
    juce::Path chevron;
    const auto cx = arrowZone.getCentreX();
    const auto cy = arrowZone.getCentreY() - 0.5f;
    chevron.startNewSubPath (cx - 4.0f, cy - 1.5f);
    chevron.lineTo (cx, cy + 2.5f);
    chevron.lineTo (cx + 4.0f, cy - 1.5f);
    g.setColour (enabled ? c.textSecondary : c.textDisabled);
    g.strokePath (chevron, { 1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
}

juce::Font ElectronicaLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return type::control();
}

// ドロップダウンの文字の位置。右端の矢印にかからないようにする
void ElectronicaLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (9, 1, box.getWidth() - 30, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centredLeft);
}

// チェックボックス: 左に四角、右に文字
void ElectronicaLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                               bool shouldDrawButtonAsHighlighted, bool)
{
    const auto& c = palette();
    const auto enabled = button.isEnabled();
    const auto on = button.getToggleState();
    const auto fontHeight = juce::jmin (14.0f, static_cast<float> (button.getHeight()) * 0.72f);
    const auto tickWidth = toggleTickWidth (fontHeight);

    const juce::Rectangle<float> tick { 1.0f,
                                        (static_cast<float> (button.getHeight()) - tickWidth) * 0.5f,
                                        tickWidth, tickWidth };

    if (on)
    {
        // オンは塗りとチェックの印の両方で示す。色が見分けにくい画面でも分かる
        g.setColour (enabled ? c.accent : c.accent.withAlpha (0.35f));
        g.fillRoundedRectangle (tick, Metrics::controlRadius);

        juce::Path check;
        const auto b = tick.reduced (tickWidth * 0.27f);
        check.startNewSubPath (b.getX(), b.getCentreY() + b.getHeight() * 0.05f);
        check.lineTo (b.getX() + b.getWidth() * 0.36f, b.getBottom());
        check.lineTo (b.getRight(), b.getY());
        g.setColour (c.panel);
        g.strokePath (check, { 1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    }
    else
    {
        // オフは枠だけ
        g.setColour (c.panel);
        g.fillRoundedRectangle (tick, Metrics::controlRadius);
        g.setColour (! enabled ? c.border
                               : shouldDrawButtonAsHighlighted ? c.accentStrong : c.borderStrong);
        g.drawRoundedRectangle (tick.reduced (0.5f), Metrics::controlRadius, Metrics::borderWidth);
    }

    // 文字
    g.setColour (enabled ? c.textPrimary : c.textDisabled);
    g.setFont (juce::Font { juce::FontOptions { fontHeight } });
    g.drawFittedText (button.getButtonText(),
                      button.getLocalBounds()
                          .withTrimmedLeft (juce::roundToInt (tickWidth) + toggleTextGap)
                          .withTrimmedRight (1),
                      juce::Justification::centredLeft, 1);
}

// ボタンの背景。押すと暗く、マウスが乗ると少し明るくする
void ElectronicaLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                                   const juce::Colour& backgroundColour,
                                                   bool shouldDrawButtonAsHighlighted,
                                                   bool shouldDrawButtonAsDown)
{
    const auto& c = palette();
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    auto fill = backgroundColour;

    if (shouldDrawButtonAsDown)
        fill = fill.darker (0.12f);
    else if (shouldDrawButtonAsHighlighted)
        fill = fill.brighter (0.05f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, Metrics::controlRadius);
    g.setColour (shouldDrawButtonAsHighlighted ? c.accentStrong : c.borderStrong);
    g.drawRoundedRectangle (bounds, Metrics::controlRadius, Metrics::borderWidth);
}

juce::Font ElectronicaLookAndFeel::getTextButtonFont (juce::TextButton&, int)
{
    return type::control();
}

// ラベルは各自が設定したフォントをそのまま使う
juce::Font ElectronicaLookAndFeel::getLabelFont (juce::Label& label)
{
    return label.getFont();
}

// ドロップダウンを開いたときのメニューの背景
void ElectronicaLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    const auto& c = palette();
    g.fillAll (c.panel);
    g.setColour (c.border);
    g.drawRect (0, 0, width, height, 1);
}

} // namespace electronica
