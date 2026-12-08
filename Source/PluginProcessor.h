#pragma once

#include <array>
#include <atomic>

#include <juce_audio_processors/juce_audio_processors.h>

#include "LevelMeterState.h"
#include "DSP/MidiVoiceState.h"
#include "DSP/ChoirEngine.h"
#include "VoxChordParameters.h"

// プラグイン本体。ホストとのやり取りと入出力の混合を受け持ち、ハーモニーはエンジンが作る
class VoxChordAudioProcessor final : public juce::AudioProcessor
{
public:
    using APVTS = juce::AudioProcessorValueTreeState;

    // Debug の UI に出す MIDI の診断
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

    // Standalone の Input Source の選択肢
    enum class InputSource
    {
        autoDetect = 0,
        input1,
        input2,
        mix12
    };

    VoxChordAudioProcessor();
    ~VoxChordAudioProcessor() override = default;

    // ホストが呼ぶ関数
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

    // UI が呼ぶ関数
    APVTS& getValueTreeState() noexcept { return apvts; }
    const APVTS& getValueTreeState() const noexcept { return apvts; }

    uint64_t getStateRevision() const noexcept { return stateRevision.load(); } // 保存状態を読み込むたびに増える
    void panic() noexcept; // 次のブロックの頭で全体をリセットさせる
    void clearClipFlags() noexcept;

    voxchord::MidiVoiceState::NoteSnapshot getActiveMidiNotes() const noexcept;
    // 診断。Debug の UI とテスト用の道具だけが読む
    MidiDiagnostics getMidiDiagnostics() const noexcept;
    voxchord::PitchState getPitchState() const noexcept;
    // テスト用の道具だけが使う。processBlock と同じスレッドから呼ぶ
    voxchord::DetectorFrameDiagnostics getDetectorFrameDiagnostics() const noexcept { return choirEngine.getDetectorFrameDiagnostics(); }
    // テスト用の道具だけが使う。prepareToPlay の前に呼ぶ。プラグインは既定値のまま使う
    void setEngineTestSettings (const voxchord::EngineTestSettings& settings) { engineTestSettings = settings; }

    const voxchord::LevelMeterState& getLevelMeterState() const noexcept { return meters; }
    bool getMonoOutputEnabled() const noexcept;

    // 入力を Input Source で選ぶのは Standalone だけ。VST3 では常に ch0 を使い、入力の割り当てはホストが決める
    // DSP とエディタはこの関数で判断をそろえる
    bool usesInputSourceSelection() const noexcept;

private:
    // パラメータの読み出し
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
    InputSource getInputSource() const noexcept;

    float processAudioRange (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept;
    void recordMidiInput (int eventCount) noexcept;
    void publishMidiActivity (MidiActivity activity) noexcept;
    void publishMidiSnapshot() noexcept;
    void publishPitchSnapshot() noexcept;
    void copyInputToDryBuffer (const juce::AudioBuffer<float>& chunk, juce::AudioBuffer<float>& dry) noexcept;
    void mixDryWetToOutput (const juce::AudioBuffer<float>& dry,
                            const juce::AudioBuffer<float>& wet,
                            const juce::AudioBuffer<float>& lead,
                            juce::AudioBuffer<float>& chunk) noexcept;

    std::atomic<uint64_t> stateRevision { 0 };
    APVTS apvts;
    voxchord::MidiVoiceState midiVoices;
    voxchord::ChoirEngine choirEngine;
    voxchord::EngineTestSettings engineTestSettings;
    voxchord::LevelMeterState meters;

    // 作業バッファ。prepareToPlay で確保する。dry と tunedLead は 1 チャンネル、wet は 2 チャンネル
    juce::AudioBuffer<float> dryBuffer;
    juce::AudioBuffer<float> wetBuffer;
    juce::AudioBuffer<float> tunedLeadBuffer;

    // スムーザー
    juce::SmoothedValue<float> dryWetSmoothed { 0.0f };
    juce::SmoothedValue<float> leadTuneDryMixSmoothed { 0.0f };
    juce::SmoothedValue<float> characterAmountSmoothed { 0.0f };
    juce::SmoothedValue<float> inputGainSmoothed { 1.0f };
    juce::SmoothedValue<float> outputGainSmoothed { 1.0f };
    juce::SmoothedValue<float> monoOutputSmoothed { 0.0f };

    std::array<std::atomic<int>, voxchord::MidiVoiceState::maxVoices> activeMidiNotes; // UI に出す押鍵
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

    // パラメータの値への参照。コンストラクタで APVTS から取得する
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
