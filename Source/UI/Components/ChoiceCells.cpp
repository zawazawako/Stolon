#include "ChoiceCells.h"

#include <cmath>

namespace electronica
{
ChoiceCells::Cell::Cell (ChoiceCells& ownerCells, const juce::String& text)
    : juce::Button (text), owner (ownerCells)
{
    setToggleable (true);
    setTriggeredOnMouseDown (true);
    setMouseClickGrabsKeyboardFocus (false); // クリックではホストからキー入力を奪わない
}

bool ChoiceCells::Cell::keyPressed (const juce::KeyPress& key)
{
    const int step = key == juce::KeyPress::rightKey || key == juce::KeyPress::downKey ? 1
                   : key == juce::KeyPress::leftKey || key == juce::KeyPress::upKey    ? -1
                                                                                       : 0;
    if (step == 0)
        return juce::Button::keyPressed (key);

    if (auto* next = owner.cells[owner.selected + step])
    {
        owner.choose (owner.selected + step);
        next->grabKeyboardFocus();
    }

    return true;
}

void ChoiceCells::Cell::paintButton (juce::Graphics& g, bool, bool)
{
    owner.paintCell (g, *this);
}

bool ChoiceCells::Cell::hitTest (int x, int y)
{
    return owner.cellContains (*this, juce::Point<int> { x, y }.toFloat());
}

ChoiceCells::ChoiceCells (const juce::StringArray& labels, const juce::String& caption)
    : captionText (caption),
      captionFont (type::regular (12.0f)),
      regularFont (type::regular (12.0f)),
      selectedFont (type::medium (12.0f)),
      frameColour (palette().accent),
      fillColour (palette().accentFill)
{
    for (int index = 0; index < labels.size(); ++index)
    {
        auto* cell = cells.add (new Cell (*this, labels[index]));
        cell->setTitle (caption.isEmpty() ? labels[index] : caption + " " + labels[index]);
        cell->onClick = [this, index] { choose (index); };
        addAndMakeVisible (cell);
    }
}

void ChoiceCells::setRows (int newRowCount)
{
    // 段の数でセルを割り切れなければ、並べられないので変えない
    const bool fits = newRowCount > 0 && cells.size() % newRowCount == 0;
    jassert (fits);

    if (! fits)
        return;

    rows = newRowCount;
    resized();
    repaint();
}

void ChoiceCells::setFontSize (float size)
{
    regularFont = type::regular (size);
    selectedFont = type::medium (size);
    repaint();
}

void ChoiceCells::setAccentColours (juce::Colour frame, juce::Colour fill)
{
    frameColour = frame;
    fillColour = fill;
    repaint();
}

void ChoiceCells::attachTo (juce::AudioProcessorValueTreeState& state, const juce::String& parameterId,
                            std::vector<float> values)
{
    auto* parameter = state.getParameter (parameterId);
    jassert (parameter != nullptr);

    if (parameter == nullptr)
        return;

    if (values.empty())
        for (int index = 0; index < cells.size(); ++index)
            values.push_back (parameter->getNormalisableRange().start + static_cast<float> (index));

    jassert (static_cast<int> (values.size()) == cells.size());
    choiceValues = std::move (values);
    attachment = std::make_unique<juce::ParameterAttachment> (
        *parameter, [this] (float value) { setSelectedIndex (nearestIndex (value)); });
    attachment->sendInitialUpdate();
}

int ChoiceCells::nearestIndex (float value) const
{
    int nearest = 0;

    for (int index = 1; index < static_cast<int> (choiceValues.size()); ++index)
        if (std::abs (value - choiceValues[static_cast<size_t> (index)])
            < std::abs (value - choiceValues[static_cast<size_t> (nearest)]))
            nearest = index;

    return nearest;
}

void ChoiceCells::setSelectedIndex (int index)
{
    selected = index;

    for (int i = 0; i < cells.size(); ++i)
    {
        cells[i]->setToggleState (i == index, juce::dontSendNotification);
        cells[i]->setWantsKeyboardFocus (i == index);
        cells[i]->repaint();
    }
}

// 無効のボタンは setToggleState を無視するので、その間に変わった選択を、有効に戻ったときに反映する。枠の色も変わる
void ChoiceCells::enablementChanged()
{
    setSelectedIndex (selected);
    repaint();
}

void ChoiceCells::choose (int index)
{
    // セルにない番号や、値を割り当てていない番号は選ばない
    const bool exists = juce::isPositiveAndBelow (index, cells.size())
                     && (attachment == nullptr || juce::isPositiveAndBelow (index, static_cast<int> (choiceValues.size())));
    jassert (exists);

    if (! exists)
        return;

    if (attachment != nullptr)
        attachment->setValueAsCompleteGesture (choiceValues[static_cast<size_t> (index)]);
    else
        setSelectedIndex (index);

    if (onChoose != nullptr)
        onChoose (index);
}

juce::Rectangle<int> ChoiceCells::cellArea() const
{
    return captionText.isEmpty() ? getLocalBounds() : getLocalBounds().withTrimmedTop (captionHeight);
}

// セルどうしは 1px だけ重ね、選択中の枠が仕切りの線の上に来るようにする
void ChoiceCells::resized()
{
    const auto area = cellArea();
    const int columns = cells.size() / rows;

    for (int index = 0; index < cells.size(); ++index)
    {
        const int column = index % columns;
        const int row = index / columns;
        const auto edge = [] (int step, int count, int length)
        { return juce::roundToInt (static_cast<double> (step) * length / count); };

        cells[index]->setBounds (juce::Rectangle<int>::leftTopRightBottom (
            area.getX() + edge (column, columns, area.getWidth()),
            area.getY() + edge (row, rows, area.getHeight()),
            area.getX() + edge (column + 1, columns, area.getWidth()) + (column < columns - 1 ? 1 : 0),
            area.getY() + edge (row + 1, rows, area.getHeight()) + (row < rows - 1 ? 1 : 0)));
    }
}

void ChoiceCells::paintCell (juce::Graphics& g, const Cell& cell)
{
    const auto& c = palette();
    const auto area = cell.getLocalBounds();
    const bool on = isSelected (cell);
    const bool enabled = cell.isEnabled();

    if (on)
    {
        g.fillAll (enabled ? fillColour : c.quietFill);

        if (enabled)
        {
            g.setColour (frameColour);
            g.drawRect (area, 1);
        }
    }

    g.setColour (! enabled ? c.muted : on ? c.ink : c.sub);
    type::draw (g, on && enabled ? selectedFont : regularFont, cell.getName(),
                static_cast<float> (area.getWidth()) * 0.5f, area.getHeight() / 2 + 4,
                juce::Justification::horizontallyCentred);

    if (cell.hasKeyboardFocus (false))
        drawFocusFrame (g, area);
}

// 名前、外枠、仕切り。文字と選択中の面はセルが描く
void ChoiceCells::paint (juce::Graphics& g)
{
    const auto& c = palette();
    const auto area = cellArea();
    const int columns = cells.size() / rows;

    if (captionText.isNotEmpty())
    {
        g.setColour (isEnabled() ? c.sub : c.muted);
        type::draw (g, captionFont, captionText, 0.0f, captionHeight - 7);
    }

    g.setColour (isEnabled() ? c.line : c.lineSoft);
    g.drawRect (area, 1);

    for (int column = 1; column < columns; ++column)
        g.fillRect (cells[column]->getX(), area.getY() + 1, 1, area.getHeight() - 2);

    for (int row = 1; row < rows; ++row)
        g.fillRect (area.getX() + 1, cells[row * columns]->getY(), area.getWidth() - 2, 1);
}

} // namespace electronica
