#include "PluginEditor.h"

#include <cmath>

namespace
{
    using Layout = voxchord::StolonLayout;
    using Metrics = electronica::Metrics;

    // Glide の 3 段階と、それぞれが書き込む値。glide パラメータ自体は 0..1 の連続値で、
    // ホストのオートメーションなどで間の値が来たら最も近い段階を表示する
    constexpr int numGlideChoices = 3;
    constexpr float glideChoiceValues[numGlideChoices] = { 0.0f, 0.15f, 0.50f };
    const juce::String glideChoiceNames[numGlideChoices] = { "None", "Weak", "Strong" };

#if JUCE_DEBUG
    // 最後に来た MIDI の種類を表示用の文字列にする
    juce::String midiActivityToString (VoxChordAudioProcessor::MidiActivity activity)
    {
        switch (activity)
        {
            case VoxChordAudioProcessor::MidiActivity::noteOn:       return "Note On";
            case VoxChordAudioProcessor::MidiActivity::noteOff:      return "Note Off";
            case VoxChordAudioProcessor::MidiActivity::allNotesOff:  return "All Notes Off";
            case VoxChordAudioProcessor::MidiActivity::panic:        return "Panic";
            case VoxChordAudioProcessor::MidiActivity::none:         break;
        }

        return "--";
    }

    // 診断: 代表の声部 (最も低い音) のシフターの状態を 1 行にする
    juce::String formatD1LowPitchDiagnostics (const voxchord::PitchState& state)
    {
        const auto noteName = state.representativeVoiceMidiNote >= 0
                                  ? juce::MidiMessage::getMidiNoteName (state.representativeVoiceMidiNote, true, true, 3)
                                  : juce::String ("--");
        const auto wetHzText = state.wetZeroCrossingHz > 0.0f
                                   ? juce::String (state.wetZeroCrossingHz, 1) + "Hz"
                                   : juce::String ("--");

        // 行が幅で切れても見えるように、主な 3 項目 (Ratio, Per/Win, Wet) を先頭に置く
        return "D1  Ratio " + juce::String (state.representativePitchRatioRaw, 3)
             + juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92")) + juce::String (state.representativePitchRatioClamped, 3)
             + "  |  Per/Win " + juce::String (state.outputPeriodToWindowRatio, 2)
             + "  |  Wet " + wetHzText
             + " (" + juce::String (state.wetZeroCrossingCentsDeviation, 0) + "c)"
             + "  |  " + noteName
             + "  Grain " + juce::String (state.representativeGrainWindowSamples) + "smp"
             + "  Clamp#" + juce::String (state.ratioClampHitCount);
    }

    // 診断: Lead Tune の状態を 1 行にする。
    // 追従時間、平滑化していない tunePitchHz と表示用ピッチとの差、tunePitchHz に最も近い半音
    juce::String formatLeadRetuneDiagnostics (const voxchord::PitchState& state, float tune)
    {
        // 追従時間の式はエンジンの getLeadRetuneCoefficient と同じ
        const auto settleMs = 1.0f + 199.0f * (1.0f - tune) * (1.0f - tune);
        auto targetNote = juce::String ("--");
        auto divergence = juce::String ("--");

        if (state.tunePitchHz > 0.0f)
        {
            const auto midiFloat = 69.0f + 12.0f * std::log2 (state.tunePitchHz / 440.0f);
            targetNote = juce::MidiMessage::getMidiNoteName (juce::roundToInt (midiFloat), true, true, 3);

            if (state.displayStablePitchHz > 0.0f)
                divergence = juce::String (1200.0f * std::log2 (state.tunePitchHz / state.displayStablePitchHz), 0) + "c";
        }

        return "Retune " + juce::String (settleMs, 0) + "ms  Tune "
             + (state.tunePitchHz > 0.0f ? juce::String (state.tunePitchHz, 1) + "Hz" : juce::String ("--"))
             + " (" + divergence + " vs disp)  Lead" + juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92")) + targetNote;
    }

    // 診断のラベルの書式
    void configureDebugLabel (juce::Label& label, float fontHeight)
    {
        label.setJustificationType (juce::Justification::centredLeft);
        label.setFont (juce::Font { juce::FontOptions { fontHeight } });
        label.setColour (juce::Label::textColourId, electronica::palette().textSecondary);
    }
#endif
}

VoxChordAudioProcessorEditor::VoxChordAudioProcessorEditor (VoxChordAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p),
      inputGainSlider (p.getValueTreeState(), voxchord::ParameterIDs::inputGainDb, "Input Gain",
                       electronica::ValueFormat::decibels),
      outputSlider (p.getValueTreeState(), voxchord::ParameterIDs::outputLevel, "Output",
                    electronica::ValueFormat::decibels),
      characterAmountKnob (p.getValueTreeState(), voxchord::ParameterIDs::character, "Amount",
                           electronica::ValueFormat::percent),
      spreadKnob (p.getValueTreeState(), voxchord::ParameterIDs::spread, "Spread",
                  electronica::ValueFormat::percent),
      dryWetKnob (p.getValueTreeState(), voxchord::ParameterIDs::dryWet, "Dry/Wet",
                  electronica::ValueFormat::percent)
{
    setLookAndFeel (&lookAndFeel);

#if VoxChord_ENABLE_INSPECTOR
    setWantsKeyboardFocus (true); // F12 で melatonin inspector を切り替えるのでキー入力を受け取る
#endif

    // パネルを置き、それぞれの部品を作る
    addAndMakeVisible (headerPanel);
    addAndMakeVisible (harmonyPanel);
    addAndMakeVisible (midiPanel);
    addAndMakeVisible (levelPanel);

    buildHeader();
    buildHarmony();
    buildMidi();
    buildLevel();

    setSize (Layout::windowWidth, Layout::windowHeight);
    startTimerHz (30); // 表示の更新
}

VoxChordAudioProcessorEditor::~VoxChordAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// ヘッダー: 製品名、ゲイン、Auto Tune と Mono Out、入力の選択、PANIC
void VoxChordAudioProcessorEditor::buildHeader()
{
    const auto& c = electronica::palette();
    auto& state = processorRef.getValueTreeState();

    // 製品名、版数、マーク
    titleLabel.setText ("Stolon", juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centredLeft);
    titleLabel.setFont (electronica::type::productName (33.0f));
    titleLabel.setColour (juce::Label::textColourId, c.textPrimary);
    titleLabel.setBorderSize (juce::BorderSize<int> (0));
    headerPanel.addAndMakeVisible (titleLabel);

    versionLabel.setText (juce::String ("v") + JucePlugin_VersionString, juce::dontSendNotification);
    versionLabel.setJustificationType (juce::Justification::centredLeft);
    versionLabel.setFont (electronica::type::meterUnit());
    versionLabel.setColour (juce::Label::textColourId, c.textSecondary);
    versionLabel.setBorderSize (juce::BorderSize<int> (0));
    headerPanel.addAndMakeVisible (versionLabel);

    headerPanel.addAndMakeVisible (glyph);

    // 入力と出力のゲイン
    inputGainSlider.setCaptionWidth (Layout::gainCaptionWidth);
    inputGainSlider.setValueWidth (Layout::gainValueWidth);
    outputSlider.setCaptionWidth (Layout::gainCaptionWidth);
    outputSlider.setValueWidth (Layout::gainValueWidth);
    headerPanel.addAndMakeVisible (inputGainSlider);
    headerPanel.addAndMakeVisible (outputSlider);

    // オンオフの切り替え。ハーモニーは常に PSOLA なのでエンジンの選択はない
    leadTuneButton.attachTo (state, voxchord::ParameterIDs::leadTuneEnabled);
    monoOutputButton.attachTo (state, voxchord::ParameterIDs::monoOutputEnabled);
    headerPanel.addAndMakeVisible (leadTuneButton);
    headerPanel.addAndMakeVisible (monoOutputButton);

    // Input Source
    inputSourceBox.box().addItem ("Auto", 1);
    inputSourceBox.box().addItem ("Input 1", 2);
    inputSourceBox.box().addItem ("Input 2", 3);
    inputSourceBox.box().addItem ("Mix 1+2", 4);
    inputSourceBox.attachTo (state, voxchord::ParameterIDs::inputSource);
    headerPanel.addAndMakeVisible (inputSourceBox);
    // VST3 では入力の割り当てはホストが決めるので隠す。場所は空けたままにし、PANIC の位置は変えない
    inputSourceBox.setVisible (processorRef.usesInputSourceSelection());

    // PANIC。全体をリセットし CLIP 表示を消す。非常用なので落ち着いた赤茶色にする
    panicButton.setColour (juce::TextButton::buttonColourId, c.dangerSoft);
    panicButton.setColour (juce::TextButton::buttonOnColourId, c.dangerSoft);
    panicButton.setColour (juce::TextButton::textColourOffId, c.danger);
    panicButton.setColour (juce::TextButton::textColourOnId, c.danger);
    panicButton.onClick = [this]
    {
        processorRef.panic();
        processorRef.clearClipFlags();
    };
    headerPanel.addAndMakeVisible (panicButton);
}

// Harmony パネル: Voices と Glide、Character、Spread、Dry/Wet
void VoxChordAudioProcessorEditor::buildHarmony()
{
    auto& state = processorRef.getValueTreeState();

    // Voices
    for (int voices = 1; voices <= 8; ++voices)
        voiceCountBox.box().addItem (juce::String (voices), voices);

    voiceCountBox.attachTo (state, voxchord::ParameterIDs::voiceCount);
    voiceCountBox.setBoxWidth (Layout::selectorBoxWidth);
    harmonyPanel.addAndMakeVisible (voiceCountBox);

    // Glide。パラメータは連続値なので ComboBoxAttachment を使わず、値の受け渡しを自前で書く
    for (int index = 0; index < numGlideChoices; ++index)
        glideBox.box().addItem (glideChoiceNames[static_cast<size_t> (index)], index + 1);

    glideBox.box().onChange = [this] { commitGlideBoxSelection(); };
    glideBox.setBoxWidth (Layout::selectorBoxWidth);
    updateGlideBoxFromParameter();
    harmonyPanel.addAndMakeVisible (glideBox);

    // Character のグループ: Type と Amount
    characterPanel.setUsesTintedFill (true);
    harmonyPanel.addAndMakeVisible (characterPanel);

    characterTypeBox.box().addItem ("Warm", 1);
    characterTypeBox.box().addItem ("Bright", 2);
    characterTypeBox.box().addItem ("Vowel", 3);
    characterTypeBox.box().addItem ("Digital", 4);
    characterTypeBox.attachTo (state, voxchord::ParameterIDs::characterMode);
    characterTypeBox.setBoxWidth (150);
    characterPanel.addAndMakeVisible (characterTypeBox);
    characterPanel.addAndMakeVisible (characterAmountKnob);

    harmonyPanel.addAndMakeVisible (spreadKnob);
    harmonyPanel.addAndMakeVisible (dryWetKnob);
}

// MIDI パネル: 押鍵の音名と鍵盤
void VoxChordAudioProcessorEditor::buildMidi()
{
    const auto& c = electronica::palette();

    midiNotesLabel.setText ("Notes: --", juce::dontSendNotification);
    midiNotesLabel.setJustificationType (juce::Justification::centredLeft);
    midiNotesLabel.setFont (electronica::type::caption());
    midiNotesLabel.setColour (juce::Label::textColourId, c.textPrimary);
    midiNotesLabel.setBorderSize (juce::BorderSize<int> (0));
    midiPanel.addAndMakeVisible (midiNotesLabel);

    midiPanel.addAndMakeVisible (miniKeyboard);

    // 診断の表示
#if JUCE_DEBUG
    configureDebugLabel (pitchDebugLabel, 12.0f);
    configureDebugLabel (midiStatusLabel, 11.0f);
    midiPanel.addAndMakeVisible (pitchDebugLabel);
    midiPanel.addAndMakeVisible (midiStatusLabel);
#endif
}

// Level パネル: 入力と出力 L/R のメーター
void VoxChordAudioProcessorEditor::buildLevel()
{
    inputMeter.setTitle ("Input");
    outputLeftMeter.setTitle ("OutL");
    outputRightMeter.setTitle ("OutR");

    levelPanel.addAndMakeVisible (inputMeter);
    levelPanel.addAndMakeVisible (outputLeftMeter);
    levelPanel.addAndMakeVisible (outputRightMeter);

    // どのメーターをクリックしても CLIP 表示を消す
    for (auto* meter : { &inputMeter, &outputLeftMeter, &outputRightMeter })
        meter->onClick = [this] { processorRef.clearClipFlags(); };
}

#if VoxChord_ENABLE_INSPECTOR
// F12 で inspector の表示を切り替える
bool VoxChordAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::F12Key)
    {
        inspector.setVisible (! inspector.isVisible());
        return true;
    }

    return false;
}
#endif

// 背景と背景の装飾を描く。パネルは自分で描く
void VoxChordAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (electronica::palette().background);
    backdrop.paint (g);
}

// ウィンドウを上からヘッダー、Harmony、下段に分け、下段を MIDI と Level に分ける
void VoxChordAudioProcessorEditor::resized()
{
    backdrop.rebuild (getLocalBounds().toFloat());

    auto area = getLocalBounds().reduced (Metrics::outerMargin);

    const auto headerBounds = area.removeFromTop (Layout::headerHeight);
    area.removeFromTop (Metrics::panelGap);
    auto bottomBounds = area.removeFromBottom (Layout::bottomHeight);
    area.removeFromBottom (Metrics::panelGap);
    const auto harmonyBounds = area;

    const auto levelBounds = bottomBounds.removeFromRight (Layout::levelWidth);
    bottomBounds.removeFromRight (Metrics::panelGap);
    const auto midiBounds = bottomBounds;

    headerPanel.setBounds (headerBounds);
    harmonyPanel.setBounds (harmonyBounds);
    midiPanel.setBounds (midiBounds);
    levelPanel.setBounds (levelBounds);

    // 各パネルの中を配置する
    layoutHeader (headerPanel.contentArea());
    layoutHarmony (harmonyPanel.contentArea());
    layoutMidi (midiPanel.contentArea());
    layoutLevel (levelPanel.contentArea());
}

// ヘッダーの配置
void VoxChordAudioProcessorEditor::layoutHeader (juce::Rectangle<int> panelBounds)
{
    auto area = panelBounds;

    // 列に分ける。左に製品名、右から入力の選択と PANIC、切り替え。残りの幅をゲインに使う
    auto identity = area.removeFromLeft (Layout::identityWidth);
    auto utility = area.removeFromRight (Layout::utilityWidth);
    area.removeFromRight (10);
    auto toggles = area.removeFromRight (Layout::toggleWidth);
    area.removeFromRight (12);
    auto gains = area;

    // 製品名とマークを 1 行に並べ、その下に版数
    {
        const auto titleFont = electronica::type::productName (33.0f);
        const int titleWidth = electronica::type::widthOf (titleFont, "Stolon") + 4;
        identity = identity.withSizeKeepingCentre (identity.getWidth(), 58);
        auto titleRow = identity.removeFromTop (42);
        titleLabel.setBounds (titleRow.removeFromLeft (titleWidth));
        titleRow.removeFromLeft (10);
        glyph.setBounds (titleRow.removeFromLeft (Layout::glyphWidth)
                             .withSizeKeepingCentre (Layout::glyphWidth, Layout::glyphHeight));
        versionLabel.setBounds (identity.removeFromTop (16).withTrimmedLeft (2));
    }

    // 残りの 3 列はどれも 2 行で、上下中央に置く
    {
        const auto rowsHeight = Layout::headerRowHeight * 2 + 8;
        auto rows = gains.withSizeKeepingCentre (gains.getWidth(), rowsHeight);
        inputGainSlider.setBounds (rows.removeFromTop (Layout::headerRowHeight));
        rows.removeFromTop (8);
        outputSlider.setBounds (rows.removeFromTop (Layout::headerRowHeight));
    }

    {
        const auto rowsHeight = Layout::headerRowHeight * 2 + 8;
        auto rows = toggles.withSizeKeepingCentre (toggles.getWidth(), rowsHeight);
        auto top = rows.removeFromTop (Layout::headerRowHeight);
        rows.removeFromTop (8);
        auto bottom = rows.removeFromTop (Layout::headerRowHeight);

        leadTuneButton.setBounds (top.removeFromLeft (leadTuneButton.intrinsicWidth (Layout::headerRowHeight)));
        monoOutputButton.setBounds (bottom.removeFromLeft (monoOutputButton.intrinsicWidth (Layout::headerRowHeight)));
    }

    {
        const auto rowsHeight = Layout::headerRowHeight * 2 + 8;
        auto rows = utility.withSizeKeepingCentre (utility.getWidth(), rowsHeight);
        inputSourceBox.setCaptionWidth (44);
        inputSourceBox.setBoxWidth (Layout::utilityWidth - 44);
        inputSourceBox.setBounds (rows.removeFromTop (Layout::headerRowHeight));
        rows.removeFromTop (8);
        panicButton.setBounds (rows.removeFromTop (Layout::headerRowHeight).removeFromRight (Layout::utilityWidth - 44));
    }
}

// Harmony パネルの配置。4 列を左から並べ、余った幅を 3 つの間隔に等分する
void VoxChordAudioProcessorEditor::layoutHarmony (juce::Rectangle<int> panelBounds)
{
    auto row = panelBounds.withSizeKeepingCentre (panelBounds.getWidth(), Layout::knobRowHeight);

    const int slack = row.getWidth() - (Layout::selectorColumnWidth + Layout::characterWidth
                                        + Layout::spreadWidth + Layout::dryWetWidth);
    const int gap = juce::jmax (0, slack / 3);

    auto selectors = row.removeFromLeft (Layout::selectorColumnWidth);
    row.removeFromLeft (gap);
    const auto character = row.removeFromLeft (Layout::characterWidth);
    row.removeFromLeft (gap);
    const auto spread = row.removeFromLeft (Layout::spreadWidth);
    row.removeFromLeft (gap);
    const auto dryWet = row.removeFromLeft (Layout::dryWetWidth);

    // Voices と Glide を縦に重ねる
    {
        constexpr int selectorHeight = 50;
        auto stack = selectors.withSizeKeepingCentre (selectors.getWidth(), selectorHeight * 2 + 20);
        voiceCountBox.setBounds (stack.removeFromTop (selectorHeight));
        stack.removeFromTop (20);
        glideBox.setBounds (stack.removeFromTop (selectorHeight));
    }

    // Character のグループの中は上に Type、下に Amount
    characterPanel.setBounds (character);
    {
        auto content = characterPanel.contentArea();
        characterTypeBox.setBounds (content.removeFromTop (Metrics::controlHeight));
        content.removeFromTop (6);
        characterAmountKnob.setBounds (content);
    }

    spreadKnob.setBounds (spread);
    dryWetKnob.setBounds (dryWet);
}

// MIDI パネルの配置
void VoxChordAudioProcessorEditor::layoutMidi (juce::Rectangle<int> panelBounds)
{
    auto area = panelBounds;

#if JUCE_DEBUG
    // Debug ビルドだけ、ピッチの診断を一番上に、MIDI 入力の数を一番下に置く
    pitchDebugLabel.setBounds (area.removeFromTop (18));
    area.removeFromTop (4);
    midiStatusLabel.setBounds (area.removeFromBottom (16));
    area.removeFromBottom (4);
#endif

    // 音名の行の下は全部鍵盤
    midiNotesLabel.setBounds (area.removeFromTop (Metrics::captionHeight));
    area.removeFromTop (6);
    miniKeyboard.setBounds (area);
}

// Level パネルの配置。3 本のメーターを中央にまとめ、入力と出力の間を広めに空ける
void VoxChordAudioProcessorEditor::layoutLevel (juce::Rectangle<int> panelBounds)
{
    constexpr int meterWidth = 64;
    constexpr int inputGap = 18;  // 入力と出力 L の間
    constexpr int outputGap = 8;  // 出力 L と R の間

    const auto groupWidth = meterWidth * 3 + inputGap + outputGap;
    auto row = panelBounds.withSizeKeepingCentre (juce::jmin (panelBounds.getWidth(), groupWidth),
                                                  panelBounds.getHeight());

    inputMeter.setBounds (row.removeFromLeft (meterWidth));
    row.removeFromLeft (inputGap);
    outputLeftMeter.setBounds (row.removeFromLeft (meterWidth));
    row.removeFromLeft (outputGap);
    outputRightMeter.setBounds (row.removeFromLeft (meterWidth));
}

// 30 Hz で表示を更新する
void VoxChordAudioProcessorEditor::timerCallback()
{
    updateMidiState();
    updateMeters();
    updateStatusText();
    updateGlideBoxFromParameter();

    // 数値の欄
    inputGainSlider.refresh();
    outputSlider.refresh();
    characterAmountKnob.refresh();
    spreadKnob.refresh();
    dryWetKnob.refresh();
}

// 押鍵の音名と鍵盤を更新する
void VoxChordAudioProcessorEditor::updateMidiState()
{
    const auto notes = processorRef.getActiveMidiNotes();
    auto text = juce::String ("Notes: ");
    auto anyNotes = false;

    for (const auto note : notes)
    {
        if (note < 0)
            continue;

        if (anyNotes)
            text += " ";

        text += juce::MidiMessage::getMidiNoteName (note, true, true, 3);
        anyNotes = true;
    }

    if (! anyNotes)
        text += "--";

    midiNotesLabel.setText (text, juce::dontSendNotification);
    miniKeyboard.setActiveNotes (notes.data(), static_cast<int> (notes.size()));
}

// メーターを更新する。Mono Out のときは出力の 2 本とも Mono と表示する
void VoxChordAudioProcessorEditor::updateMeters()
{
    const auto& meters = processorRef.getLevelMeterState();
    const bool mono = processorRef.getMonoOutputEnabled();

    inputMeter.setLevel (meters.getInputPeak(), meters.getInputClipped());
    outputLeftMeter.setTitle (mono ? "Mono" : "OutL");
    outputRightMeter.setTitle (mono ? "Mono" : "OutR");
    outputLeftMeter.setLevel (meters.getOutputLeftPeak(), meters.getOutputLeftClipped());
    outputRightMeter.setLevel (meters.getOutputRightPeak(), meters.getOutputRightClipped());
}

// 診断の表示を更新する。Release ビルドでは何もしない
void VoxChordAudioProcessorEditor::updateStatusText()
{
#if JUCE_DEBUG
    const auto midiDiagnostics = processorRef.getMidiDiagnostics();
    const auto pitchState = processorRef.getPitchState();
    auto* tuneRaw = processorRef.getValueTreeState().getRawParameterValue (voxchord::ParameterIDs::tune);
    jassert (tuneRaw != nullptr);
    const float tuneValue = tuneRaw->load (std::memory_order_relaxed);

    pitchDebugLabel.setText (juce::String (processorRef.isPsolaEnabledForUi() ? "[PSOLA] " : "[WIN] ")
                                 + formatD1LowPitchDiagnostics (pitchState)
                                 + "  ||  " + formatLeadRetuneDiagnostics (pitchState, tuneValue),
                             juce::dontSendNotification);

    midiStatusLabel.setText ("MIDI In: blocks " + juce::String (midiDiagnostics.processBlockCount)
                                 + " | last " + juce::String (midiDiagnostics.lastBlockEventCount)
                                 + " | total " + juce::String (midiDiagnostics.totalEventCount)
                                 + " | nonempty " + juce::String (midiDiagnostics.nonEmptyBlockCount)
                                 + " | last event " + midiActivityToString (midiDiagnostics.lastActivity),
                             juce::dontSendNotification);
#endif
}

// Glide のボックスで選んだ段階をパラメータに書き込む
void VoxChordAudioProcessorEditor::commitGlideBoxSelection()
{
    const int index = glideBox.box().getSelectedId() - 1;

    if (index < 0 || index >= numGlideChoices)
        return;

    if (auto* parameter = processorRef.getValueTreeState().getParameter (voxchord::ParameterIDs::glide))
    {
        const float normalised = parameter->convertTo0to1 (glideChoiceValues[static_cast<size_t> (index)]);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (normalised);
        parameter->endChangeGesture();
    }
}

// Glide のボックスにパラメータに最も近い段階を表示する。パラメータには書き戻さない
void VoxChordAudioProcessorEditor::updateGlideBoxFromParameter()
{
    auto* raw = processorRef.getValueTreeState().getRawParameterValue (voxchord::ParameterIDs::glide);
    jassert (raw != nullptr);

    const float value = raw->load (std::memory_order_relaxed);
    int nearest = 0;
    float smallestDistance = std::abs (value - glideChoiceValues[0]);

    for (int index = 1; index < numGlideChoices; ++index)
    {
        const float distance = std::abs (value - glideChoiceValues[static_cast<size_t> (index)]);

        if (distance < smallestDistance)
        {
            smallestDistance = distance;
            nearest = index;
        }
    }

    if (glideBox.box().getSelectedId() != nearest + 1)
        glideBox.box().setSelectedId (nearest + 1, juce::dontSendNotification);
}
