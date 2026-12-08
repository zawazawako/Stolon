#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace voxchord
{
// 窓方式のピッチシフター。Lead Tune が使う
// 入力の遅延線を位相が半周期ずれた 2 つの窓で読み、読み出しの遅れを比に応じて動かして音程を変える
// 窓の長さは入力の周期の 6 倍に合わせ、位相が一周したときだけ変える
class WindowShifter final
{
public:
    void prepare (double sampleRate, int maxBlockSize); // メモリを確保するので noexcept にしない
    void reset() noexcept;

    // 窓の長さを決めるピッチをブロックごとに更新し、目標の窓の長さを返す
    int updateWindowLength (float inputPitchHz, int samples) noexcept;
    // 鳴り始め。位相と窓の長さを初期化し、比を ratio から始める
    void start (float ratio, int windowSamples) noexcept;
    // 位相・比・窓の長さを鳴っていないときの値に戻す。遅延線は消さない
    void clearVoice() noexcept;
    void setTargetRatio (float ratio) noexcept { targetPitchRatio = ratio; }

    // 1 サンプルごとに write → processSample (鳴らすときだけ) → advance の順に呼ぶ
    void write (float input) noexcept { delayBuffer.setSample (0, writeIndex, input); }
    float processSample (float ratioCoefficient, int targetWindowSamples) noexcept;
    void advance() noexcept { writeIndex = (writeIndex + 1) % delayBufferSize; }

    // 比の範囲
    static constexpr float minPitchRatio = 0.25f;
    static constexpr float maxPitchRatio = 8.0f;

#if JUCE_DEBUG
    // 起動時の自己診断。比を固定してサイン波をずらし、出力の周波数を調べて DBG に出す。Debug ビルドだけ
    static void runSelfTest();
#endif

private:
    static int getFixedPitchWindowSamples (double sampleRate) noexcept;
    static int getInputSyncedPitchWindowSamples (float inputFrequencyHz, double sampleRate) noexcept;
    static int getLimitedPitchWindowSamples (int currentWindowSamples, int targetWindowSamples) noexcept;
    static float getWindowPitchSmoothingCoefficient (int samples, double sampleRate) noexcept;
    static float wrapPhase (float phase) noexcept;
    static float windowGain (float phase) noexcept;
    // 窓の位相がこのサンプルで一周したか。位相は逆向きにも進む。自己テストも使う
    static bool didPhaseWrap (float previous, float current, float phaseDelta) noexcept;
    float updateWindowPitchHz (float correctionInputPitchHz, int samples) noexcept;
    float readDelayLine (float delaySamples) const noexcept;

    static constexpr float fixedPitchWindowSeconds = 0.018f; // 入力のピッチがないときの窓の長さ
    static constexpr float inputSyncedPitchWindowCycles = 6.0f; // 入力の周期の 6 倍
    static constexpr int inputSyncedMinWindowSamples = 256;
    static constexpr int inputSyncedMaxWindowSamples = 4096;
    static constexpr float windowPitchSmoothingSeconds = 0.15f;
    // 窓が一周するたびに変えてよい長さの上限
    static constexpr float maxWindowChangeRatioPerGrain = 1.25f;
    static constexpr int maxWindowChangeSamplesPerGrain = 512;

    // 2 つの窓の位相 (0..1) と長さ
    float phaseA = 0.0f;
    float phaseB = 0.5f;
    int windowSamplesA = 1024;
    int windowSamplesB = 1024;
    float currentPitchRatio = 1.0f;
    float targetPitchRatio = 1.0f;

    juce::AudioBuffer<float> delayBuffer; // 入力の遅延線
    int delayBufferSize = 0;
    int writeIndex = 0;
    int pitchWindowSamples = 1024; // 固定の窓の長さ
    int minimumDelaySamples = 128; // 読み出し位置の最小の遅れ。約 4 ms
    float windowPitchHz = 0.0f; // 窓の長さを決めるピッチ。correctionInputPitchHz を平滑化したもの
    double currentSampleRate = 44100.0;
};
} // namespace voxchord
