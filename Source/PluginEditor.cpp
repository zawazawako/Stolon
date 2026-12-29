#include "PluginEditor.h"

#include <cmath>

#include "UI/Stolon/StolonGlyph.h"
#include "UI/Stolon/StolonLayout.h"

namespace
{
    using Layout = voxchord::StolonLayout;
    using Metrics = electronica::Metrics;
    using electronica::ValueFormat;
    namespace type = electronica::type;

    // MIDI の題の行のうち、押鍵の音名を描く範囲
    constexpr int titleRowHeight = 20;
    const juce::Rectangle<int> notesArea { Layout::notesLeft, Layout::midiTitle - 14,
                                           Layout::meterLeft - Layout::pad - Layout::notesLeft, titleRowHeight };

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

    // 診断: Lead Tune の状態を 1 行にする。
    // 追従時間、平滑化していない tunePitchHz と確定ピッチとの差、tunePitchHz に最も近い半音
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

            if (state.correctionInputPitchHz > 0.0f)
                divergence = juce::String (1200.0f * std::log2 (state.tunePitchHz / state.correctionInputPitchHz), 0) + "c";
        }

        return "Retune " + juce::String (settleMs, 0) + "ms  Tune "
             + (state.tunePitchHz > 0.0f ? juce::String (state.tunePitchHz, 1) + "Hz" : juce::String ("--"))
             + " (" + divergence + " vs corr)  Lead" + juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92")) + targetNote;
    }
#endif
}

VoxChordAudioProcessorEditor::VoxChordAudioProcessorEditor (VoxChordAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p),
      inputGainSlider (p.getValueTreeState(), voxchord::ParameterIDs::inputGainDb, "Input"),
      outputSlider (p.getValueTreeState(), voxchord::ParameterIDs::outputLevel, "Output"),
      voiceCells ({ "Single", "Poly" }, "Mode"),
      glideCells ({ "None", "Weak", "Strong" }, "Glide"),
      characterCells ({ "Warm", "Bright", "Vowel", "Digital" }, "Character"),
      characterAmountKnob (p.getValueTreeState(), voxchord::ParameterIDs::character, "Character Amount",
                           ValueFormat::percent),
      spreadKnob (p.getValueTreeState(), voxchord::ParameterIDs::spread, "Spread", ValueFormat::percent),
      dryWetKnob (p.getValueTreeState(), voxchord::ParameterIDs::dryWet, "Dry/Wet", ValueFormat::percent)
{
    setLookAndFeel (&lookAndFeel);
    setOpaque (true);

#if VoxChord_ENABLE_INSPECTOR
    setWantsKeyboardFocus (true); // F12 で melatonin inspector を切り替えるのでキー入力を受け取る
#endif

    backdrop.drawContent = drawStaticContent;

    buildHeader();
    buildHarmony();
    addAndMakeVisible (miniKeyboard);
    buildMeters();

    // Tab の順番は、部品を加えた順にする
    for (int index = 0; index < getNumChildComponents(); ++index)
        getChildComponent (index)->setExplicitFocusOrder (index + 1);

    setSize (Layout::windowWidth, Layout::windowHeight);
    timerCallback();
    startTimerHz (30); // 表示の更新
}

VoxChordAudioProcessorEditor::~VoxChordAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// ヘッダー: ゲイン、入力の選択、Auto Tune と Mono Out、Panic。製品色は使わず無彩色にする
void VoxChordAudioProcessorEditor::buildHeader()
{
    const auto& c = electronica::palette();
    auto& state = processorRef.getValueTreeState();

    inputGainSlider.setAccentColour (c.utility);
    outputSlider.setAccentColour (c.utility);
    addAndMakeVisible (inputGainSlider);

    inputSourceBox.box().addItem ("Auto", 1);
    inputSourceBox.box().addItem ("Input 1", 2);
    inputSourceBox.box().addItem ("Input 2", 3);
    inputSourceBox.box().addItem ("Mix 1+2", 4);
    inputSourceBox.attachTo (state, voxchord::ParameterIDs::inputSource);
    // VST3 では入力の割り当てはホストが決めるので隠す
    addChildComponent (inputSourceBox);
    inputSourceBox.setVisible (processorRef.usesInputSourceSelection());

    addAndMakeVisible (outputSlider);

    // オンオフの切り替え。ハーモニーは常に PSOLA なのでエンジンの選択はない
    leadTuneButton.attachTo (state, voxchord::ParameterIDs::leadTuneEnabled);
    monoOutputButton.attachTo (state, voxchord::ParameterIDs::monoOutputEnabled);

    for (auto* toggle : { &leadTuneButton, &monoOutputButton })
    {
        toggle->setAccentColours (c.utility, c.utilityFill);
        addAndMakeVisible (toggle);
    }

    // 全体をリセットし Clip の表示を消す
    panicButton.onClick = [this]
    {
        processorRef.panic();
        processorRef.clearClipFlags();
    };
    addAndMakeVisible (panicButton);
}

// Harmony: Voices、Glide、Character の種類、3 つのノブ
void VoxChordAudioProcessorEditor::buildHarmony()
{
    auto& state = processorRef.getValueTreeState();

    // voiceMode:パラメータ → UI
    auto* voiceParam = state.getParameter (voxchord::ParameterIDs::voiceCount);
    jassert (voiceParam != nullptr);

    if (voiceParam != nullptr)
    {
        voiceModeAttachment = std::make_unique<juce::ParameterAttachment> (
            *voiceParam,
            [this] (float value) { voiceCells.setSelectedIndex (juce::roundToInt (value) <= 1 ? 0 : 1); });
        voiceModeAttachment->sendInitialUpdate();
    }

    // voiceMode:UI → パラメータ
    voiceCells.onChoose = [this] (int index)
    {
        if (voiceModeAttachment != nullptr)
            voiceModeAttachment->setValueAsCompleteGesture (
                index == 0 ? 1.0f : static_cast<float> (voxchord::MidiVoiceState::maxVoices));
    };
    characterCells.attachTo (state, voxchord::ParameterIDs::characterMode);
    // glide は 0..1 の連続値で、画面では 3 段階から選ぶ。オートメーションで間の値が来たら最も近い段階を表示する
    glideCells.attachTo (state, voxchord::ParameterIDs::glide, { 0.0f, 0.15f, 0.50f });

    addAndMakeVisible (voiceCells);
    addAndMakeVisible (glideCells);
    addAndMakeVisible (characterCells);
    addAndMakeVisible (characterAmountKnob);
    addAndMakeVisible (spreadKnob);
    addAndMakeVisible (dryWetKnob);
}

// メーター。クリックすると Clip の表示を消す
void VoxChordAudioProcessorEditor::buildMeters()
{
    levelMeters.onClick = [this] { processorRef.clearClipFlags(); };
    addAndMakeVisible (levelMeters);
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

// 区切り線、区画の題、製品名、版数、マーク
void VoxChordAudioProcessorEditor::drawStaticContent (juce::Graphics& g)
{
    const auto& c = electronica::palette();

    g.setColour (c.line);
    g.fillRect (0, Layout::headerBottom, Layout::windowWidth, 1);
    g.fillRect (Layout::meterLeft, Layout::headerBottom + 1, 1, Layout::windowHeight - (Layout::headerBottom + 1));
    g.fillRect (0, Layout::midiTop, Layout::meterLeft, 1);

    g.setColour (c.ink);
    type::draw (g, type::light (25.0f, -0.025f), "Stolon", Layout::pad, 37);
    type::draw (g, type::medium (13.0f), "Harmony", Layout::pad, Layout::headerBottom + 26);
    type::draw (g, type::medium (13.0f), "MIDI", Layout::pad, Layout::midiTitle);
    g.setColour (c.sub);
    type::draw (g, type::regular (10.5f), juce::String ("v") + JucePlugin_VersionString, Layout::pad + 1, 52);

    voxchord::drawStolonGlyph (g, { Layout::pad + 75.0f, 19.0f });
}

// 背景と、変わる文字を描く。ほかは各部品が描く
void VoxChordAudioProcessorEditor::paint (juce::Graphics& g)
{
    backdrop.paint (g, getLocalBounds());

    g.setColour (electronica::palette().sub);
    type::draw (g, notesFont, notesText, Layout::notesLeft, Layout::midiTitle);

#if JUCE_DEBUG
    constexpr auto right = juce::Justification::right;
    constexpr float debugRight = Layout::meterLeft - Layout::pad;
    type::draw (g, debugFont, pitchDebugText, debugRight, Layout::midiTop + 14, right);
    type::draw (g, debugFont, midiDebugText, debugRight, Layout::midiTop + 27, right);
#endif
}

void VoxChordAudioProcessorEditor::resized()
{
    // ヘッダー。入力の選択を隠すときは、その分だけスライダーを伸ばす
    const bool showsSource = inputSourceBox.isVisible();
    const int gainWidth = showsSource ? Layout::gainWidth
                                      : (Layout::gainRight - Layout::gainLeft - Layout::gainGap) / 2;
    inputGainSlider.placeAt (Layout::gainLeft, Layout::headerRow, gainWidth);
    inputSourceBox.placeAt (Layout::gainLeft + Layout::gainWidth + Layout::gainGap, Layout::headerRow,
                            Layout::sourceWidth);
    outputSlider.placeAt (Layout::gainRight - gainWidth, Layout::headerRow, gainWidth);

    leadTuneButton.setBounds (Layout::autoTuneLeft, Layout::headerRow + 3, Layout::autoTuneWidth, Metrics::cellHeight);
    monoOutputButton.setBounds (Layout::monoOutLeft, Layout::headerRow + 3, Layout::monoOutWidth, Metrics::cellHeight);
    panicButton.setBounds (Layout::meterLeft + (Metrics::meterWidth - Layout::panicWidth) / 2,
                           (Layout::headerBottom - Layout::panicHeight) / 2, Layout::panicWidth, Layout::panicHeight);

    // Harmony
    int y = Layout::choicesTop;

    for (auto* cells : { &voiceCells, &glideCells, &characterCells })
    {
        cells->setBounds (juce::Rectangle<int> { Layout::pad, y, Layout::choicesWidth, Metrics::cellHeight }
                              .withTop (y - electronica::ChoiceCells::captionHeight));
        y += Layout::choicesStep;
    }

    characterAmountKnob.placeAt ({ Layout::knobX[0], Layout::knobY }, Metrics::largeDial);
    spreadKnob.placeAt ({ Layout::knobX[1], Layout::knobY }, Metrics::largeDial);
    dryWetKnob.placeAt ({ Layout::knobX[2], Layout::knobY }, Metrics::largeDial);

    // MIDI とメーター
    miniKeyboard.setBounds (Layout::pad, Layout::keyboardTop, Layout::meterLeft - Layout::pad * 2,
                            Layout::keyboardHeight + voxchord::MiniKeyboard::labelHeight);
    levelMeters.setBounds (Layout::meterLeft, Layout::headerBottom, Metrics::meterWidth,
                           Layout::windowHeight - Layout::headerBottom);
}

// 30 Hz で表示を更新する
void VoxChordAudioProcessorEditor::timerCallback()
{
    updateMidiState();
    updateMeters();

#if JUCE_DEBUG
    updateDebugText();
#endif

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
    juce::StringArray names;

    for (const auto note : notes)
        if (note >= 0)
            names.add (juce::MidiMessage::getMidiNoteName (note, true, true, 3));

    const auto text = names.isEmpty() ? juce::String ("--") : names.joinIntoString (" ");

    if (text != notesText)
    {
        notesText = text;
        repaint (notesArea);
    }

    miniKeyboard.setActiveNotes (notes.data(), static_cast<int> (notes.size()));
}

void VoxChordAudioProcessorEditor::updateMeters()
{
    const auto& meters = processorRef.getLevelMeterState();

    levelMeters.setMono (processorRef.getMonoOutputEnabled());
    levelMeters.setInput (meters.getInputPeak(), meters.getInputClipped());
    levelMeters.setOutput (meters.getOutputLeftPeak(), meters.getOutputRightPeak(),
                           meters.getOutputLeftClipped() || meters.getOutputRightClipped());
}

#if JUCE_DEBUG
// 診断の表示を更新する
void VoxChordAudioProcessorEditor::updateDebugText()
{
    const auto midiDiagnostics = processorRef.getMidiDiagnostics();
    const auto pitchState = processorRef.getPitchState();
    auto* tuneRaw = processorRef.getValueTreeState().getRawParameterValue (voxchord::ParameterIDs::tune);
    jassert (tuneRaw != nullptr);
    const float tuneValue = tuneRaw->load (std::memory_order_relaxed);

    auto pitchText = formatLeadRetuneDiagnostics (pitchState, tuneValue);
    auto midiText = "MIDI In: blocks " + juce::String (midiDiagnostics.processBlockCount)
                  + " | last " + juce::String (midiDiagnostics.lastBlockEventCount)
                  + " | total " + juce::String (midiDiagnostics.totalEventCount)
                  + " | nonempty " + juce::String (midiDiagnostics.nonEmptyBlockCount)
                  + " | last event " + midiActivityToString (midiDiagnostics.lastActivity);

    // 文字が変わったときだけ描き直す
    if (pitchText == pitchDebugText && midiText == midiDebugText)
        return;

    pitchDebugText = std::move (pitchText);
    midiDebugText = std::move (midiText);
    repaint (notesArea.withTop (Layout::midiTop + 1).withHeight (30));
}
#endif
