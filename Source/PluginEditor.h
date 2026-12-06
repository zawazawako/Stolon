#pragma once

#include <memory>

#include "PluginProcessor.h"

#include "UI/Components/LevelMeter.h"
#include "UI/Components/MiniKeyboard.h"
#include "UI/Components/OrganicBackdrop.h"
#include "UI/Components/ParameterComboBox.h"
#include "UI/Components/ParameterKnob.h"
#include "UI/Components/ParameterSlider.h"
#include "UI/Components/ParameterToggle.h"
#include "UI/Components/SectionPanel.h"
#include "UI/LookAndFeel/ElectronicaLookAndFeel.h"
#include "UI/Stolon/StolonGlyph.h"
#include "UI/Stolon/StolonLayout.h"

#if VoxChord_ENABLE_INSPECTOR
 #include "melatonin_inspector/melatonin_inspector.h"
#endif

// プラグインの画面。部品の見た目は UI/ 以下の共通部品が決め、このクラスは配置とプロセッサからの値の受け渡しだけを受け持つ
class VoxChordAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                           private juce::Timer
{
public:
    explicit VoxChordAudioProcessorEditor (VoxChordAudioProcessor&);
    ~VoxChordAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

#if VoxChord_ENABLE_INSPECTOR
    bool keyPressed (const juce::KeyPress& key) override;
#endif

private:
    void timerCallback() override;

    // 各パネルの部品を作る
    void buildHeader();
    void buildHarmony();
    void buildMidi();
    void buildLevel();

    // 各パネルの中の配置
    void layoutHeader (juce::Rectangle<int> panelBounds);
    void layoutHarmony (juce::Rectangle<int> panelBounds);
    void layoutMidi (juce::Rectangle<int> panelBounds);
    void layoutLevel (juce::Rectangle<int> panelBounds);

    // タイマーで呼ぶ表示の更新
    void updateMidiState();
    void updateMeters();
    void updateStatusText();
    void updateGlideBoxFromParameter();
    void commitGlideBoxSelection();

    // LookAndFeel は使う部品より長く生きるように最初に宣言する
    electronica::ElectronicaLookAndFeel lookAndFeel;
    electronica::OrganicBackdrop backdrop;

    VoxChordAudioProcessor& processorRef;

    electronica::SectionPanel headerPanel;
    electronica::SectionPanel harmonyPanel { "Harmony" };
    electronica::SectionPanel midiPanel { "MIDI" };
    electronica::SectionPanel levelPanel { "Level" };
    electronica::SectionPanel characterPanel { "Character" };

    // ヘッダー
    juce::Label titleLabel;
    juce::Label versionLabel;
    voxchord::StolonGlyph glyph;

    electronica::ParameterSlider inputGainSlider;
    electronica::ParameterSlider outputSlider;
    electronica::ParameterToggle leadTuneButton { "Auto Tune" };
    electronica::ParameterToggle monoOutputButton { "Mono Out" };
    electronica::ParameterComboBox inputSourceBox { "Input", electronica::ParameterComboBox::CaptionPlacement::left };
    juce::TextButton panicButton { "PANIC" };

    // Harmony パネル
    electronica::ParameterComboBox voiceCountBox { "Voices" };
    electronica::ParameterComboBox glideBox { "Glide" };
    electronica::ParameterComboBox characterTypeBox { "Type", electronica::ParameterComboBox::CaptionPlacement::left };
    electronica::ParameterKnob characterAmountKnob;
    electronica::ParameterKnob spreadKnob;
    electronica::ParameterKnob dryWetKnob;

    // MIDI パネルと Level パネル
    juce::Label midiNotesLabel;
    electronica::MiniKeyboard miniKeyboard;
    electronica::LevelMeter inputMeter;
    electronica::LevelMeter outputLeftMeter;
    electronica::LevelMeter outputRightMeter;

    // Debug ビルドだけの診断の表示
#if JUCE_DEBUG
    juce::Label pitchDebugLabel;
    juce::Label midiStatusLabel;
#endif

#if VoxChord_ENABLE_INSPECTOR
    melatonin::Inspector inspector { *this, false }; // F12 で表示を切り替える
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxChordAudioProcessorEditor)
};
