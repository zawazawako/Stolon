#pragma once

#include <array>
#include <atomic>

#include <juce_audio_processors/juce_audio_processors.h>

#include "LevelMeterState.h"
#include "MidiVoiceState.h"
#include "SimpleChoirEngine.h"
#include "VoxChordParameters.h"

class VoxChordAudioProcessor final : public juce::AudioProcessor
{
public:
    using APVTS = juce::AudioProcessorValueTreeState;

    enum class MidiActivity
    {
        none = 0,
        noteOn,
        noteOff,
        allNotesOff,
        panic
    };

    struct MidiDiagnostics
    {
        MidiActivity lastActivity = MidiActivity::none;
        uint32_t activityCount = 0;
        uint32_t processBlockCount = 0;
        uint32_t nonEmptyBlockCount = 0;
        uint32_t totalEventCount = 0;
        int lastBlockEventCount = 0;
    };

    enum class InputSource
    {
        autoDetect = 0,
        input1,
        input2,
        mix12
    };

    VoxChordAudioProcessor();
    ~VoxChordAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    APVTS& getValueTreeState() noexcept { return apvts; }
    const APVTS& getValueTreeState() const noexcept { return apvts; }

    uint64_t getStateRevision() const noexcept { return stateRevision.load(); }
    void panic() noexcept;
    void clearClipFlags() noexcept;

    voxchord::MidiVoiceState::NoteSnapshot getActiveMidiNotes() const noexcept;
    MidiDiagnostics getMidiDiagnostics() const noexcept;
    voxchord::PitchState getPitchState() const noexcept;
    // Test tools only: call from the thread that runs processBlock (no atomics; the
    // plugin's UI never calls it). directions/2026-12-03-detector-dip-logging.md
    voxchord::DetectorFrameDiagnostics getDetectorFrameDiagnostics() const noexcept { return choirEngine.getDetectorFrameDiagnostics(); }
    const voxchord::LevelMeterState& getLevelMeterState() const noexcept { return meters; }
    bool getMonoOutputEnabled() const noexcept;
    bool isPsolaEnabledForUi() const noexcept;

    // Only Standalone chooses the vocal input with Input Source. In a host format
    // such as VST3, physical input routing is the host's job and ch0/L is always
    // used. The DSP and the editor both ask this, so they cannot disagree.
    bool usesInputSourceSelection() const noexcept;

private:
    int getVoiceLimit() const noexcept;
    float getDryWet() const noexcept;
    float getInputGain() const noexcept;
    float getOutputGain() const noexcept;
    float getSpread() const noexcept;
    float getTune() const noexcept;
    float getGlide() const noexcept;
    float getCharacter() const noexcept;
    int getCharacterMode() const noexcept;
    bool getLeadTuneEnabled() const noexcept;
    bool getPsolaEnabled() const noexcept;
    InputSource getInputSource() const noexcept;

    float processAudioRange (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept;
    void recordMidiInput (int eventCount) noexcept;
    void publishMidiActivity (MidiActivity activity) noexcept;
    void publishMidiSnapshot() noexcept;
    void publishPitchSnapshot() noexcept;
    void copyInputToDryBuffer (const juce::AudioBuffer<float>& buffer) noexcept;
    void mixDryWetToOutput (juce::AudioBuffer<float>& buffer) noexcept;

    std::atomic<uint64_t> stateRevision { 0 };
    APVTS apvts;
    voxchord::MidiVoiceState midiVoices;
    voxchord::SimpleChoirEngine choirEngine;
    voxchord::LevelMeterState meters;
    juce::AudioBuffer<float> dryBuffer;
    juce::AudioBuffer<float> wetBuffer;
    juce::AudioBuffer<float> tunedLeadBuffer;
    juce::SmoothedValue<float> dryWetSmoothed { 0.0f };
    juce::SmoothedValue<float> leadTuneDryMixSmoothed { 0.0f };
    juce::SmoothedValue<float> characterAmountSmoothed { 0.0f };
    juce::SmoothedValue<float> inputGainSmoothed { 1.0f };
    juce::SmoothedValue<float> outputGainSmoothed { 1.0f };
    juce::SmoothedValue<float> monoOutputSmoothed { 0.0f };

    std::array<std::atomic<int>, voxchord::MidiVoiceState::maxVoices> activeMidiNotes;
    std::atomic<bool> panicRequested { false };
    // 診断の値。オーディオスレッドが書き、Debug の UI とテスト用の道具が読む
    struct MidiDiagnosticCounters
    {
        std::atomic<int> lastActivity { static_cast<int> (MidiActivity::none) };
        std::atomic<uint32_t> activityCount { 0 };
        std::atomic<uint32_t> processBlockCount { 0 };
        std::atomic<uint32_t> nonEmptyBlockCount { 0 };
        std::atomic<uint32_t> totalEventCount { 0 };
        std::atomic<int> lastBlockEventCount { 0 };
    };

    MidiDiagnosticCounters midiDiagnostics;
    voxchord::PitchState publishedPitchState;
    mutable juce::SpinLock publishedPitchStateLock;

    std::atomic<float>* dryWetParameter = nullptr;
    std::atomic<float>* voiceCountParameter = nullptr;
    std::atomic<float>* tuneParameter = nullptr;
    std::atomic<float>* glideParameter = nullptr;
    std::atomic<float>* characterParameter = nullptr;
    std::atomic<float>* characterModeParameter = nullptr;
    std::atomic<float>* spreadParameter = nullptr;
    std::atomic<float>* outputLevelParameter = nullptr;
    std::atomic<float>* inputGainParameter = nullptr;
    std::atomic<float>* inputSourceParameter = nullptr;
    std::atomic<float>* leadTuneEnabledParameter = nullptr;
    std::atomic<float>* monoOutputEnabledParameter = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxChordAudioProcessor)
};
