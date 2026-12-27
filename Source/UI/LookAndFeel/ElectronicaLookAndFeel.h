#pragma once

#include "../Theme/UiColours.h"
#include "../Theme/UiMetrics.h"
#include "../Theme/UiTypography.h"

namespace electronica
{
// Tab で選ばれている部品の印。選択中の枠と見分けられるよう、2px 内側に細い枠を描く
void drawFocusFrame (juce::Graphics&, juce::Rectangle<int> bounds);

// JUCE の標準の部品の描き方。角は丸めず、1px の枠と平らな面だけで描く。
// ノブや選択肢のセルなど、製品の部品は UI/Components の各クラスが自分で描く
class ElectronicaLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    // スライダーの線の両端から部品の縁まで
    static constexpr int sliderThumbRadius = 4;

    ElectronicaLookAndFeel();

    int getSliderThumbRadius (juce::Slider&) override { return sliderThumbRadius; }

    // ドロップダウン
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    // 開いたメニュー
    int getMenuWindowFlags() override { return 0; }
    int getPopupMenuBorderSize() override { return 1; }
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>& area,
                                     const juce::String& sectionName) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area,
                            bool isSeparator, bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                            const juce::String& text, const juce::String& shortcutKeyText,
                            const juce::Drawable* icon, const juce::Colour* textColour) override;

    // 文字だけのボタン
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool isHighlighted, bool isDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool isHighlighted, bool isDown) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    // ラベル、入力欄、チェックボックス、確認の窓、スクロールバー
    juce::Font getLabelFont (juce::Label&) override;
    void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawTickBox (juce::Graphics&, juce::Component&, float x, float y, float width, float height,
                      bool isTicked, bool isEnabled, bool isHighlighted, bool isDown) override;
    void drawAlertBox (juce::Graphics&, juce::AlertWindow&, const juce::Rectangle<int>& textArea,
                       juce::TextLayout&) override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int width, int height,
                        bool isVertical, int thumbStart, int thumbSize, bool isMouseOver, bool isMouseDown) override;

    // Standalone のタイトルバー
    void drawDocumentWindowTitleBar (juce::DocumentWindow&, juce::Graphics&, int width, int height,
                                     int titleSpaceX, int titleSpaceW, const juce::Image* icon,
                                     bool drawTitleTextOnLeft) override;
    juce::Button* createDocumentWindowButton (int buttonType) override;

private:
    juce::SharedResourcePointer<Typefaces> typefaces; // エディタが開いている間、書体を持っておく

    // 大きさの決まっているフォント。描くたびに作らずに済むよう、持っておく
    const juce::Font textFont;         // メニューの項目、確認の窓の入力欄
    const juce::Font strongFont;       // ドロップダウンの値、選択中のメニューの項目、タイトルバー
    const juce::Font sectionFont;      // メニューの見出し
    const juce::Font buttonFont;
    const juce::Font alertTitleFont;
    const juce::Font alertMessageFont;
};
} // namespace electronica
