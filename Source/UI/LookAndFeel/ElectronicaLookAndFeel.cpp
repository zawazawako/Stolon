#include "ElectronicaLookAndFeel.h"

namespace electronica
{
namespace
{
    // タイトルバーの最小化と閉じるのボタン。線だけで描く
    class WindowButton final : public juce::Button
    {
    public:
        WindowButton (const juce::String& name, bool isCloseButton) : juce::Button (name), closes (isCloseButton) {}

        void paintButton (juce::Graphics& g, bool isHighlighted, bool) override
        {
            const auto& c = palette();

            if (isHighlighted)
                g.fillAll (c.utilityFill);

            const auto icon = juce::Rectangle<float> { 9.0f, 9.0f }.withCentre (getLocalBounds().toFloat().getCentre());
            g.setColour (c.utility);

            if (closes)
            {
                g.drawLine ({ icon.getTopLeft(), icon.getBottomRight() }, 1.2f);
                g.drawLine ({ icon.getBottomLeft(), icon.getTopRight() }, 1.2f);
            }
            else
            {
                g.fillRect (icon.withSizeKeepingCentre (9.0f, 1.0f));
            }
        }

    private:
        bool closes;
    };
}

void drawFocusFrame (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    g.setColour (palette().sub);
    g.drawRect (bounds.reduced (2), 1);
}

// JUCE の標準の部品の色を配色から設定する
ElectronicaLookAndFeel::ElectronicaLookAndFeel()
    : textFont (type::regular (12.0f)),
      strongFont (type::medium (12.0f)),
      sectionFont (type::regular (10.5f)),
      buttonFont (type::regular (11.5f)),
      alertTitleFont (type::medium (14.0f)),
      alertMessageFont (type::regular (12.5f))
{
    const auto& c = palette();
    const auto clear = juce::Colours::transparentBlack;

    // 順に、ウィンドウ、部品、メニューの背景、枠、文字、塗り、選択中の文字、選択中の面、メニューの文字
    setColourScheme ({ c.paper, c.paper, c.paper, c.line, c.ink, c.utilityFill, c.ink, c.utilityFill, c.ink });

    setColour (juce::Label::textColourId, c.ink);
    setColour (juce::TextButton::buttonColourId, clear);
    setColour (juce::TextButton::textColourOffId, c.ink);
    setColour (juce::TextButton::textColourOnId, c.ink);

    setColour (juce::ComboBox::backgroundColourId, clear);
    setColour (juce::ComboBox::textColourId, c.ink);

    setColour (juce::PopupMenu::headerTextColourId, c.sub);

    setColour (juce::TextEditor::backgroundColourId, c.paper);
    setColour (juce::TextEditor::textColourId, c.ink);
    setColour (juce::TextEditor::highlightColourId, c.utilityFill);
    setColour (juce::TextEditor::highlightedTextColourId, c.ink);
    setColour (juce::CaretComponent::caretColourId, c.ink);

    setColour (juce::TooltipWindow::backgroundColourId, c.paper);
    setColour (juce::TooltipWindow::textColourId, c.ink);
    setColour (juce::TooltipWindow::outlineColourId, c.line);

    setColour (juce::ScrollBar::thumbColourId, c.line);
}

// ドロップダウン: 1px の枠と、右端の下向きの矢印。フォーカスがあるときは枠を濃くする
void ElectronicaLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                           int, int, int, int, juce::ComboBox& box)
{
    const auto& c = palette();
    const bool enabled = box.isEnabled();

    g.setColour (! enabled ? c.lineSoft : box.hasKeyboardFocus (true) ? c.utility : c.line);
    g.drawRect (0, 0, width, height, 1);

    const auto x = static_cast<float> (width) - 10.0f;
    const auto y = static_cast<float> (height) * 0.5f;
    g.setColour (enabled ? c.sub : c.muted);
    g.drawLine (x - 3.2f, y - 1.5f, x, y + 1.8f, 1.1f);
    g.drawLine (x, y + 1.8f, x + 3.2f, y - 1.5f, 1.1f);
}

juce::Font ElectronicaLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return strongFont;
}

void ElectronicaLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBorderSize (juce::BorderSize<int> (0, 7, 0, 0));
    label.setBounds (1, 1, box.getWidth() - 20, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centredLeft);
}

juce::Font ElectronicaLookAndFeel::getPopupMenuFont()
{
    return textFont;
}

void ElectronicaLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    const auto& c = palette();
    g.fillAll (c.paper);
    g.setColour (c.line);
    g.drawRect (0, 0, width, height, 1);
}

void ElectronicaLookAndFeel::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area,
                                                         const juce::String& sectionName)
{
    g.setColour (palette().sub);
    type::draw (g, sectionFont, sectionName, static_cast<float> (area.getX() + 8), area.getBottom() - 6);
}

// 項目。選択中は丸の印と太い文字、マウスのある項目は淡い面で示す
void ElectronicaLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                                                bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                                                bool hasSubMenu, const juce::String& text,
                                                const juce::String& shortcutKeyText,
                                                const juce::Drawable* icon, const juce::Colour* textColour)
{
    juce::ignoreUnused (hasSubMenu, shortcutKeyText, icon, textColour); // どれも使っていない

    const auto& c = palette();

    if (isSeparator)
    {
        g.setColour (c.line);
        g.fillRect (area.getX(), area.getCentreY(), area.getWidth(), 1);
        return;
    }

    if (isHighlighted && isActive)
    {
        g.setColour (c.utilityFill);
        g.fillRect (area);
    }

    if (isTicked)
    {
        g.setColour (c.utility);
        g.fillEllipse (juce::Rectangle<float> { 5.0f, 5.0f }
                           .withCentre ({ static_cast<float> (area.getX()) + 10.0f, static_cast<float> (area.getCentreY()) }));
    }

    g.setColour (isActive ? c.ink : c.muted);
    g.setFont (isTicked ? strongFont : textFont);
    g.drawText (text, area.withTrimmedLeft (18).withTrimmedRight (6), juce::Justification::centredLeft, true);
}

// ボタン: 1px の枠。押している間だけ淡い面を敷く
void ElectronicaLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                                   const juce::Colour& backgroundColour, bool, bool isDown)
{
    const auto& c = palette();
    g.fillAll (isDown ? c.utilityFill : backgroundColour);
    g.setColour (button.isEnabled() ? c.line : c.lineSoft);
    g.drawRect (button.getLocalBounds(), 1);

    if (button.hasKeyboardFocus (false))
        drawFocusFrame (g, button.getLocalBounds());
}

void ElectronicaLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    const auto& c = palette();
    g.setColour (button.isEnabled() ? c.ink : c.muted);
    type::draw (g, buttonFont, button.getButtonText(),
                static_cast<float> (button.getWidth()) * 0.5f, button.getHeight() / 2 + 4,
                juce::Justification::horizontallyCentred);
}

juce::Font ElectronicaLookAndFeel::getTextButtonFont (juce::TextButton&, int)
{
    return buttonFont;
}

// ラベルは各自が設定したフォントをそのまま使う
juce::Font ElectronicaLookAndFeel::getLabelFont (juce::Label& label)
{
    return label.getFont();
}

void ElectronicaLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor&)
{
    g.setColour (palette().utility);
    g.drawRect (0, 0, width, height, 1);
}

void ElectronicaLookAndFeel::drawTickBox (juce::Graphics& g, juce::Component&, float x, float y, float width, float height,
                                          bool isTicked, bool isEnabled, bool, bool)
{
    const auto& c = palette();
    const auto box = juce::Rectangle<float> { x, y, width, height }.withSizeKeepingCentre (14.0f, 14.0f).toNearestInt();
    g.setColour (isEnabled ? c.sub : c.muted);
    g.drawRect (box, 1);

    if (isTicked)
        g.fillRect (box.reduced (4));
}

// 確認の窓。題と本文だけで、記号の絵は出さない
void ElectronicaLookAndFeel::drawAlertBox (juce::Graphics& g, juce::AlertWindow& alert,
                                           const juce::Rectangle<int>& textArea, juce::TextLayout& textLayout)
{
    const auto& c = palette();
    g.fillAll (c.paper);
    g.setColour (c.line);
    g.drawRect (alert.getLocalBounds(), 1);
    textLayout.draw (g, textArea.toFloat());
}

juce::Font ElectronicaLookAndFeel::getAlertWindowTitleFont()   { return alertTitleFont; }
juce::Font ElectronicaLookAndFeel::getAlertWindowMessageFont() { return alertMessageFont; }
juce::Font ElectronicaLookAndFeel::getAlertWindowFont()        { return textFont; }

void ElectronicaLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height,
                                            bool isVertical, int thumbStart, int thumbSize, bool isMouseOver, bool)
{
    const auto& c = palette();
    g.setColour (isMouseOver ? c.muted : c.line);
    g.fillRect (isVertical ? juce::Rectangle<int> { x, thumbStart, width, thumbSize }.reduced (2, 0)
                           : juce::Rectangle<int> { thumbStart, y, thumbSize, height }.reduced (0, 2));
}

void ElectronicaLookAndFeel::drawDocumentWindowTitleBar (juce::DocumentWindow& window, juce::Graphics& g,
                                                         int width, int height, int, int, const juce::Image*, bool)
{
    const auto& c = palette();
    g.fillAll (c.paper);
    g.setColour (window.isActiveWindow() ? c.ink : c.muted);
    type::draw (g, strongFont, window.getName(), static_cast<float> (width) * 0.5f, height / 2 + 4,
                juce::Justification::horizontallyCentred);
}

juce::Button* ElectronicaLookAndFeel::createDocumentWindowButton (int buttonType)
{
    if (buttonType == juce::DocumentWindow::closeButton)
        return new WindowButton ("close", true);

    if (buttonType == juce::DocumentWindow::minimiseButton)
        return new WindowButton ("minimise", false);

    return LookAndFeel_V4::createDocumentWindowButton (buttonType);
}

} // namespace electronica
