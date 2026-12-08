#pragma once

#include <array>
#include <cstdint>

#include <juce_audio_basics/juce_audio_basics.h>

#include "DSP/Shifter/HarmonyVoice.h"
#include "DSP/Shifter/LeadTuner.h"
#include "DSP/MidiVoiceState.h"
#include "DSP/Detector/PitchDetector.h"

namespace voxchord
{
// テスト用の道具が比べるための設定。ユーザーには見えず、プラグインは既定値のまま使う。エンジンの prepare() で読む
// 正解ピッチの 2 つの表は、エンジンの最後の reset() から hopSamples 入力サンプルごとに 1 要素
// 配列は読むエンジンより長く生きていること
struct EngineTestSettings
{
    DetectorSettings detector;
    PsolaMarkRule psolaMarkRule = PsolaMarkRule::correlation;

    // Lead Tune の音のヒステリシス (セント)。0〜50
    // 直したリードは、ピッチが今の半音から 50 + H セント離れるまでその半音を保つ
    // プラグインは 20 を使う。0 にすると毎ブロック最も近い半音を選ぶ
    float leadNoteHysteresisCents = 20.0f;

    // リプレイのハーネス専用。検出器の出力の代わりに、与えたピッチの列 (正解ピッチ) でハーモニーを動かす
    // 歪みが検出の誤りから来ているかを確かめるのに使う。検出器そのものは変わらず動く
    // hz が 0 以下の要素は検出器のピッチのまま。voiced (nullptr でもよい) は 1 か 0 で有声と無声を強制し、-1 で検出器のまま
    // hz == nullptr で無効
    const float* pitchOverrideHz = nullptr;
    const signed char* pitchOverrideVoiced = nullptr;
    int pitchOverrideCount = 0;
    int pitchOverrideHopSamples = 0;

    // フレームの記録で、正解の周期の倍数の d' を測るための正解ピッチ。検出器の出力は変わらない
    // 0 以下の要素は探らない。hz == nullptr で無効
    const float* dipProbeHz = nullptr;
    int dipProbeCount = 0;
    int dipProbeHopSamples = 0;
};

// render に渡す 1 区間分の設定。プロセッサがパラメータから読んで詰める
struct RenderSettings
{
    float spread = 0.0f;
    float tune = 0.0f;
    float glide = 0.0f;
    int characterMode = 1; // 1〜4 (Warm・Bright・Vowel・Digital)
    float characterAmountRaw = 0.0f;
    float characterAmountSmoothed = 0.0f;
    bool leadTuneEnabled = false;
};

// ハーモニーのエンジン。入力のピッチを検出し、押鍵の声部ごとに音程を変えたハーモニー (wet) と、
// Lead Tune で音程を直したリードを作る
class ChoirEngine final
{
public:
    void prepare (double sampleRate, int maxBlockSize, const EngineTestSettings& settings = {});
    void reset() noexcept;

    // dryInput と leadOutput は 1 チャンネル。wetOutput は声部ごとにパンをかけるので 2 チャンネル
    void render (const juce::AudioBuffer<float>& dryInput,
                 juce::AudioBuffer<float>& wetOutput,
                 juce::AudioBuffer<float>& leadOutput,
                 const MidiVoiceState::NoteSnapshot& activeNotes, // 声部数の上限より後ろのスロットは空 (enforceVoiceLimit)
                 const RenderSettings& settings) noexcept;
    PitchState getPitchState() const noexcept { return pitchState; }
    // テスト用の道具だけが使う。render() と同じスレッドから呼ぶ
    const DetectorFrameDiagnostics& getDetectorFrameDiagnostics() const noexcept { return pitchDetector.getFrameDiagnostics(); }

private:
    static int countActiveVoices (const MidiVoiceState::NoteSnapshot& activeNotes) noexcept;
    static float getPanForVoice (int activeIndex, int activeCount, float spread) noexcept;
    static float getGlideCoefficient (float glide, double sampleRate) noexcept;
    static float getNoteTransitionRatioCoefficient (double sampleRate) noexcept;

    // 診断とテスト用の道具の入口。render から呼ぶ
    void setDetectorProbeForBlock() noexcept;
    void applyPitchOverride() noexcept;
    void publishBlockDiagnostics (const MidiVoiceState::NoteSnapshot& activeNotes,
                                  const RenderSettings& settings,
                                  float inputFrequencyHz) noexcept;

    static constexpr float noteTransitionRatioSmoothingSeconds = 0.008f; // 比が目標に追いつく最短の時間

    PitchDetector pitchDetector;

    // Lead Tune。直したリードは窓方式のシフターを使う
    // リードは dry の代わりに鳴るので、遅れが短く音程の切り替えが速い窓方式のほうが自然に聞こえる
    LeadTuner leadTuner;
    // ハーモニーの声部は PSOLA を使う
    std::array<HarmonyVoice, MidiVoiceState::maxVoices> harmonyVoices;
    juce::AudioBuffer<float> voiceScratch; // 処理中の声部の出力
    EngineTestSettings testSettings;
    // reset() からの入力のサンプル数。正解ピッチの表の位置に使う
    std::int64_t renderedSamples = 0;
    PitchState pitchState;

    // 診断
    uint32_t ratioClampHitCount = 0; // prepare() でだけ 0 に戻す。PANIC や reset() では消さない

    bool prepared = false;
    double currentSampleRate = 44100.0;
};

} // namespace voxchord
