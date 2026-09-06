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

// Stolon editor: section panels own their controls, the shared UI layer owns
// how those controls look, and this class only decides where they sit and how
// they are fed from the processor.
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

    void buildHeader();
    void buildHarmony();
    void buildMidi();
    void buildLevel();

    void layoutHeader (juce::Rectangle<int> panelBounds);
    void layoutHarmony (juce::Rectangle<int> panelBounds);
    void layoutMidi (juce::Rectangle<int> panelBounds);
    void layoutLevel (juce::Rectangle<int> panelBounds);

    void updateMidiState();
    void updateMeters();
    void updateStatusText();
    void updateGlideBoxFromParameter();
    void commitGlideBoxSelection();

    // LookAndFeel is declared first so it outlives every component that reads it.
    electronica::ElectronicaLookAndFeel lookAndFeel;
    electronica::OrganicBackdrop backdrop;

    VoxChordAudioProcessor& processorRef;

    electronica::SectionPanel headerPanel;
    electronica::SectionPanel harmonyPanel { "Harmony" };
    electronica::SectionPanel midiPanel { "MIDI" };
    electronica::SectionPanel levelPanel { "Level" };
    electronica::SectionPanel characterPanel { "Character" };

    juce::Label titleLabel;
    juce::Label versionLabel;
    voxchord::StolonGlyph glyph;

    electronica::ParameterSlider inputGainSlider;
    electronica::ParameterSlider outputSlider;
    electronica::ParameterToggle leadTuneButton { "Auto Tune" };
    electronica::ParameterToggle monoOutputButton { "Mono Out" };
    electronica::ParameterToggle psolaButton { "High Quality" };
    electronica::ParameterComboBox inputSourceBox { "Input", electronica::ParameterComboBox::CaptionPlacement::left };
    juce::TextButton panicButton { "PANIC" };

    electronica::ParameterComboBox voiceCountBox { "Voices" };
    electronica::ParameterComboBox glideBox { "Glide" };
    electronica::ParameterComboBox characterTypeBox { "Type", electronica::ParameterComboBox::CaptionPlacement::left };
    electronica::ParameterKnob characterAmountKnob;
    electronica::ParameterKnob spreadKnob;
    electronica::ParameterKnob dryWetKnob;

    juce::Label midiNotesLabel;
    electronica::MiniKeyboard miniKeyboard;
    electronica::LevelMeter inputMeter;
    electronica::LevelMeter outputLeftMeter;
    electronica::LevelMeter outputRightMeter;

#if JUCE_DEBUG
    juce::Label pitchDebugLabel;
    juce::Label midiStatusLabel;
#endif

#if VoxChord_ENABLE_INSPECTOR
    melatonin::Inspector inspector { *this, false }; // toggled with F12, Debug only
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxChordAudioProcessorEditor)
};
