#pragma once

#include "DSP/DspBasics.h"
#include "DSP/MidiVoiceState.h"
#include "DSP/Shifter/PsolaShifter.h"

namespace voxchord
{
// ハーモニーの声部 1 つ。PSOLA で入力の音程を変え、高域通過フィルタ・Character・エンベロープ・パンをかけて出力に足す
// エンジンは押鍵のスロットごとに 1 つ持ち、ブロックごとに play か release、processBlock、mixInto の順に呼ぶ
class HarmonyVoice final
{
public:
    void prepare (int slotIndex, double sampleRate, PsolaMarkRule markRule); // メモリを確保するので noexcept にしない
    // PSOLA も含めてすべての状態を消す
    void reset() noexcept;

    // Character の LFO をブロック分進める。鳴っていない声部も進めるので、弾き直した音も揺れ続ける
    void advanceCharacterLfo (int samples) noexcept;
    // 鍵が押されている。目標の比・パン・ゲイン・音色を決める。鳴り始めなら目標の比から始める
    void play (int midiNote, float inputFrequencyHz, float pan, int characterMode, float characterAmount) noexcept;
    // 鍵が離れている。エンベロープが消えるまでは true を返し、消えたら鳴りの状態を消して false を返す
    bool release() noexcept;

    // PSOLA で音程を変えて output に書く。鳴っていない声部も PSOLA の状態を保つために毎ブロック呼ぶ
    // ratioAlpha はブロック単位の比の追従の係数。voicedAmount が 0 なら子音や息として dry を遅らせて通す
    void processBlock (const float* monoInput, float* output, int samples,
                       float inputFrequencyHz, float ratioAlpha, float voicedAmount) noexcept;
    // processBlock の出力にエンベロープと音色とパンをかけて足す。right が nullptr ならモノ
    void mixInto (const float* shifted, float* left, float* right, int samples,
                  int characterMode, float characterAmount) noexcept;

    float getTargetRatio() const noexcept { return targetRatio; }
    const PsolaMarkStats& getMarkStats() const noexcept { return shifter.getMarkStats(); }

    // Character の種類を 1〜4 に収める。1 Warm、2 Bright、3 Vowel、4 Digital
    static int sanitizeCharacterMode (int characterMode) noexcept;

    // 比の範囲。0.25 未満の深い下げも届くように広く取る
    static constexpr float minPitchRatio = 1.0f / 16.0f;
    static constexpr float maxPitchRatio = 8.0f;

private:
    // Character の音色。声部ごとに少しずつ違う設定にする
    struct CharacterState
    {
        // 種類と Amount から 3 つのフィルタの係数を決める
        void configure (int slot, int mode, float amount, double sampleRate) noexcept;
        // 1 サンプルに音色をかける。Amount で元の音と混ぜる
        float process (float sample, int mode, float amount) noexcept;
        void reset() noexcept;

        // 声部ごとに音程を少しずらす比と、音量を少しばらつかせる係数
        static float getPitchRatio (int slot, int mode, float amount) noexcept;
        static float getGain (int slot, int mode, float amount) noexcept;
        static float applySoftSaturation (float sample, float drive, float amount) noexcept;

        Biquad filter1;
        Biquad filter2;
        Biquad filter3;
        int lastMode = -1; // 種類が変わったらフィルタの状態を消す
        // Digital のサンプルホールド
        float decimatorHoldValue = 0.0f;
        int decimatorHoldCounter = 0;
        // Vowel でフォルマントを揺らす LFO の位相
        float lfoPhase = 0.0f;
    };

    // 鳴りの状態を消す。PSOLA と比と高域通過フィルタと LFO は残す
    void stopSounding() noexcept;

    static float getPitchRatioForNote (int midiNote, float inputFrequencyHz) noexcept;

    static constexpr float attackSeconds = 0.008f;
    static constexpr float releaseSeconds = 0.012f;
    static constexpr float silenceThreshold = 0.0001f; // エンベロープがこれ以下になった声部を止める
    static constexpr float baseGain = 0.45f;

    // PSOLA の設定
    // 入力の f0 の下限を 90 Hz として遅れを決める。44.1 kHz で wet の遅れは約 23.7 ms
    // 窓の右半分 (未来側) を左半分の 0.5 倍にして遅れを短くする
    static constexpr float psolaMinF0Hz = 90.0f;
    static constexpr float psolaRightHalfFactor = 0.5f;
    static constexpr float psolaGrainCapPeriods = 1.0f; // 粒の半幅の上限を入力の 1 周期にする低遅延のモード

    PsolaShifter shifter;
    float targetRatio = 1.0f;
    float currentRatio = 1.0f;
    // 目標の f0 の 0.6 倍で高域通過フィルタをかける
    // 出力の基音より低い成分はマークの使い回しで出る側帯波なので、欲しい倍音を削らずに落とせる
    Biquad highpass;

    bool sounding = false; // 鳴り始めからリリースが終わるまで true
    Envelope envelope;
    float leftGain = 0.0f;
    float rightGain = 0.0f;
    float monoGain = 0.0f; // 出力がモノのときのゲイン
    CharacterState character;

    int slot = 0;
    double currentSampleRate = 44100.0;
};
} // namespace voxchord
