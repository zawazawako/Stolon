#include "PluginEditor.h"

#include <cmath>

namespace
{
    using Layout = voxchord::StolonLayout;
    using Metrics = electronica::Metrics;

    // Glide is presented as three named settings. The `glide` parameter itself
    // stays a continuous 0..1 float, so these are just the values the dropdown
    // writes; anything else (e.g. host automation) snaps to the nearest entry.
    constexpr int numGlideChoices = 3;
    constexpr float glideChoiceValues[numGlideChoices] = { 0.0f, 0.15f, 0.50f };
    const juce::String glideChoiceNames[numGlideChoices] = { "None", "Weak", "Strong" };

#if JUCE_DEBUG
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

    juce::String formatD1LowPitchDiagnostics (const voxchord::PitchState& state)
    {
        const auto noteName = state.representativeVoiceMidiNote >= 0
                                  ? juce::MidiMessage::getMidiNoteName (state.representativeVoiceMidiNote, true, true, 3)
                                  : juce::String ("--");
        const auto wetHzText = state.wetZeroCrossingHz > 0.0f
                                   ? juce::String (state.wetZeroCrossingHz, 1) + "Hz"
                                   : juce::String ("--");

        // Front-load the three key shifter indicators (Ratio / Per/Win / Wet) so
        // they stay visible even if the line is width-clipped.
        return "D1  Ratio " + juce::String (state.representativePitchRatioRaw, 3)
             + juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x92")) + juce::String (state.representativePitchRatioClamped, 3)
             + "  |  Per/Win " + juce::String (state.outputPeriodToWindowRatio, 2)
             + "  |  Wet " + wetHzText
             + " (" + juce::String (state.wetZeroCrossingCentsDeviation, 0) + "c)"
             + "  |  " + noteName
             + "  Grain " + juce::String (state.representativeGrainWindowSamples) + "smp"
             + "  Clamp#" + juce::String (state.ratioClampHitCount);
    }

    juce::String formatLeadRetuneDiagnostics (const voxchord::PitchState& state, float tune)
    {
        // Retune (Lead Tune) diagnostics: effective snap time, the un-smoothed
        // tune pitch and its divergence from the display pitch, and the lead's
        // chromatic target note (directions/0708_9.md item 4).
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
    setWantsKeyboardFocus (true); // F12 toggles the melatonin inspector (Debug only)
#endif

    addAndMakeVisible (headerPanel);
    addAndMakeVisible (harmonyPanel);
    addAndMakeVisible (midiPanel);
    addAndMakeVisible (levelPanel);

    buildHeader();
    buildHarmony();
    buildMidi();
    buildLevel();

    setSize (Layout::windowWidth, Layout::windowHeight);
    startTimerHz (30);
}

VoxChordAudioProcessorEditor::~VoxChordAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void VoxChordAudioProcessorEditor::buildHeader()
{
    const auto& c = electronica::palette();
    auto& state = processorRef.getValueTreeState();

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

    inputGainSlider.setCaptionWidth (Layout::gainCaptionWidth);
    inputGainSlider.setValueWidth (Layout::gainValueWidth);
    outputSlider.setCaptionWidth (Layout::gainCaptionWidth);
    outputSlider.setValueWidth (Layout::gainValueWidth);
    headerPanel.addAndMakeVisible (inputGainSlider);
    headerPanel.addAndMakeVisible (outputSlider);

    leadTuneButton.attachTo (state, voxchord::ParameterIDs::leadTuneEnabled);
    monoOutputButton.attachTo (state, voxchord::ParameterIDs::monoOutputEnabled);
    // Engine selector: on = High Quality (PSOLA), off = Classic window shifter.
    psolaButton.attachTo (state, voxchord::ParameterIDs::psolaEnabled);
    headerPanel.addAndMakeVisible (leadTuneButton);
    headerPanel.addAndMakeVisible (monoOutputButton);
    headerPanel.addAndMakeVisible (psolaButton);

    inputSourceBox.box().addItem ("Auto", 1);
    inputSourceBox.box().addItem ("Input 1", 2);
    inputSourceBox.box().addItem ("Input 2", 3);
    inputSourceBox.box().addItem ("Mix 1+2", 4);
    inputSourceBox.attachTo (state, voxchord::ParameterIDs::inputSource);
    headerPanel.addAndMakeVisible (inputSourceBox);
    // In a host format the host routes the vocal input and the DSP always reads
    // ch0/L, so the selector would do nothing. Hide it and leave its slot empty;
    // PANIC keeps its position (layoutHeader is unchanged).
    inputSourceBox.setVisible (processorRef.usesInputSourceSelection());

    // PANIC is an emergency control, so it is the one place a warm colour is
    // used - a muted red-brown, not an alarm red (design spec section 8.5).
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

void VoxChordAudioProcessorEditor::buildHarmony()
{
    auto& state = processorRef.getValueTreeState();

    for (auto voices = 1; voices <= 8; ++voices)
        voiceCountBox.box().addItem (juce::String (voices), voices);

    voiceCountBox.attachTo (state, voxchord::ParameterIDs::voiceCount);
    voiceCountBox.setBoxWidth (Layout::selectorBoxWidth);
    harmonyPanel.addAndMakeVisible (voiceCountBox);

    for (auto index = 0; index < numGlideChoices; ++index)
        glideBox.box().addItem (glideChoiceNames[static_cast<size_t> (index)], index + 1);

    // `glide` stays a continuous 0..1 parameter (ID compatibility), so the box
    // is synced by hand instead of through a ComboBoxAttachment.
    glideBox.box().onChange = [this] { commitGlideBoxSelection(); };
    glideBox.setBoxWidth (Layout::selectorBoxWidth);
    updateGlideBoxFromParameter();
    harmonyPanel.addAndMakeVisible (glideBox);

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

#if JUCE_DEBUG
    configureDebugLabel (pitchDebugLabel, 12.0f);
    configureDebugLabel (midiStatusLabel, 11.0f);
    midiPanel.addAndMakeVisible (pitchDebugLabel);
    midiPanel.addAndMakeVisible (midiStatusLabel);
#endif
}

void VoxChordAudioProcessorEditor::buildLevel()
{
    inputMeter.setTitle ("Input");
    outputLeftMeter.setTitle ("OutL");
    outputRightMeter.setTitle ("OutR");

    levelPanel.addAndMakeVisible (inputMeter);
    levelPanel.addAndMakeVisible (outputLeftMeter);
    levelPanel.addAndMakeVisible (outputRightMeter);

    // Clicking any meter clears the latched clip indicators.
    for (auto* meter : { &inputMeter, &outputLeftMeter, &outputRightMeter })
        meter->onClick = [this] { processorRef.clearClipFlags(); };
}

#if VoxChord_ENABLE_INSPECTOR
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

void VoxChordAudioProcessorEditor::paint (juce::Graphics& g)
{
    // The panels paint themselves; the editor owns only the ground and the
    // faint decoration behind it, both of which are pre-built in resized().
    g.fillAll (electronica::palette().background);
    backdrop.paint (g);
}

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

    layoutHeader (headerPanel.contentArea());
    layoutHarmony (harmonyPanel.contentArea());
    layoutMidi (midiPanel.contentArea());
    layoutLevel (levelPanel.contentArea());
}

void VoxChordAudioProcessorEditor::layoutHeader (juce::Rectangle<int> panelBounds)
{
    auto area = panelBounds;

    // Identity, then the fixed right-hand columns; the gain block absorbs the
    // remaining width so the header stays balanced at any window size.
    auto identity = area.removeFromLeft (Layout::identityWidth);
    auto utility = area.removeFromRight (Layout::utilityWidth);
    area.removeFromRight (10);
    auto toggles = area.removeFromRight (Layout::toggleWidth);
    area.removeFromRight (12);
    auto gains = area;

    {
        const auto titleFont = electronica::type::productName (33.0f);
        const auto titleWidth = electronica::type::widthOf (titleFont, "Stolon") + 4;
        identity = identity.withSizeKeepingCentre (identity.getWidth(), 58);
        auto titleRow = identity.removeFromTop (42);
        titleLabel.setBounds (titleRow.removeFromLeft (titleWidth));
        titleRow.removeFromLeft (10);
        glyph.setBounds (titleRow.removeFromLeft (Layout::glyphWidth)
                             .withSizeKeepingCentre (Layout::glyphWidth, Layout::glyphHeight));
        versionLabel.setBounds (identity.removeFromTop (16).withTrimmedLeft (2));
    }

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
        bottom.removeFromLeft (10);
        psolaButton.setBounds (bottom.removeFromLeft (psolaButton.intrinsicWidth (Layout::headerRowHeight)));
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

void VoxChordAudioProcessorEditor::layoutHarmony (juce::Rectangle<int> panelBounds)
{
    auto row = panelBounds.withSizeKeepingCentre (panelBounds.getWidth(), Layout::knobRowHeight);

    const auto slack = row.getWidth() - (Layout::selectorColumnWidth + Layout::characterWidth
                                         + Layout::spreadWidth + Layout::dryWetWidth);
    const auto gap = juce::jmax (0, slack / 3);

    auto selectors = row.removeFromLeft (Layout::selectorColumnWidth);
    row.removeFromLeft (gap);
    const auto character = row.removeFromLeft (Layout::characterWidth);
    row.removeFromLeft (gap);
    const auto spread = row.removeFromLeft (Layout::spreadWidth);
    row.removeFromLeft (gap);
    const auto dryWet = row.removeFromLeft (Layout::dryWetWidth);

    {
        constexpr auto selectorHeight = 50;
        auto stack = selectors.withSizeKeepingCentre (selectors.getWidth(), selectorHeight * 2 + 20);
        voiceCountBox.setBounds (stack.removeFromTop (selectorHeight));
        stack.removeFromTop (20);
        glideBox.setBounds (stack.removeFromTop (selectorHeight));
    }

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

void VoxChordAudioProcessorEditor::layoutMidi (juce::Rectangle<int> panelBounds)
{
    auto area = panelBounds;

#if JUCE_DEBUG
    // Debug only: the D1 readout sits above the notes line and the MIDI input
    // counters below the keyboard. Release keeps neither and gives the whole
    // remaining height to the keyboard.
    pitchDebugLabel.setBounds (area.removeFromTop (18));
    area.removeFromTop (4);
    midiStatusLabel.setBounds (area.removeFromBottom (16));
    area.removeFromBottom (4);
#endif

    midiNotesLabel.setBounds (area.removeFromTop (Metrics::captionHeight));
    area.removeFromTop (6);
    miniKeyboard.setBounds (area);
}

void VoxChordAudioProcessorEditor::layoutLevel (juce::Rectangle<int> panelBounds)
{
    constexpr auto meterWidth = 64;
    constexpr auto inputGap = 18;
    constexpr auto outputGap = 8;

    const auto groupWidth = meterWidth * 3 + inputGap + outputGap;
    auto row = panelBounds.withSizeKeepingCentre (juce::jmin (panelBounds.getWidth(), groupWidth),
                                                  panelBounds.getHeight());

    inputMeter.setBounds (row.removeFromLeft (meterWidth));
    row.removeFromLeft (inputGap);
    outputLeftMeter.setBounds (row.removeFromLeft (meterWidth));
    row.removeFromLeft (outputGap);
    outputRightMeter.setBounds (row.removeFromLeft (meterWidth));
}

void VoxChordAudioProcessorEditor::timerCallback()
{
    updateMidiState();
    updateMeters();
    updateStatusText();
    updateGlideBoxFromParameter();

    inputGainSlider.refresh();
    outputSlider.refresh();
    characterAmountKnob.refresh();
    spreadKnob.refresh();
    dryWetKnob.refresh();
}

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

void VoxChordAudioProcessorEditor::updateMeters()
{
    const auto& meters = processorRef.getLevelMeterState();
    const auto mono = processorRef.isMonoOutputEnabledForUi();

    inputMeter.setLevel (meters.getInputPeak(), meters.getInputClipped());
    outputLeftMeter.setTitle (mono ? "Mono" : "OutL");
    outputRightMeter.setTitle (mono ? "Mono" : "OutR");
    outputLeftMeter.setLevel (meters.getOutputLeftPeak(), meters.getOutputLeftClipped());
    outputRightMeter.setLevel (meters.getOutputRightPeak(), meters.getOutputRightClipped());
}

void VoxChordAudioProcessorEditor::updateStatusText()
{
#if JUCE_DEBUG
    const auto activity = processorRef.getMidiActivitySnapshot();
    const auto pitchState = processorRef.getPitchState();
    auto tuneValue = 1.0f;

    if (auto* raw = processorRef.getValueTreeState().getRawParameterValue (voxchord::ParameterIDs::tune))
        tuneValue = raw->load (std::memory_order_relaxed);

    pitchDebugLabel.setText (juce::String (processorRef.isPsolaEnabledForUi() ? "[PSOLA] " : "[WIN] ")
                                 + formatD1LowPitchDiagnostics (pitchState)
                                 + "  ||  " + formatLeadRetuneDiagnostics (pitchState, tuneValue),
                             juce::dontSendNotification);

    const auto midiInputDebug = processorRef.getMidiInputDebugSnapshot();
    midiStatusLabel.setText ("MIDI In: blocks " + juce::String (midiInputDebug.processBlockCounter)
                                 + " | last " + juce::String (midiInputDebug.lastBlockEventCount)
                                 + " | total " + juce::String (midiInputDebug.totalEventCounter)
                                 + " | nonempty " + juce::String (midiInputDebug.nonEmptyBlockCounter)
                                 + " | last event " + midiActivityToString (activity.activity),
                             juce::dontSendNotification);
#endif
}

void VoxChordAudioProcessorEditor::commitGlideBoxSelection()
{
    const auto index = glideBox.box().getSelectedId() - 1;

    if (index < 0 || index >= numGlideChoices)
        return;

    if (auto* parameter = processorRef.getValueTreeState().getParameter (voxchord::ParameterIDs::glide))
    {
        const auto normalised = parameter->convertTo0to1 (glideChoiceValues[static_cast<size_t> (index)]);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (normalised);
        parameter->endChangeGesture();
    }
}

void VoxChordAudioProcessorEditor::updateGlideBoxFromParameter()
{
    auto* raw = processorRef.getValueTreeState().getRawParameterValue (voxchord::ParameterIDs::glide);

    if (raw == nullptr)
        return;

    // Host automation can land between the three presets; show the nearest one
    // without writing back to the parameter.
    const auto value = raw->load (std::memory_order_relaxed);
    auto nearest = 0;
    auto smallestDistance = std::abs (value - glideChoiceValues[0]);

    for (auto index = 1; index < numGlideChoices; ++index)
    {
        const auto distance = std::abs (value - glideChoiceValues[static_cast<size_t> (index)]);

        if (distance < smallestDistance)
        {
            smallestDistance = distance;
            nearest = index;
        }
    }

    if (glideBox.box().getSelectedId() != nearest + 1)
        glideBox.box().setSelectedId (nearest + 1, juce::dontSendNotification);
}
