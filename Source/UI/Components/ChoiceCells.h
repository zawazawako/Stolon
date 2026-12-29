#pragma once

#include <functional>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 選択肢を全部並べ、1 つを直接選ぶセル。選択中は淡い面と 1px の枠で示す。
// Tab では選択中のセルに止まり、矢印キーで選び直す。部品の高さは、名前があればその分(captionHeight)だけ上に足す。
// 並べ方やセルの形を変えるときは、派生クラスで resized()、paint()、paintCell()、cellContains() を置き換える
class ChoiceCells : public juce::Component
{
public:
    static constexpr int captionHeight = 18;

    explicit ChoiceCells (const juce::StringArray& labels, const juce::String& caption = {});

    void setRows (int newRowCount);
    void setFontSize (float size);

    // 選択中の枠と面の色。既定は製品色
    void setAccentColours (juce::Colour frame, juce::Colour fill);

    // パラメータにつなぐ。values は選択肢ごとに書き込む値。省略すると最小値から 1 ずつ増える値。
    // どの選択肢とも違う値が来たら、最も近い選択肢を表示する(パラメータには書き戻さない)
    void attachTo (juce::AudioProcessorValueTreeState& state, const juce::String& parameterId,
                   std::vector<float> values = {});

    // パラメータにつながないときの、選択の表示と通知
    void setSelectedIndex (int index);
    int getSelectedIndex() const noexcept { return selected; }
    std::function<void (int)> onChoose;

    void resized() override;
    void enablementChanged() override;
    void paint (juce::Graphics&) override;

protected:
    struct Cell final : juce::Button
    {
        Cell (ChoiceCells& ownerCells, const juce::String& text);
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
        bool hitTest (int x, int y) override;
        bool keyPressed (const juce::KeyPress&) override;

        ChoiceCells& owner;
    };

    // 選択の表示は、ボタンの状態ではなくこれを見る。ボタンの状態は、無効の間は更新されない
    bool isSelected (const Cell& cell) const { return cells.indexOf (&cell) == selected; }
    virtual void paintCell (juce::Graphics&, const Cell&);
    virtual bool cellContains (const Cell&, juce::Point<float>) const { return true; }

    juce::String captionText;
    juce::Font captionFont, regularFont, selectedFont;
    juce::Colour frameColour, fillColour;
    juce::OwnedArray<Cell> cells;

private:
    juce::Rectangle<int> cellArea() const;
    void choose (int index);
    int nearestIndex (float value) const;

    int rows = 1;
    int selected = -1;

    std::vector<float> choiceValues;
    std::unique_ptr<juce::ParameterAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChoiceCells)
};
} // namespace electronica
