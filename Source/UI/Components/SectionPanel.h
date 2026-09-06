#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// A quiet separator, not a card: a barely-raised fill, a 1px border and an
// optional small uppercase title with an accent tick (design spec section 7).
// Controls are added as children of the panel, so their layout is expressed in
// panel-local coordinates and the product editor stays readable.
class SectionPanel final : public juce::Component
{
public:
    SectionPanel() = default;
    explicit SectionPanel (const juce::String& sectionTitle) : title (sectionTitle) {}

    void setTitle (const juce::String& newTitle) { title = newTitle; repaint(); }

    // Nested groups (e.g. Character) sit on the tint fill so they read as part
    // of their parent section rather than as another card.
    void setUsesTintedFill (bool shouldUseTint) { tinted = shouldUseTint; repaint(); }

    // Area left for content once the title band and padding are removed.
    juce::Rectangle<int> contentArea() const
    {
        auto area = getLocalBounds().reduced (Metrics::innerPadding, Metrics::panelGap);

        if (title.isNotEmpty())
            area.removeFromTop (Metrics::sectionTitleHeight - Metrics::panelGap);

        return area;
    }

    void paint (juce::Graphics& g) override
    {
        const auto& c = palette();
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);

        // Slightly translucent, so the background decoration reads through a
        // panel instead of being cut into slivers at its edges.
        g.setColour ((tinted ? c.panelTint : c.panel).withAlpha (0.88f));
        g.fillRoundedRectangle (bounds, Metrics::panelRadius);
        g.setColour (c.border);
        g.drawRoundedRectangle (bounds, Metrics::panelRadius, Metrics::borderWidth);

        if (title.isEmpty())
            return;

        auto band = getLocalBounds().reduced (Metrics::innerPadding, 0)
                        .withY (Metrics::panelGap)
                        .withHeight (16);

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

        // A hairline continues to the panel edge where the reference mock had a
        // decorative caption; the rule carries the same rhythm without any copy.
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
