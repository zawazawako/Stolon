#include "PluginEditor.h"

#include <cerrno>
#include <cmath>
#include <cstdlib>

namespace
{
    constexpr auto showDebugSelfTestSummary = false;
    constexpr auto showDebugPitchRuntimeDetails = false;

    // Glide is presented as three named settings. The `glide` parameter itself
    // stays a continuous 0..1 float, so these are just the values the dropdown
    // writes; anything else (e.g. host automation) snaps to the nearest entry.
    constexpr int numGlideChoices = 3;
    constexpr float glideChoiceValues[numGlideChoices] = { 0.0f, 0.15f, 0.50f };
    const juce::String glideChoiceNames[numGlideChoices] = { "None", "Weak", "Strong" };

    // Palette lives in VoxChordLookAndFeel.h (voxchord::ui); these forwarders
    // keep the many existing call sites in this file unchanged.
    juce::Colour backgroundColour() { return voxchord::ui::background(); }
    juce::Colour panelColour()      { return voxchord::ui::panel(); }
    juce::Colour accentColour()     { return voxchord::ui::accent(); }
    juce::Colour dangerColour()     { return voxchord::ui::danger(); }

    juce::String formatPeak (float gain)
    {
        if (gain <= 0.000001f)
            return "-inf dB";

        return juce::String (juce::Decibels::gainToDecibels (gain), 1) + " dB";
    }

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

    juce::String formatPitchDebug (float pitchHz)
    {
        if (pitchHz <= 0.0f)
            return "Pitch: --";

        return "Pitch: " + juce::String (pitchHz, 1) + " Hz";
    }

    juce::String harmonicCorrectionToString (int mode)
    {
        switch (mode)
        {
            case 2:  return "raw/2";
            case 3:  return "raw/3";
            case -2: return "raw*2";
            case -3: return "raw*3";
            default: break;
        }

        return "none";
    }

    juce::String formatPitchShifterSelfTestModeSummary (const char* label,
                                                        const voxchord::PitchShifterSelfTestModeSummary& summary)
    {
        if (! summary.hasRun)
            return juce::String (label) + ": NOT RUN";

        return juce::String (label) + ": " + juce::String (summary.passed ? "PASS" : "FAIL")
             + " | MaxErr: " + juce::String (summary.maxErrorCents, 2) + " c"
             + " | WorstIn: " + juce::String (summary.worstInputHz, 1) + " Hz"
             + " | Ratio: " + juce::String (summary.worstRatio, 3)
             + " | Actual: " + juce::String (summary.worstActualRatio, 5)
             + " | Meas: " + juce::String (summary.worstMeasuredHz, 2) + " Hz";
    }

#if JUCE_DEBUG
    juce::String formatD1LowPitchDiagnostics (const voxchord::PitchState& state)
    {
        const auto noteName = state.representativeVoiceMidiNote >= 0
                                  ? juce::MidiMessage::getMidiNoteName (state.representativeVoiceMidiNote, true, true, 3)
                                  : juce::String ("--");
        const auto windowPitchText = state.windowPitchHz > 0.0f ? juce::String (state.windowPitchHz, 1) + "Hz" : juce::String ("--");
        const auto wetHzText = state.wetZeroCrossingHz > 0.0f ? juce::String (state.wetZeroCrossingHz, 1) + "Hz" : juce::String ("--");

        // Front-load the three key shifter indicators (Ratio / Per/Win / WetHz)
        // so they stay visible even if the line is width-clipped; secondary
        // fields (Note / Grain / Win / Clamp#) follow.
        juce::ignoreUnused (windowPitchText);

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
#endif

    juce::String formatDetailedPitchDebug (const voxchord::PitchState& state,
                                           const voxchord::PitchShifterSelfTestSummary& selfTestSummary)
    {
#if JUCE_DEBUG
        auto text = juce::String();

        if constexpr (showDebugSelfTestSummary)
        {
            text += "Pitch Shifter SelfTest | "
                  + formatPitchShifterSelfTestModeSummary ("Fixed", selfTestSummary.fixedWindow)
                  + " | "
                  + formatPitchShifterSelfTestModeSummary ("InputSync", selfTestSummary.inputSyncedWindow)
                  + " | ";
        }
        else
        {
            juce::ignoreUnused (selfTestSummary);
        }

        if constexpr (showDebugPitchRuntimeDetails)
        {
            const auto rawText = state.rawPitchHz > 0.0f ? juce::String (state.rawPitchHz, 1) + " Hz" : "--";
            const auto correctedText = state.correctedPitchHz > 0.0f ? juce::String (state.correctedPitchHz, 1) + " Hz" : "--";
            const auto displayText = state.displayStablePitchHz > 0.0f ? juce::String (state.displayStablePitchHz, 1) + " Hz" : "--";
            const auto correctionText = state.correctionInputPitchHz > 0.0f ? juce::String (state.correctionInputPitchHz, 1) + " Hz" : "--";

            text += "RMS: " + juce::String (state.inputRmsDb, 1) + " dB"
                 + " | Raw: " + rawText
                 + " | Corr: " + correctedText
                 + " | Disp: " + displayText
                 + " | RatioIn: " + correctionText
                 + " | Conf: " + juce::String (state.confidence, 2)
                 + " | Voiced: " + juce::String (state.voiced ? "yes" : "no")
                 + " | Fix: " + harmonicCorrectionToString (state.harmonicCorrectionMode)
                 + " | RatioSmooth: " + juce::String (state.ratioSmoothingCoefficient, 2)
                 + " | ";
        }
        else
        {
            juce::ignoreUnused (state.inputRmsDb,
                                state.rawPitchHz,
                                state.correctedPitchHz,
                                state.displayStablePitchHz,
                                state.correctionInputPitchHz,
                                state.confidence,
                                state.voiced,
                                state.harmonicCorrectionMode,
                                state.ratioSmoothingCoefficient);
        }

        juce::ignoreUnused (state.characterModeRaw,
                            state.characterModeSanitized,
                            state.characterAmountRaw,
                            state.characterAmountSmoothed,
                            state.characterDeltaRms,
                            state.characterDeltaPeak,
                            state.characterDeltaRatioDb);

        return text.isNotEmpty() ? text : juce::String ("Stolon v") + JucePlugin_VersionString;
#else
        juce::ignoreUnused (state, selfTestSummary);
        return juce::String ("Stolon v") + JucePlugin_VersionString;
#endif
    }

    void configureStatusLabel (juce::Label& label, const juce::String& text, juce::Justification justification)
    {
        label.setText (text, juce::dontSendNotification);
        label.setJustificationType (justification);
        label.setColour (juce::Label::textColourId, juce::Colours::white);
        label.setColour (juce::Label::backgroundColourId, panelColour());
    }
}

void VoxChordAudioProcessorEditor::VerticalMeter::setTitle (const juce::String& newTitle)
{
    title = newTitle;
    repaint();
}

float VoxChordAudioProcessorEditor::VerticalMeter::normalizedFor (float linearPeak) noexcept
{
    const auto db = juce::Decibels::gainToDecibels (linearPeak, floorDb);
    return juce::jmap (juce::jlimit (floorDb, 0.0f, db), floorDb, 0.0f, 0.0f, 1.0f);
}

void VoxChordAudioProcessorEditor::VerticalMeter::setLevel (float newPeak, bool isClipped)
{
    peak = juce::jlimit (0.0f, 1.5f, newPeak);
    clipped = isClipped;

    const auto target = normalizedFor (peak);

    // Instant attack so transients are never under-read; smooth release so the
    // bar reads as a level rather than a flicker.
    displayLevel = target > displayLevel
                       ? target
                       : displayLevel + (target - displayLevel) * releaseCoefficient;

    if (target >= peakHold)
    {
        peakHold = target;
        peakHoldFrames = peakHoldFrameCount;
    }
    else if (peakHoldFrames > 0)
    {
        --peakHoldFrames;
    }
    else
    {
        peakHold = juce::jmax (displayLevel, peakHold - peakHoldDecayPerFrame);
    }

    repaint();
}

void VoxChordAudioProcessorEditor::VerticalMeter::mouseDown (const juce::MouseEvent&)
{
    if (onClick != nullptr)
        onClick();
}

void VoxChordAudioProcessorEditor::VerticalMeter::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    const auto labelArea = bounds.removeFromTop (20.0f);
    const auto valueArea = bounds.removeFromBottom (18.0f);
    const auto meterArea = bounds.reduced (5.0f, 3.0f);

    g.setColour (juce::Colour::fromRGB (200, 211, 214));
    g.setFont (juce::FontOptions { 13.5f, juce::Font::bold });
    g.drawFittedText (title, labelArea.toNearestInt(), juce::Justification::centred, 1);

    // Recessed meter well (inner shadow = sunken display area).
    juce::Path wellPath;
    wellPath.addRoundedRectangle (meterArea, 5.0f);
    g.setColour (voxchord::ui::well());
    g.fillPath (wellPath);
    wellShadow.render (g, wellPath);

    const auto yForNormalized = [&meterArea] (float value)
    {
        return meterArea.getBottom() - meterArea.getHeight() * juce::jlimit (0.0f, 1.0f, value);
    };

    for (auto markDb : { 0.0f, -6.0f, -12.0f, -24.0f, -48.0f })
    {
        const auto y = juce::jmap (markDb, floorDb, 0.0f, meterArea.getBottom(), meterArea.getY());
        g.setColour (juce::Colour::fromRGB (68, 77, 82).withAlpha (markDb >= -12.0f ? 0.95f : 0.6f));
        g.drawHorizontalLine (juce::roundToInt (y), meterArea.getX(), meterArea.getRight());
    }

    // Level-mapped gradient (green -> amber -> red) spanning the whole meter, so
    // a given height always has the same colour regardless of the current level.
    const auto fillHeight = meterArea.getHeight() * displayLevel;

    if (fillHeight > 1.0f)
    {
        juce::ColourGradient gradient (accentColour(),
                                       meterArea.getX(),
                                       meterArea.getBottom(),
                                       dangerColour(),
                                       meterArea.getX(),
                                       meterArea.getY(),
                                       false);
        // Stops chosen so the bar stays green up to about -15 dB, turns amber
        // around -8 dB and reaches red only at 0 dB.
        gradient.addColour (0.75, juce::Colour::fromRGB (223, 234, 150));
        gradient.addColour (0.88, juce::Colour::fromRGB (238, 196, 96));

        const auto fill = meterArea.withY (meterArea.getBottom() - fillHeight).withHeight (fillHeight);
        g.setGradientFill (gradient);
        g.saveState();
        g.reduceClipRegion (fill.toNearestInt());
        g.fillRoundedRectangle (meterArea, 5.0f);
        g.restoreState();
    }

    if (peakHold > 0.001f)
    {
        const auto y = yForNormalized (peakHold);
        g.setColour (juce::Colour::fromRGB (235, 244, 246).withAlpha (0.85f));
        g.fillRect (meterArea.getX() + 1.0f, y - 1.0f, meterArea.getWidth() - 2.0f, 2.0f);
    }

    if (clipped)
    {
        g.setColour (dangerColour());
        g.fillRoundedRectangle (meterArea.withHeight (5.0f), 2.0f);
    }

    // Hairline frame normally; the accent/danger colour is reserved for the
    // clip state so it reads as an alarm, not decoration.
    g.setColour (clipped ? dangerColour() : juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (meterArea, 5.0f, 1.2f);

    g.setColour (clipped ? dangerColour() : juce::Colour::fromRGB (135, 155, 158));
    g.setFont (juce::FontOptions { 11.5f, juce::Font::bold });
    g.drawFittedText (clipped ? "CLIP" : formatPeak (peak), valueArea.toNearestInt(), juce::Justification::centred, 1);
}

void VoxChordAudioProcessorEditor::MiniKeyboard::setActiveNotes (const voxchord::MidiVoiceState::NoteSnapshot& newNotes)
{
    notes = newNotes;
    repaint();
}

bool VoxChordAudioProcessorEditor::MiniKeyboard::isBlackKey (int midiNote) noexcept
{
    const auto note = midiNote % 12;
    return note == 1 || note == 3 || note == 6 || note == 8 || note == 10;
}

bool VoxChordAudioProcessorEditor::MiniKeyboard::isActive (int midiNote) const noexcept
{
    for (const auto note : notes)
    {
        if (note == midiNote)
            return true;
    }

    return false;
}

void VoxChordAudioProcessorEditor::MiniKeyboard::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().reduced (8, 6).toFloat();
    auto whiteKeyCount = 0;

    for (auto note = firstNote; note <= lastNote; ++note)
    {
        if (! isBlackKey (note))
            ++whiteKeyCount;
    }

    const auto whiteKeyWidth = bounds.getWidth() / static_cast<float> (juce::jmax (1, whiteKeyCount));
    const auto blackHeight = bounds.getHeight() * 0.58f;
    const auto blackWidth = whiteKeyWidth * 0.58f;

    const auto whiteIndexForNote = [] (int midiNote)
    {
        auto whiteIndex = 0;

        for (auto note = MiniKeyboard::firstNote; note < midiNote; ++note)
        {
            if (! MiniKeyboard::isBlackKey (note))
                ++whiteIndex;
        }

        return whiteIndex;
    };

    // Recessed key bed.
    juce::Path wellPath;
    wellPath.addRoundedRectangle (bounds.expanded (4.0f, 3.0f), 8.0f);
    g.setColour (voxchord::ui::well());
    g.fillPath (wellPath);
    wellShadow.render (g, wellPath);

    for (auto note = firstNote; note <= lastNote; ++note)
    {
        if (isBlackKey (note))
            continue;

        const auto x = bounds.getX() + static_cast<float> (whiteIndexForNote (note)) * whiteKeyWidth;
        auto key = juce::Rectangle<float> { x, bounds.getY(), whiteKeyWidth - 1.0f, bounds.getHeight() };
        const auto active = isActive (note);
        g.setColour (active ? accentColour() : juce::Colour::fromRGB (214, 222, 222));
        g.fillRoundedRectangle (key.reduced (0.5f), 2.5f);
        g.setColour (juce::Colour::fromRGB (38, 45, 49));
        g.drawRoundedRectangle (key.reduced (0.5f), 2.5f, 0.8f);
    }

    for (auto note = firstNote; note <= lastNote; ++note)
    {
        if (! isBlackKey (note))
            continue;

        const auto x = bounds.getX() + static_cast<float> (whiteIndexForNote (note)) * whiteKeyWidth;
        auto key = juce::Rectangle<float> { x - blackWidth * 0.5f, bounds.getY(), blackWidth, blackHeight };
        const auto active = isActive (note);
        // Held notes use the same accent on black and white keys, so a chord
        // reads as one colour rather than two.
        g.setColour (active ? accentColour() : juce::Colour::fromRGB (31, 36, 39));
        g.fillRoundedRectangle (key, 2.5f);
        g.setColour (juce::Colour::fromRGB (8, 11, 13));
        g.drawRoundedRectangle (key, 2.5f, 0.8f);
    }

    g.setColour (juce::Colour::fromRGB (165, 176, 181));
    g.setFont (juce::FontOptions { 11.0f, juce::Font::bold });
    for (auto octaveNote : { 36, 48, 60, 72, 84 })
    {
        const auto x = bounds.getX() + static_cast<float> (whiteIndexForNote (octaveNote)) * whiteKeyWidth;
        g.drawFittedText (juce::MidiMessage::getMidiNoteName (octaveNote, true, true, 3),
                          juce::Rectangle<int> { juce::roundToInt (x), getHeight() - 16, 36, 14 },
                          juce::Justification::centredLeft,
                          1);
    }
}

VoxChordAudioProcessorEditor::VoxChordAudioProcessorEditor (VoxChordAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p)
{
    setLookAndFeel (&lookAndFeel);

#if VoxChord_ENABLE_INSPECTOR
    setWantsKeyboardFocus (true); // F12 toggles the melatonin inspector (Debug only)
#endif

    auto& state = processorRef.getValueTreeState();

    titleLabel.setText ("Stolon", juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centredLeft);
    titleLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    titleLabel.setFont (juce::FontOptions { 34.0f, juce::Font::bold });
    addAndMakeVisible (titleLabel);

    subtitleLabel.setText (juce::String ("Stolon v") + JucePlugin_VersionString, juce::dontSendNotification);
    subtitleLabel.setJustificationType (juce::Justification::centredLeft);
    subtitleLabel.setColour (juce::Label::textColourId, juce::Colour::fromRGB (165, 176, 181));
    subtitleLabel.setFont (juce::FontOptions { 15.0f });
    addAndMakeVisible (subtitleLabel);

    configureSlider (characterAmountSlider, characterLabel, "Amount");
    configureSlider (spreadSlider, spreadLabel, "Spread");
    configureSlider (dryWetSlider, dryWetLabel, "Dry/Wet");
    configureCompactSlider (inputGainSlider, inputGainLabel, "Input Gain");
    configureCompactSlider (outputSlider, outputLabel, "Output");

    characterAmountSlider.setNumDecimalPlacesToDisplay (0);
    inputGainSlider.setNumDecimalPlacesToDisplay (1);
    outputSlider.setNumDecimalPlacesToDisplay (1);
    spreadSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    dryWetSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    inputGainSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    outputSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    characterAmountSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);

    configureEditableValueLabel (inputGainValueLabel);
    inputGainValueLabel.onTextChange = [this]
    {
        commitEditableValueLabel (inputGainValueLabel, voxchord::ParameterIDs::inputGainDb, EditableValueFormat::decibels);
    };
    addAndMakeVisible (inputGainValueLabel);

    configureEditableValueLabel (outputValueLabel);
    outputValueLabel.onTextChange = [this]
    {
        commitEditableValueLabel (outputValueLabel, voxchord::ParameterIDs::outputLevel, EditableValueFormat::decibels);
    };
    addAndMakeVisible (outputValueLabel);

    // Voices and Glide are dropdowns rather than knobs: both are step controls
    // in practice, and the list makes the available settings explicit.
    voiceCountLabel.setText ("Voices", juce::dontSendNotification);
    voiceCountLabel.setJustificationType (juce::Justification::centred);
    voiceCountLabel.setColour (juce::Label::textColourId, juce::Colour::fromRGB (210, 220, 222));
    voiceCountLabel.setFont (juce::FontOptions { 15.0f, juce::Font::bold });
    addAndMakeVisible (voiceCountLabel);

    for (auto voices = 1; voices <= 8; ++voices)
        voiceCountBox.addItem (juce::String (voices), voices);

    addAndMakeVisible (voiceCountBox);

    glideLabel.setText ("Glide", juce::dontSendNotification);
    glideLabel.setJustificationType (juce::Justification::centred);
    glideLabel.setColour (juce::Label::textColourId, juce::Colour::fromRGB (210, 220, 222));
    glideLabel.setFont (juce::FontOptions { 15.0f, juce::Font::bold });
    addAndMakeVisible (glideLabel);

    for (auto index = 0; index < numGlideChoices; ++index)
        glideBox.addItem (glideChoiceNames[static_cast<size_t> (index)], index + 1);

    // `glide` stays a continuous 0..1 parameter (ID compatibility), so the box
    // is synced by hand instead of through a ComboBoxAttachment.
    glideBox.onChange = [this] { commitGlideBoxSelection(); };
    addAndMakeVisible (glideBox);

    configureEditableValueLabel (characterAmountValueLabel);
    characterAmountValueLabel.onTextChange = [this]
    {
        commitEditableValueLabel (characterAmountValueLabel, voxchord::ParameterIDs::character, EditableValueFormat::percent);
    };
    addAndMakeVisible (characterAmountValueLabel);

    configureEditableValueLabel (spreadValueLabel);
    spreadValueLabel.onTextChange = [this]
    {
        commitEditableValueLabel (spreadValueLabel, voxchord::ParameterIDs::spread, EditableValueFormat::percent);
    };
    addAndMakeVisible (spreadValueLabel);

    configureEditableValueLabel (dryWetValueLabel);
    dryWetValueLabel.onTextChange = [this]
    {
        commitEditableValueLabel (dryWetValueLabel, voxchord::ParameterIDs::dryWet, EditableValueFormat::percent);
    };
    addAndMakeVisible (dryWetValueLabel);

    voiceCountAttachment = std::make_unique<ComboBoxAttachment> (state, voxchord::ParameterIDs::voiceCount, voiceCountBox);
    updateGlideBoxFromParameter();
    characterAmountAttachment = std::make_unique<SliderAttachment> (state,
                                                                    voxchord::ParameterIDs::character,
                                                                    characterAmountSlider);
    spreadAttachment = std::make_unique<SliderAttachment> (state, voxchord::ParameterIDs::spread, spreadSlider);
    dryWetAttachment = std::make_unique<SliderAttachment> (state, voxchord::ParameterIDs::dryWet, dryWetSlider);
    inputGainAttachment = std::make_unique<SliderAttachment> (state, voxchord::ParameterIDs::inputGainDb, inputGainSlider);
    outputAttachment = std::make_unique<SliderAttachment> (state, voxchord::ParameterIDs::outputLevel, outputSlider);

    characterTypeLabel.setText ("Type", juce::dontSendNotification);
    characterTypeLabel.setJustificationType (juce::Justification::centred);
    characterTypeLabel.setColour (juce::Label::textColourId, juce::Colour::fromRGB (210, 220, 222));
    characterTypeLabel.setFont (juce::FontOptions { 15.0f, juce::Font::bold });
    addAndMakeVisible (characterTypeLabel);

    characterModeBox.addItem ("Warm", 1);
    characterModeBox.addItem ("Bright", 2);
    characterModeBox.addItem ("Vowel", 3);
    characterModeBox.addItem ("Digital", 4);
    characterModeBox.setColour (juce::ComboBox::backgroundColourId, panelColour());
    characterModeBox.setColour (juce::ComboBox::textColourId, juce::Colours::white);
    characterModeBox.setColour (juce::ComboBox::outlineColourId, accentColour().withAlpha (0.55f));
    addAndMakeVisible (characterModeBox);
    characterModeAttachment = std::make_unique<ComboBoxAttachment> (state,
                                                                    voxchord::ParameterIDs::characterMode,
                                                                    characterModeBox);

    inputSourceLabel.setText ("Input", juce::dontSendNotification);
    // Left-justified and sized to the text, so its x is exactly the text's left
    // edge (the High Quality toggle is aligned to it).
    inputSourceLabel.setJustificationType (juce::Justification::centredLeft);
    inputSourceLabel.setFont (juce::FontOptions { 14.0f });
    inputSourceLabel.setBorderSize (juce::BorderSize<int> (0));
    inputSourceLabel.setColour (juce::Label::textColourId, juce::Colour::fromRGB (210, 220, 222));
    addAndMakeVisible (inputSourceLabel);

    inputSourceBox.addItem ("Auto", 1);
    inputSourceBox.addItem ("Input 1", 2);
    inputSourceBox.addItem ("Input 2", 3);
    inputSourceBox.addItem ("Mix 1+2", 4);
    inputSourceBox.setColour (juce::ComboBox::backgroundColourId, panelColour());
    inputSourceBox.setColour (juce::ComboBox::textColourId, juce::Colours::white);
    inputSourceBox.setColour (juce::ComboBox::outlineColourId, accentColour().withAlpha (0.55f));
    addAndMakeVisible (inputSourceBox);
    inputSourceAttachment = std::make_unique<ComboBoxAttachment> (state,
                                                                  voxchord::ParameterIDs::inputSource,
                                                                  inputSourceBox);

    leadTuneButton.setColour (juce::ToggleButton::textColourId, juce::Colours::white);
    leadTuneButton.setColour (juce::ToggleButton::tickColourId, accentColour());
    addAndMakeVisible (leadTuneButton);
    leadTuneAttachment = std::make_unique<ButtonAttachment> (state,
                                                             voxchord::ParameterIDs::leadTuneEnabled,
                                                             leadTuneButton);

    monoOutputButton.setColour (juce::ToggleButton::textColourId, juce::Colours::white);
    monoOutputButton.setColour (juce::ToggleButton::tickColourId, accentColour());
    addAndMakeVisible (monoOutputButton);
    monoOutputAttachment = std::make_unique<ButtonAttachment> (state,
                                                               voxchord::ParameterIDs::monoOutputEnabled,
                                                               monoOutputButton);

    // Engine selector: on = High Quality (PSOLA), off = Classic window shifter.
    psolaButton.setColour (juce::ToggleButton::textColourId, juce::Colours::white);
    psolaButton.setColour (juce::ToggleButton::tickColourId, accentColour());
    addAndMakeVisible (psolaButton);
    psolaAttachment = std::make_unique<ButtonAttachment> (state,
                                                          voxchord::ParameterIDs::psolaEnabled,
                                                          psolaButton);

    configureStatusLabel (midiNotesLabel, "MIDI: -- | Pitch: --", juce::Justification::centredLeft);
    addAndMakeVisible (midiNotesLabel);

    configureStatusLabel (voiceSlotsLabel, "Slots: V1 -- | V2 -- | V3 -- | V4 -- | V5 off | V6 off | V7 off | V8 off",
                          juce::Justification::centredLeft);
    addAndMakeVisible (voiceSlotsLabel);
    voiceSlotsLabel.setVisible (false);

    configureStatusLabel (midiStatusLabel, "Last: --", juce::Justification::centredLeft);
    midiStatusLabel.setFont (juce::FontOptions (12.0f));
#if JUCE_DEBUG
    addAndMakeVisible (midiStatusLabel);
#endif

    configureStatusLabel (pitchDebugLabel, "D1: --", juce::Justification::centredLeft);
    pitchDebugLabel.setFont (juce::FontOptions { 13.5f, juce::Font::bold });
    addAndMakeVisible (pitchDebugLabel);
#if JUCE_DEBUG
    pitchDebugLabel.setVisible (true);
#else
    pitchDebugLabel.setVisible (false);
#endif

    configureStatusLabel (compactPitchLabel, "Pitch: --", juce::Justification::centredLeft);
    addAndMakeVisible (compactPitchLabel);
    compactPitchLabel.setVisible (false);

    configureStatusLabel (compactLastLabel, "Last: --", juce::Justification::centredLeft);
    addAndMakeVisible (compactLastLabel);
    compactLastLabel.setVisible (false);

    inputMeter.setTitle ("Input");
    outputLeftMeter.setTitle ("OutL");
    outputRightMeter.setTitle ("OutR");
    addAndMakeVisible (inputMeter);
    addAndMakeVisible (outputLeftMeter);
    addAndMakeVisible (outputRightMeter);
    addAndMakeVisible (miniKeyboard);

    // Clicking any meter clears the latched clip indicators (previously only
    // PANIC did), and double-clicking a knob returns it to its default.
    for (auto* meter : { &inputMeter, &outputLeftMeter, &outputRightMeter })
        meter->onClick = [this] { processorRef.clearClipFlags(); };

    const auto setDoubleClickReset = [&state] (juce::Slider& slider, const juce::String& parameterId)
    {
        if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (state.getParameter (parameterId)))
            slider.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
    };

    setDoubleClickReset (characterAmountSlider, voxchord::ParameterIDs::character);
    setDoubleClickReset (spreadSlider, voxchord::ParameterIDs::spread);
    setDoubleClickReset (dryWetSlider, voxchord::ParameterIDs::dryWet);
    setDoubleClickReset (inputGainSlider, voxchord::ParameterIDs::inputGainDb);
    setDoubleClickReset (outputSlider, voxchord::ParameterIDs::outputLevel);

    panicButton.setColour (juce::TextButton::buttonColourId, juce::Colour::fromRGB (126, 39, 45));
    panicButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour::fromRGB (166, 52, 59));
    panicButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    panicButton.onClick = [this]
    {
        processorRef.panic();
        processorRef.clearClipFlags();
    };
    addAndMakeVisible (panicButton);

    updateEditableValueLabels();
    setSize (860, 540);
    startTimerHz (30);
}

int VoxChordAudioProcessorEditor::textWidthFor (const juce::String& text, float fontHeight, bool bold)
{
    juce::GlyphArrangement arrangement;
    arrangement.addLineOfText (juce::Font (juce::FontOptions { fontHeight,
                                                               bold ? juce::Font::bold : juce::Font::plain }),
                               text,
                               0.0f,
                               0.0f);
    return juce::roundToInt (std::ceil (arrangement.getBoundingBox (0, -1, true).getWidth()));
}

void VoxChordAudioProcessorEditor::commitGlideBoxSelection()
{
    const auto index = glideBox.getSelectedId() - 1;

    if (index < 0 || index >= numGlideChoices)
        return;

    if (auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (
            processorRef.getValueTreeState().getParameter (voxchord::ParameterIDs::glide)))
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

    if (glideBox.getSelectedId() != nearest + 1)
        glideBox.setSelectedId (nearest + 1, juce::dontSendNotification);
}

VoxChordAudioProcessorEditor::~VoxChordAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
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
    // Everything here is pre-built in resized(): paint only blits cached
    // shadows, fills prepared paths and draws text (ui-quality-guide.md).
    g.setGradientFill (backgroundGradient);
    g.fillAll();

    for (size_t index = 0; index < cardPaths.size(); ++index)
    {
        cardShadows[index].render (g, cardPaths[index]);
        g.setColour (panelColour());
        g.fillPath (cardPaths[index]);
        g.setColour (voxchord::ui::hairline());
        g.strokePath (cardPaths[index], juce::PathStrokeType (1.0f));
    }

    if (! characterCardBounds.isEmpty())
    {
        // Recessed inner card: the Character group sits *into* the Harmony
        // panel (inner shadow = sunken, per the drop/inner discipline).
        g.setColour (voxchord::ui::panelRecessed());
        g.fillPath (characterCardPath);
        characterCardShadow.render (g, characterCardPath);

        auto titleArea = characterCardBounds.reduced (14, 8).removeFromTop (20);
        auto titleFont = juce::Font { juce::FontOptions { 12.5f, juce::Font::bold } };
        titleFont.setExtraKerningFactor (0.12f);
        g.setColour (voxchord::ui::textLow());
        g.setFont (titleFont);
        g.drawFittedText ("CHARACTER", titleArea, juce::Justification::centred, 1);
    }

    layoutSectionTitle (g, cardRects[1], "Harmony");
    layoutSectionTitle (g, cardRects[2], "MIDI");
    layoutSectionTitle (g, cardRects[3], "Level");
}

void VoxChordAudioProcessorEditor::resized()
{
    // Cache the background gradient and the card geometry for paint().
    backgroundGradient = juce::ColourGradient::vertical (voxchord::ui::backgroundTop(), 0.0f,
                                                         voxchord::ui::background(),
                                                         static_cast<float> (getHeight()));

    {
        auto cardArea = getLocalBounds().reduced (18);
        cardRects[0] = cardArea.removeFromTop (82);
        cardArea.removeFromTop (14);
        auto cardBottom = cardArea.removeFromBottom (174);
        cardArea.removeFromBottom (8);
        cardRects[1] = cardArea;                          // Harmony
        cardRects[3] = cardBottom.removeFromRight (266);  // Level
        cardBottom.removeFromRight (4);
        cardRects[2] = cardBottom;                        // MIDI

        for (size_t index = 0; index < cardPaths.size(); ++index)
        {
            cardPaths[index].clear();
            cardPaths[index].addRoundedRectangle (cardRects[index].toFloat(),
                                                  voxchord::ui::cardCornerRadius);
        }
    }

    auto bounds = getLocalBounds().reduced (26);

    auto header = bounds.removeFromTop (74);
    // The gain sliders and the three toggles form one block that sits left of a
    // fixed right-hand column (Input Source box on top, PANIC below, same size).
    auto logoArea = header.removeFromLeft (176).reduced (8, 4);
    auto utilityArea = header.removeFromRight (358).reduced (8, 5);
    auto gainArea = header.reduced (8, 4);

    titleLabel.setBounds (logoArea.removeFromTop (36));
    subtitleLabel.setBounds (logoArea);

    auto gainRow = gainArea.removeFromTop (31);
    inputGainLabel.setBounds (gainRow.removeFromLeft (82));
    inputGainValueLabel.setBounds (gainRow.removeFromRight (76).reduced (2, 3));
    inputGainSlider.setBounds (gainRow.reduced (4, 6));

    gainArea.removeFromTop (4);
    auto outputRow = gainArea.removeFromTop (31);
    outputLabel.setBounds (outputRow.removeFromLeft (82));
    outputValueLabel.setBounds (outputRow.removeFromRight (76).reduced (2, 3));
    outputSlider.setBounds (outputRow.reduced (4, 6));

    constexpr auto rightControlWidth = 88;
    constexpr auto rightControlHeight = 26;
    constexpr auto toggleFontHeight = 15.0f;

    // Toggle geometry follows LookAndFeel_V4::drawToggleButton: the tick box is
    // fontSize * 1.1 wide and the text starts 10 px after it, so a button sized
    // to tick + 10 + textWidth ends exactly where its text ends.
    const auto tickWidth = juce::roundToInt (juce::jmin (toggleFontHeight, rightControlHeight * 0.75f) * 1.1f);
    const auto toggleWidthFor = [tickWidth, toggleFontHeight] (const juce::String& text)
    {
        return tickWidth + 10 + textWidthFor (text, toggleFontHeight, false) + 2;
    };

    const auto inputLabelWidth = textWidthFor ("Input", 14.0f, false) + 8;

    auto utilityTop = utilityArea.removeFromTop (30);
    auto inputBoxArea = utilityTop.removeFromRight (rightControlWidth);
    inputSourceBox.setBounds (inputBoxArea.withSizeKeepingCentre (rightControlWidth, rightControlHeight));
    auto inputLabelArea = utilityTop.removeFromRight (inputLabelWidth);
    inputSourceLabel.setBounds (inputLabelArea);
    leadTuneButton.setBounds (utilityTop.getX(),
                              utilityTop.getY() + (utilityTop.getHeight() - rightControlHeight) / 2,
                              toggleWidthFor ("Auto Tune"),
                              rightControlHeight);

    // "High Quality" text ends exactly at the left edge of the "Input" text.
    const auto inputTextLeft = inputLabelArea.getX();

    utilityArea.removeFromTop (4);
    auto panicArea = utilityArea.removeFromRight (rightControlWidth);
    panicButton.setBounds (panicArea.withSizeKeepingCentre (rightControlWidth, rightControlHeight));

    const auto psolaWidth = toggleWidthFor ("High Quality");
    const auto toggleY = utilityArea.getY() + (utilityArea.getHeight() - rightControlHeight) / 2;
    psolaButton.setBounds (inputTextLeft + 2 - psolaWidth, toggleY, psolaWidth, rightControlHeight);
    monoOutputButton.setBounds (utilityArea.getX(), toggleY, toggleWidthFor ("Mono Out"), rightControlHeight);

    bounds.removeFromTop (18);

    auto bottom = bounds.removeFromBottom (158);
    bounds.removeFromBottom (12);

    auto harmony = bounds.reduced (12);
    harmony.removeFromTop (22);
    auto controlsTop = harmony.removeFromTop (juce::jmin (176, harmony.getHeight()));
    const auto characterWidth = juce::jlimit (250, 320, controlsTop.getWidth() / 3);
    const auto knobWidth = (controlsTop.getWidth() - characterWidth) / 4;

    // Voices and Glide are stacked dropdowns in a single column; the knob slot
    // they used to occupy becomes even margin on both sides of the row.
    const auto contentWidth = characterWidth + 3 * knobWidth;
    controlsTop.removeFromLeft ((controlsTop.getWidth() - contentWidth) / 2);

    auto selectorColumn = controlsTop.removeFromLeft (knobWidth).reduced (5);
    const auto selectorBoxWidth = juce::jmin (selectorColumn.getWidth(), 120);
    auto voicesArea = selectorColumn.removeFromTop (selectorColumn.getHeight() / 2);
    voiceCountLabel.setBounds (voicesArea.removeFromTop (24));
    voiceCountBox.setBounds (voicesArea.withSizeKeepingCentre (selectorBoxWidth, 30));
    glideLabel.setBounds (selectorColumn.removeFromTop (24));
    glideBox.setBounds (selectorColumn.withSizeKeepingCentre (selectorBoxWidth, 30));

    auto characterOuter = controlsTop.removeFromLeft (characterWidth).reduced (5, 0);
    characterCardBounds = characterOuter;
    characterCardPath.clear();
    characterCardPath.addRoundedRectangle (characterCardBounds.toFloat(), 10.0f);
    auto characterGroup = characterOuter.reduced (14, 8);
    characterGroup.removeFromTop (18);
    auto typeRow = characterGroup.removeFromTop (22);
    characterTypeLabel.setBounds (typeRow.removeFromLeft (48));
    characterModeBox.setBounds (typeRow.withSizeKeepingCentre (juce::jmin (typeRow.getWidth(), 112), 22));
    characterGroup.removeFromTop (1);
    characterLabel.setBounds (characterGroup.removeFromTop (16));
    characterAmountValueLabel.setBounds (characterGroup.removeFromBottom (20).withSizeKeepingCentre (76, 20));
    characterAmountSlider.setBounds (characterGroup);

    layoutEditableSlider (spreadSlider, spreadLabel, spreadValueLabel, controlsTop.removeFromLeft (knobWidth).reduced (5));
    layoutEditableSlider (dryWetSlider, dryWetLabel, dryWetValueLabel, controlsTop.removeFromLeft (knobWidth).reduced (5));

    // Visual hierarchy: Dry/Wet is the primary performance control, so the
    // supporting Spread knob is drawn one step smaller.
    spreadSlider.setBounds (spreadSlider.getBounds().reduced (8));

    auto level = bottom.removeFromRight (250).reduced (12);
    bottom.removeFromRight (4);
    auto midi = bottom.reduced (12);

    level.removeFromTop (22);
    auto meterRow = level;
    constexpr auto inputMeterWidth = 54;
    constexpr auto meterGap = 18;
    constexpr auto outputMeterPairWidth = 112;
    const auto meterGroupWidth = inputMeterWidth + meterGap + outputMeterPairWidth;
    meterRow.removeFromLeft (juce::jmax (0, (meterRow.getWidth() - meterGroupWidth) / 2));
    inputMeter.setBounds (meterRow.removeFromLeft (inputMeterWidth));
    meterRow.removeFromLeft (meterGap);
    auto outputMeters = meterRow.removeFromLeft (outputMeterPairWidth);
    outputLeftMeter.setBounds (outputMeters.removeFromLeft (56));
    outputRightMeter.setBounds (outputMeters);

    midi.removeFromTop (22);
#if JUCE_DEBUG
    // Debug only: the D1 readout sits in the band above the keyboard, and the
    // MIDI input counters below it. Release keeps neither and gives the whole
    // remaining card height to the keyboard.
    pitchDebugLabel.setBounds (midi.removeFromTop (26).reduced (4, 3));
    midiNotesLabel.setBounds (midi.removeFromTop (22));
    miniKeyboard.setBounds (midi.removeFromTop (54));
    auto debugRow = midi.removeFromTop (32);
    midiStatusLabel.setBounds (debugRow.removeFromTop (16).reduced (4, 1));
#else
    midiNotesLabel.setBounds (midi.removeFromTop (22));
    miniKeyboard.setBounds (midi.reduced (0, 4));
#endif
}

void VoxChordAudioProcessorEditor::timerCallback()
{
    updateMidiState();
    updateMeters();
    updatePitchDebug();
    updateEditableValueLabels();
    updateGlideBoxFromParameter();
}

void VoxChordAudioProcessorEditor::configureSlider (juce::Slider& slider,
                                                    juce::Label& label,
                                                    const juce::String& text)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 24);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accentColour());
    slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour::fromRGB (70, 79, 84));
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (slider);

    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, juce::Colour::fromRGB (210, 220, 222));
    label.setFont (juce::FontOptions { 15.0f, juce::Font::bold });
    addAndMakeVisible (label);
}

void VoxChordAudioProcessorEditor::configureCompactSlider (juce::Slider& slider,
                                                           juce::Label& label,
                                                           const juce::String& text)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 72, 22);
    slider.setColour (juce::Slider::trackColourId, accentColour());
    slider.setColour (juce::Slider::backgroundColourId, juce::Colour::fromRGB (58, 66, 70));
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (slider);

    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centredLeft);
    label.setColour (juce::Label::textColourId, juce::Colour::fromRGB (210, 220, 222));
    label.setFont (juce::FontOptions { 13.5f, juce::Font::bold });
    addAndMakeVisible (label);
}

void VoxChordAudioProcessorEditor::layoutEditableSlider (juce::Slider& slider,
                                                         juce::Label& label,
                                                         juce::Label& valueLabel,
                                                         juce::Rectangle<int> bounds)
{
    label.setBounds (bounds.removeFromTop (22));
    valueLabel.setBounds (bounds.removeFromBottom (22).withSizeKeepingCentre (76, 22));
    slider.setBounds (bounds);
}

void VoxChordAudioProcessorEditor::layoutComboBox (juce::ComboBox& comboBox,
                                                   juce::Label& label,
                                                   juce::Rectangle<int> bounds)
{
    label.setBounds (bounds.removeFromTop (24));
    comboBox.setBounds (bounds.withSizeKeepingCentre (juce::jmin (bounds.getWidth() - 8, 116), 34));
}

void VoxChordAudioProcessorEditor::layoutCompactSlider (juce::Slider& slider,
                                                        juce::Label& label,
                                                        juce::Rectangle<int> bounds)
{
    label.setBounds (bounds.removeFromTop (18));
    slider.setBounds (bounds);
}

void VoxChordAudioProcessorEditor::layoutSectionTitle (juce::Graphics& g,
                                                       juce::Rectangle<int> bounds,
                                                       const juce::String& title)
{
    // Tier-3 typography: small, letterspaced uppercase with an accent tick.
    auto area = bounds.reduced (16).removeFromTop (18);
    const auto bar = area.removeFromLeft (4);
    g.setColour (accentColour());
    g.fillRoundedRectangle (bar.toFloat().withSizeKeepingCentre (3.0f, 12.0f), 1.5f);
    area.removeFromLeft (8);

    auto font = juce::Font { juce::FontOptions { 12.5f, juce::Font::bold } };
    font.setExtraKerningFactor (0.14f);
    g.setColour (voxchord::ui::textLow());
    g.setFont (font);
    g.drawFittedText (title.toUpperCase(), area, juce::Justification::centredLeft, 1);
}

void VoxChordAudioProcessorEditor::configureEditableValueLabel (juce::Label& label)
{
    // Recessed value field: dark well + hairline. The accent stays reserved
    // for value arcs and on-states, not for static outlines.
    label.setEditable (true, true, false);
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, voxchord::ui::textHigh());
    label.setColour (juce::Label::backgroundColourId, voxchord::ui::well());
    label.setColour (juce::Label::outlineColourId, juce::Colours::white.withAlpha (0.10f));
    label.setColour (juce::Label::textWhenEditingColourId, voxchord::ui::textHigh());
    label.setColour (juce::Label::backgroundWhenEditingColourId, voxchord::ui::well());
    label.setFont (juce::FontOptions { 13.5f, juce::Font::bold });
}

void VoxChordAudioProcessorEditor::updateEditableValueLabels()
{
    if (inputGainValueLabel.isBeingEdited()
        || outputValueLabel.isBeingEdited()
        || spreadValueLabel.isBeingEdited()
        || dryWetValueLabel.isBeingEdited()
        || characterAmountValueLabel.isBeingEdited())
    {
        return;
    }

    const juce::ScopedValueSetter<bool> updateGuard (isUpdatingEditableValueLabels, true);

    updateEditableValueLabel (inputGainValueLabel, voxchord::ParameterIDs::inputGainDb, EditableValueFormat::decibels);
    updateEditableValueLabel (outputValueLabel, voxchord::ParameterIDs::outputLevel, EditableValueFormat::decibels);
    updateEditableValueLabel (characterAmountValueLabel, voxchord::ParameterIDs::character, EditableValueFormat::percent);
    updateEditableValueLabel (spreadValueLabel, voxchord::ParameterIDs::spread, EditableValueFormat::percent);
    updateEditableValueLabel (dryWetValueLabel, voxchord::ParameterIDs::dryWet, EditableValueFormat::percent);
}

void VoxChordAudioProcessorEditor::updateEditableValueLabel (juce::Label& label,
                                                             const juce::String& parameterId,
                                                             EditableValueFormat format)
{
    label.setText (formatEditableValue (parameterId, format), juce::dontSendNotification);
}

void VoxChordAudioProcessorEditor::commitEditableValueLabel (juce::Label& label,
                                                             const juce::String& parameterId,
                                                             EditableValueFormat format)
{
    if (isUpdatingEditableValueLabels)
        return;

    float value = 0.0f;

    if (! parseEditableValue (label.getText(), format, value))
    {
        updateEditableValueLabel (label, parameterId, format);
        return;
    }

    auto& state = processorRef.getValueTreeState();

    if (auto* parameter = state.getParameter (parameterId))
    {
        value = juce::jlimit (parameter->getNormalisableRange().start,
                              parameter->getNormalisableRange().end,
                              value);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
        parameter->endChangeGesture();
    }

    updateEditableValueLabel (label, parameterId, format);
}

juce::String VoxChordAudioProcessorEditor::formatEditableValue (const juce::String& parameterId,
                                                                EditableValueFormat format) const
{
    if (auto* value = processorRef.getValueTreeState().getRawParameterValue (parameterId))
    {
        switch (format)
        {
            case EditableValueFormat::decibels: return formatDecibelValue (value->load());
            case EditableValueFormat::percent:  return formatPercentValue (value->load());
            case EditableValueFormat::integer:  return formatIntegerValue (value->load());
        }
    }

    switch (format)
    {
        case EditableValueFormat::decibels: return formatDecibelValue (0.0f);
        case EditableValueFormat::percent:  return formatPercentValue (0.0f);
        case EditableValueFormat::integer:  return formatIntegerValue (0.0f);
    }

    return {};
}

bool VoxChordAudioProcessorEditor::parseEditableValue (const juce::String& text,
                                                       EditableValueFormat format,
                                                       float& value) const
{
    auto cleaned = text.trim().toLowerCase();
    cleaned = cleaned.replace ("db", "");
    cleaned = cleaned.replace ("%", "");
    cleaned = cleaned.removeCharacters (" \t\r\n");

    if (cleaned.isEmpty())
        return false;

    const auto raw = cleaned.toStdString();
    char* end = nullptr;
    errno = 0;
    const auto parsed = std::strtof (raw.c_str(), &end);

    if (end == raw.c_str() || *end != '\0' || errno == ERANGE || ! std::isfinite (parsed))
        return false;

    switch (format)
    {
        case EditableValueFormat::decibels:
            value = parsed;
            break;
        case EditableValueFormat::percent:
            value = parsed / 100.0f;
            break;
        case EditableValueFormat::integer:
            value = static_cast<float> (juce::roundToInt (parsed));
            break;
    }

    return true;
}

juce::String VoxChordAudioProcessorEditor::formatDecibelValue (float value)
{
    return juce::String (value > 0.0f ? "+" : "") + juce::String (value, 1) + " dB";
}

juce::String VoxChordAudioProcessorEditor::formatPercentValue (float value)
{
    return juce::String (juce::roundToInt (juce::jlimit (0.0f, 1.0f, value) * 100.0f)) + "%";
}

juce::String VoxChordAudioProcessorEditor::formatIntegerValue (float value)
{
    return juce::String (juce::roundToInt (value));
}

void VoxChordAudioProcessorEditor::updateMidiState()
{
    const auto notes = processorRef.getActiveMidiNotes();
    const auto voiceLimit = processorRef.getCurrentVoiceLimit();
    auto text = juce::String ("Notes: ");
    auto slots = juce::String ("Slots: ");
    auto anyNotes = false;

    for (auto index = 0; index < voxchord::MidiVoiceState::maxVoices; ++index)
    {
        const auto note = notes[static_cast<size_t> (index)];

        if (note < 0)
        {
            if (index < voiceLimit)
            {
                if (index > 0)
                    slots += " | ";

                slots += "V" + juce::String (index + 1) + " --";
            }
            else
            {
                if (index > 0)
                    slots += " | ";

                slots += "V" + juce::String (index + 1) + " off";
            }

            continue;
        }

        if (anyNotes)
            text += " ";

        const auto noteName = juce::MidiMessage::getMidiNoteName (note, true, true, 3);
        text += noteName;

        if (index > 0)
            slots += " | ";

        slots += "V" + juce::String (index + 1) + " " + noteName;
        anyNotes = true;
    }

    if (! anyNotes)
        text += "--";

    midiNotesLabel.setText (text, juce::dontSendNotification);
    voiceSlotsLabel.setText (slots, juce::dontSendNotification);
    miniKeyboard.setActiveNotes (notes);

#if JUCE_DEBUG
    const auto midiInputDebug = processorRef.getMidiInputDebugSnapshot();
    midiStatusLabel.setText ("MIDI In: blocks "
                                 + juce::String (midiInputDebug.processBlockCounter)
                                 + " | last "
                                 + juce::String (midiInputDebug.lastBlockEventCount)
                                 + " | total "
                                 + juce::String (midiInputDebug.totalEventCounter)
                                 + " | nonempty "
                                 + juce::String (midiInputDebug.nonEmptyBlockCounter),
                             juce::dontSendNotification);
#endif

    const auto activity = processorRef.getMidiActivitySnapshot();

    if (activity.counter != lastSeenMidiActivityCounter)
    {
        lastSeenMidiActivityCounter = activity.counter;
        const auto lastText = "Last: " + midiActivityToString (activity.activity);
        compactLastLabel.setText (lastText, juce::dontSendNotification);
    }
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

void VoxChordAudioProcessorEditor::updatePitchDebug()
{
#if JUCE_DEBUG
    subtitleLabel.setText (juce::String ("Stolon v") + JucePlugin_VersionString + " | Build: lead-retune-001",
                           juce::dontSendNotification);

    const auto pitchState = processorRef.getPitchState();
    auto tuneValue = 1.0f;

    if (auto* raw = processorRef.getValueTreeState().getRawParameterValue (voxchord::ParameterIDs::tune))
        tuneValue = raw->load (std::memory_order_relaxed);

    pitchDebugLabel.setText (juce::String (processorRef.isPsolaEnabledForUi() ? "[PSOLA] " : "[WIN] ")
                                 + formatD1LowPitchDiagnostics (pitchState)
                                 + "  ||  " + formatLeadRetuneDiagnostics (pitchState, tuneValue),
                             juce::dontSendNotification);
#else
    subtitleLabel.setText (juce::String ("Stolon v") + JucePlugin_VersionString,
                           juce::dontSendNotification);
#endif
}
