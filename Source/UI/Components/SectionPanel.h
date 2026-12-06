#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 部品をまとめるパネル。淡い塗りと 1px の枠を描き、題があれば左上に大文字で出す。
// 部品はパネルの子にするので、配置はパネルの中の座標で書ける
class SectionPanel final : public juce::Component
{
public:
    SectionPanel() = default;
    explicit SectionPanel (const juce::String& sectionTitle) : title (sectionTitle) {}

    void setTitle (const juce::String& newTitle) { title = newTitle; repaint(); }

    // パネルの中のグループ (Character) は色を変えて親のパネルの一部に見せる
    void setUsesTintedFill (bool shouldUseTint) { tinted = shouldUseTint; repaint(); }

    // 余白と題の行を除いた、部品を置ける領域
    juce::Rectangle<int> contentArea() const
    {
        auto area = getLocalBounds().reduced (Metrics::innerPadding, Metrics::panelGap);

        if (title.isNotEmpty())
            area.removeFromTop (Metrics::sectionTitleHeight - Metrics::panelGap);

        return area;
    }

    // 塗りと枠、題を描く
    void paint (juce::Graphics& g) override
    {
        const auto& c = palette();
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);

        // 塗りは少し透かし、背景の装飾がパネルの縁で途切れて見えないようにする
        g.setColour ((tinted ? c.panelTint : c.panel).withAlpha (0.88f));
        g.fillRoundedRectangle (bounds, Metrics::panelRadius);
        g.setColour (c.border);
        g.drawRoundedRectangle (bounds, Metrics::panelRadius, Metrics::borderWidth);

        if (title.isEmpty())
            return;

        auto band = getLocalBounds().reduced (Metrics::innerPadding, 0)
                        .withY (Metrics::panelGap)
                        .withHeight (16);

        // 題の行: アクセント色の短い縦線、題、右端までの細い線
        const auto tick = band.removeFromLeft (3);
        g.setColour (c.accent);
        g.fillRect (tick.withSizeKeepingCentre (2, 11));
        band.removeFromLeft (9);

        const auto font = type::sectionTitle();
        const auto textWidth = type::widthOf (font, title.toUpperCase());
        g.setColour (c.textSecondary);
        g.setFont (font);
        g.drawFittedText (title.toUpperCase(), band.removeFromLeft (textWidth + 4),
                          juce::Justification::centredLeft, 1);

        band.removeFromLeft (10);

        if (band.getWidth() > 12)
        {
            g.setColour (c.border);
            g.fillRect (band.withSizeKeepingCentre (band.getWidth(), 1));
        }
    }

private:
    juce::String title;
    bool tinted = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SectionPanel)
};
} // namespace electronica
