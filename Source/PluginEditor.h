#pragma once

#include "PluginProcessor.h"

#include "UI/Components/Backdrop.h"
#include "UI/Components/ChoiceCells.h"
#include "UI/Components/LevelMeters.h"
#include "UI/Components/PanicButton.h"
#include "UI/Components/ParameterComboBox.h"
#include "UI/Components/ParameterKnob.h"
#include "UI/Components/ParameterSlider.h"
#include "UI/Components/ParameterToggle.h"
#include "UI/LookAndFeel/ElectronicaLookAndFeel.h"
#include "UI/Stolon/MiniKeyboard.h"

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

    // 区画ごとの部品を作る
    void buildHeader();
    void buildHarmony();
    void buildMeters();

    // 背景の画像に描く、動かない線と文字
    static void drawStaticContent (juce::Graphics&);

    // タイマーで呼ぶ表示の更新
    void updateMidiState();
    void updateMeters();

    // LookAndFeel は使う部品より長く生きるように最初に宣言する
    electronica::ElectronicaLookAndFeel lookAndFeel;
    electronica::Backdrop backdrop;

    VoxChordAudioProcessor& processorRef;

    // ヘッダー
    electronica::ParameterSlider inputGainSlider;
    electronica::ParameterComboBox inputSourceBox { "Source" };
    electronica::ParameterSlider outputSlider;
    electronica::ParameterToggle leadTuneButton { "Auto Tune" };
    electronica::ParameterToggle monoOutputButton { "Mono Out" };
    electronica::PanicButton panicButton;

    // Harmony
    electronica::ChoiceCells voiceCells;
    std::unique_ptr<juce::ParameterAttachment> voiceModeAttachment;
    electronica::ChoiceCells glideCells;
    electronica::ChoiceCells characterCells;
    electronica::ParameterKnob characterAmountKnob;
    electronica::ParameterKnob spreadKnob;
    electronica::ParameterKnob dryWetKnob;

    // MIDI とメーター
    juce::String notesText; // 押鍵の音名。paint() が描く
    const juce::Font notesFont { electronica::type::regular (12.0f) };
    voxchord::MiniKeyboard miniKeyboard;
    electronica::LevelMeters levelMeters;

    // Debug ビルドだけの診断の表示。MIDI の題の行の右端に 2 行で描く
#if JUCE_DEBUG
    void updateDebugText();
    juce::String pitchDebugText, midiDebugText;
    const juce::Font debugFont { electronica::type::regular (9.5f) };
#endif

#if VoxChord_ENABLE_INSPECTOR
    melatonin::Inspector inspector { *this, false }; // F12 で表示を切り替える
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxChordAudioProcessorEditor)
};
