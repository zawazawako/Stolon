#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include <juce_audio_basics/juce_audio_basics.h>

#include "MidiVoiceState.h"
#include "PitchDetector.h"
#include "PsolaShifter.h"

namespace voxchord
{
// Lead Tune の音のヒステリシス (セント)。ユーザーには見えない設定で、エンジンの prepare() で読む
// 直したリードは、ピッチが今の半音から 50 + H セント離れるまでその半音を保つ
// プラグインは 20 を使う。0 にすると毎ブロック最も近い半音を選ぶ
void setLeadNoteHysteresisCents (float cents) noexcept;
float getLeadNoteHysteresisCents() noexcept;

// リプレイのハーネス専用で、プラグインは設定しない。検出器の出力の代わりに、与えたピッチの列 (正解ピッチ) で
// ハーモニーを動かす。歪みが検出の誤りから来ているかを確かめるのに使う
// エンジンの最後の reset() から hopSamples 入力サンプルごとに 1 要素
// hz が 0 以下の要素は検出器のピッチのまま。voiced (nullptr でもよい) は 1 か 0 で有声と無声を強制し、-1 で検出器のまま
// 検出器そのものは変わらず動く。配列は読むエンジンより長く生きていること。hz == nullptr で無効になる
void setPitchOverrideTrack (const float* hz, const signed char* voiced, int count, int hopSamples) noexcept;

// テスト用の道具専用で、プラグインは設定しない。フレームの記録で、正解の周期の倍数の d' を測るための正解ピッチ
// 並びは setPitchOverrideTrack と同じで、エンジンの最後の reset() から hopSamples 入力サンプルごとに 1 要素
// 0 以下の要素は探らない。hz == nullptr で無効になる。配列は読むエンジンより長く生きていること
// 検出器の出力は変わらない
void setDipProbeTrack (const float* hz, int count, int hopSamples) noexcept;

// render に渡す 1 区間分の設定。プロセッサがパラメータから読んで詰める
struct RenderSettings
{
    float spread = 0.0f;
    float tune = 0.0f;
    float glide = 0.0f;
    int characterMode = 0;
    float characterAmountRaw = 0.0f;
    float characterAmountSmoothed = 0.0f;
    bool leadTuneEnabled = false;
};

// ハーモニーのエンジン。入力のピッチを検出し、押鍵の声部ごとに音程を変えたハーモニー (wet) と、
// Lead Tune で音程を直したリードを作る
class SimpleChoirEngine final
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;
    // 起動時の自己診断。結果は DBG に出す
    static void runPitchDetectorSelfTest();
    static void runPitchShifterSelfTest();

    void render (const juce::AudioBuffer<float>& dryInput,
                 juce::AudioBuffer<float>& wetOutput,
                 juce::AudioBuffer<float>& leadOutput,
                 const MidiVoiceState::NoteSnapshot& activeNotes, // 声部数の上限より後ろのスロットは空 (enforceVoiceLimit)
                 const RenderSettings& settings) noexcept;
    float getLastDetectedInputFrequencyHz() const noexcept { return lastDetectedInputFrequencyHz; }
    PitchState getPitchState() const noexcept { return pitchState; }
    // テスト用の道具だけが使う。render() と同じスレッドから呼ぶ
    const DetectorFrameDiagnostics& getDetectorFrameDiagnostics() const noexcept { return pitchDetector.getFrameDiagnostics(); }

private:
    // 声部 1 つの状態
    struct VoicePitchState
    {
        // Character の音色に使う双二次フィルタ (転置直接形 II)
        struct CharacterBiquad
        {
            void reset() noexcept
            {
                z1 = 0.0f;
                z2 = 0.0f;
            }

            void setIdentity() noexcept
            {
                b0 = 1.0f;
                b1 = 0.0f;
                b2 = 0.0f;
                a1 = 0.0f;
                a2 = 0.0f;
            }

            float process (float input) noexcept
            {
                const auto output = b0 * input + z1;
                z1 = b1 * input - a1 * output + z2;
                z2 = b2 * input - a2 * output;
                return output;
            }

            float b0 = 1.0f;
            float b1 = 0.0f;
            float b2 = 0.0f;
            float a1 = 0.0f;
            float a2 = 0.0f;
            float z1 = 0.0f;
            float z2 = 0.0f;
        };

        bool sounding = false; // 鳴り始めからリリースが終わるまで true
        int lastCharacterMode = -1; // モードが変わったらフィルタの状態を消す
        // Character の Digital のサンプルホールド
        float decimatorHoldValue = 0.0f;
        int decimatorHoldCounter = 0;
        // 窓方式のシフターの 2 つの窓の位相 (0..1)
        float phaseA = 0.0f;
        float phaseB = 0.5f;
        float currentPitchRatio = 1.0f;
        float targetPitchRatio = 1.0f;
        float envelopeGain = 0.0f;
        float targetEnvelopeGain = 0.0f;
        float leftGain = 0.0f;
        float rightGain = 0.0f;
        float monoGain = 0.0f; // 出力がモノのときのゲイン
        CharacterBiquad characterFilter1;
        CharacterBiquad characterFilter2;
        CharacterBiquad characterFilter3;
        // 窓方式のシフターの 2 つの窓の長さ。窓が一周するたびに目標の長さへ近づける
        int windowSamplesA = 1024;
        int windowSamplesB = 1024;
    };


    static int countActiveVoices (const MidiVoiceState::NoteSnapshot& activeNotes) noexcept;
    static float getPanForVoice (int activeIndex, int activeCount, float spread) noexcept;
    static float getPitchRatioForNote (int midiNote, float inputFrequencyHz) noexcept;
    static float getGlideCoefficient (float glide, double sampleRate) noexcept;
    static float getLeadRetuneCoefficient (float tune, double sampleRate) noexcept;
    static float getNoteTransitionRatioCoefficient (double sampleRate) noexcept;
    static float getEnvelopeCoefficient (float timeSeconds, double sampleRate) noexcept;
    static int sanitizeCharacterMode (int characterMode) noexcept;
    static float getChromaticLeadPitchRatio (float inputFrequencyHz) noexcept;
    // 音のヒステリシスつきの getChromaticLeadPitchRatio。note (MIDI ノート番号、-1 はなし) を、
    // ピッチが 50 + hysteresisCents 離れるまで保ち、離れたら更新する
    static float getChromaticLeadPitchRatioWithHysteresis (float inputFrequencyHz, float hysteresisCents, int& note) noexcept;
    // Character
    static float getCharacterPitchRatio (int slot, int characterMode, float characterAmount) noexcept;
    static float getCharacterGain (int slot, int characterMode, float characterAmount) noexcept;
    static void configureCharacterTone (VoicePitchState& voice, int slot, int characterMode, float characterAmount, double sampleRate, float lfoPhase) noexcept;
    static float applyCharacterTone (VoicePitchState& voice, float sample, int characterMode, float characterAmount) noexcept;
    static void setPeakingFilter (VoicePitchState::CharacterBiquad& filter, float frequencyHz, float gainDb, float q, double sampleRate) noexcept;
    static void setHighShelfFilter (VoicePitchState::CharacterBiquad& filter, float frequencyHz, float gainDb, float q, double sampleRate) noexcept;
    static void setHighPassFilter (VoicePitchState::CharacterBiquad& filter, float frequencyHz, float q, double sampleRate) noexcept;
    static float applySoftSaturation (float sample, float drive, float amount) noexcept;
    // 窓方式のシフター
    static int getFixedPitchWindowSamples (double sampleRate) noexcept;
    static int getInputSyncedPitchWindowSamples (float inputFrequencyHz, double sampleRate) noexcept;
    static int getLimitedPitchWindowSamples (int currentWindowSamples, int targetWindowSamples) noexcept;
    static float getWindowPitchSmoothingCoefficient (int samples, double sampleRate) noexcept;
    static float wrapPhase (float phase) noexcept;
    static float windowGain (float phase) noexcept;
    // 窓の位相がこのサンプルで一周したか。位相は逆向きにも進む。自己テストも使う
    static bool didPhaseWrap (float previous, float current, float phaseDelta) noexcept;

    // 診断とテスト用の道具の入口。render から呼ぶ
    void setDetectorProbeForBlock() noexcept;
    void applyPitchOverride() noexcept;
    void publishBlockDiagnostics (const MidiVoiceState::NoteSnapshot& activeNotes,
                                  const RenderSettings& settings,
                                  float inputFrequencyHz) noexcept;

    float updateWindowPitchHz (float correctionInputPitchHz, int samples) noexcept;
    void resetVoice (VoicePitchState& voice) noexcept;
    float readDelayLine (float delaySamples) const noexcept;
    float renderPitchShiftedSample (VoicePitchState& voice, float glideCoefficient, int targetWindowSamples) noexcept;

    // 窓方式のシフターの比の範囲と窓の長さ
    static constexpr float minPitchRatio = 0.25f;
    static constexpr float maxPitchRatio = 8.0f;
    static constexpr bool useInputSyncedPitchWindowByDefault = true;
    static constexpr float fixedPitchWindowSeconds = 0.018f;
    static constexpr float inputSyncedPitchWindowCycles = 6.0f; // 入力の周期の 6 倍
    static constexpr int inputSyncedMinWindowSamples = 256;
    static constexpr int inputSyncedMaxWindowSamples = 4096;
    static constexpr float windowPitchSmoothingSeconds = 0.15f;
    // 窓が一周するたびに変えてよい長さの上限
    static constexpr float maxWindowChangeRatioPerGrain = 1.25f;
    static constexpr int maxWindowChangeSamplesPerGrain = 512;

    // 比とエンベロープの時間
    static constexpr float noteTransitionRatioSmoothingSeconds = 0.008f; // 比が目標に追いつく最短の時間
    static constexpr float voiceAttackSeconds = 0.008f;
    static constexpr float voiceReleaseSeconds = 0.012f;
    static constexpr float leadAttackSeconds = 0.006f;
    static constexpr float leadReleaseSeconds = 0.010f;
    static constexpr float voiceEnvelopeSilenceThreshold = 0.0001f; // エンベロープがこれ以下になった声部を止める
    static constexpr float baseVoiceGain = 0.45f;

    // ハーモニーの声部ごとの PSOLA の設定
    // 入力の f0 の下限を 90 Hz として遅れを決める。44.1 kHz で wet の遅れは約 23.7 ms
    // 窓の右半分 (未来側) を左半分の 0.5 倍にして遅れを短くする
    static constexpr float psolaMinF0Hz = 90.0f;
    static constexpr float psolaRightHalfFactor = 0.5f;
    static constexpr float psolaGrainCapPeriods = 1.0f; // 粒の半幅の上限を入力の 1 周期にする低遅延のモード
    static constexpr float psolaMinPitchRatio = 1.0f / 16.0f;
    static constexpr float psolaMaxPitchRatio = 8.0f;

    std::array<VoicePitchState, MidiVoiceState::maxVoices> voiceStates {};

    // Lead Tune
    VoicePitchState leadVoiceState;
    int leadNote = -1;              // 音のヒステリシスで保っている半音 (-1 はなし)
    float leadNoteHysteresisCents = 0.0f; // prepare() で読む
    // Character の Vowel でフォルマントを揺らす LFO の位相。声部ごとに 1 つ、ブロックごとに進める
    std::array<float, MidiVoiceState::maxVoices> characterLfoPhases {};
    PitchDetector pitchDetector;
    juce::AudioBuffer<float> delayBuffer; // 窓方式のシフターが読む入力の遅延線
    // PSOLA はハーモニーの声部だけに使う。直したリードは常に窓方式のシフターを使う
    // リードは dry の代わりに鳴るので、遅れが短く音程の切り替えが速い窓方式のほうが自然に聞こえる
    std::array<PsolaShifter, MidiVoiceState::maxVoices> psolaVoiceShifters;
    std::array<float, MidiVoiceState::maxVoices> psolaTargetRatios {};
    std::array<float, MidiVoiceState::maxVoices> psolaCurrentRatios {};
    // PSOLA の声部ごとに、目標の f0 の 0.6 倍で高域通過フィルタをかける
    // 出力の基音より低い成分はマークの使い回しで出る側帯波なので、欲しい倍音を削らずに落とせる
    std::array<VoicePitchState::CharacterBiquad, MidiVoiceState::maxVoices> psolaHighpassFilters {};
    juce::AudioBuffer<float> psolaScratch; // ch0 はモノの入力、ch1..maxVoices はハーモニーの声部
    float lastDetectedInputFrequencyHz = 0.0f;
    float windowPitchHz = 0.0f; // 窓の長さを決めるピッチ。correctionInputPitchHz を平滑化したもの
    // reset() からの入力のサンプル数。setPitchOverrideTrack と setDipProbeTrack の位置に使う
    std::int64_t renderedSamples = 0;
    PitchState pitchState;

    // 診断
    uint32_t ratioClampHitCount = 0; // prepare() でだけ 0 に戻す。PANIC や reset() では消さない

    int delayBufferSize = 0;
    int writeIndex = 0; // delayBuffer の書き込み位置
    int pitchWindowSamples = 1024; // 固定の窓の長さ
    int minimumDelaySamples = 128; // 窓の読み出し位置の最小の遅れ。約 4 ms
    double currentSampleRate = 44100.0;
};

} // namespace voxchord
