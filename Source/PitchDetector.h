#pragma once

#include <array>
#include <cstdint>

#include <juce_audio_basics/juce_audio_basics.h>

#include "PitchState.h"
#include "WhitenedPeriodicity.h"
#include "YinDifference.h"

namespace voxchord
{
// 検出器の設定。プロセス全体で共有し、テスト用の道具やリプレイのハーネスで比べるのに使う
// ユーザーには見えない。PitchDetector::prepare() で読む。既定はプラグインの動作

// 周期性のゲートの決め方
enum class DetectorGateMode
{
    single,     // フレームごとに判定する。RMS が -45 dBFS 以上、confidence が 0.75 以上、ピッチが範囲内なら周期的
                // 0.7.1 までの規則
    hysteresis  // 有効な観測で開き、confidence が 0.55 未満になるか RMS ゲートにかかると閉じる
                // 0.7.2 からのプラグインの規則。聴き比べで決めた
};

const char* getDetectorGateModeName (DetectorGateMode mode) noexcept;
void setDetectorGateMode (DetectorGateMode mode) noexcept;
DetectorGateMode getDetectorGateMode() noexcept;

// CMNDF の谷から周期を選ぶ規則。プラグインは設定しないので、常に既定の continuity を使う
enum class DetectorPeriodRule
{
    firstBelowThreshold, // candidateThreshold を下回る最初の谷。0.7.0 までの規則
    ratio,               // candidateThreshold を下回り、かつ
                         // ratioRuleFactor x (最も深い谷 + ratioRuleEpsilon) 以下の最初の谷
    continuity           // firstBelowThreshold で選び、前の有効なフレームの lag の近くの谷が
                         // 十分深い間はそちらを使う。プラグインの規則
};

const char* getDetectorPeriodRuleName (DetectorPeriodRule rule) noexcept;
void setDetectorPeriodRule (DetectorPeriodRule rule) noexcept;
DetectorPeriodRule getDetectorPeriodRule() noexcept;

// フレームの記録に白色化した d' (d'w) を加える。テスト用の道具だけが設定し、検出器の判断には使わない
enum class DetectorWhitening
{
    off = 0,
    flat, // 帯域のゲインを 1 にする。d' と尺度が合っているかの確認用
    cut   // 帯域のパワーの 10% を超える帯域を減衰させる (WhitenedPeriodicity)
};

const char* getDetectorWhiteningName (DetectorWhitening mode) noexcept;
void setDetectorWhitening (DetectorWhitening mode) noexcept;
DetectorWhitening getDetectorWhitening() noexcept;

// 倍音の補正を使うか。既定は使う
void setDetectorHarmonicCorrection (bool enabled) noexcept;
bool getDetectorHarmonicCorrection() noexcept;

// テスト用の道具だけが読む、検出器のフレームごとの記録。プラグインは読まない
// prepare() より前に setDetectorFrameLogging (true) を設定したときだけ埋まる
// 谷は 0.6 より低い d' の極小値。lag は解析レートのサンプル数。T_o は正解ピッチの周期
struct DetectorFrameDiagnostics
{
    static constexpr int maxDips = 24;
    static constexpr int probeCount = 7; // T_o x 1/3, 1/2, 2/3, 1, 3/2, 2, 3
    uint32_t frameIndex = 0;   // reset からの解析フレームの番号。0 はまだなし
    float analysisRateHz = 0.0f;
    bool rmsGated = false;
    float rmsDb = -100.0f;
    int minLag = 0;
    int maxLag = 0;
    bool fallbackUsed = false; // candidateThreshold を下回る谷がなく、範囲全体の最小値で選んだ
    float selectedLag = -1.0f; // rawPitchHz の元になった補間後の lag。-1 はなし
    float selectedValue = -1.0f;
    int deepestLag = -1;       // [minLag, maxLag] で d' が最も小さい lag
    float deepestValue = -1.0f;
    float probeHz = 0.0f;      // probe に使う正解ピッチ。0 はなし
    std::array<float, probeCount> probe {}; // T_o x m の +-3% で最も小さい d'。-1 は値なし
    int dipCount = 0;          // 見つけた谷の数。maxDips を超えることがあり、記録するのは最初の maxDips 個
    std::array<float, maxDips> dipLag {};   // 放物線で補間した lag
    std::array<float, maxDips> dipValue {};
    // 白色化した d' (setDetectorWhitening)。-1 は値なしで、白色化が off ならすべて -1
    int whitening = 0;                                // 0 off, 1 flat, 2 cut
    std::array<float, probeCount> whitenedProbe {};   // T_o x m の +-3% で最も小さい d'w
    std::array<float, maxDips> dipWhitened {};        // 谷の整数の lag の +-3% で最も小さい d'w
};

// テスト用の道具専用で、プラグインは設定しない。解析フレームごとに DetectorFrameDiagnostics を記録する
// PitchDetector::prepare() で読む。既定は無効
void setDetectorFrameLogging (bool enabled) noexcept;
bool getDetectorFrameLogging() noexcept;

// 入力のピッチの検出器。YIN でフレームごとに周期を求め、倍音の補正と追跡器を通して PitchState にまとめる
class PitchDetector final
{
public:
    void prepare (double sampleRate); // メモリを確保するので noexcept にしない
    void reset() noexcept;
    void setHarmonicCorrectionEnabled (bool shouldBeEnabled) noexcept; // 自己診断だけが使う
    PitchState processBlock (const juce::AudioBuffer<float>& input) noexcept;
    // フレームの記録。テスト用の道具だけが使う
    void setProbeHz (float hz) noexcept { probeHz = hz; }
    const DetectorFrameDiagnostics& getFrameDiagnostics() const noexcept { return frameDiagnostics; }

private:
    void analyseFrame() noexcept;
    float detectPitchYin() noexcept;
    float correctHarmonicPitch (float rawPitchHz) noexcept;
    void updatePeriodicState (bool validObservation, float confidence, bool rmsGated) noexcept;
    void acceptObservation (float candidatePitchHz) noexcept;
    void enterHolding() noexcept;
    void clearTracking() noexcept;
    void clearHarmonicCorrectionHistory() noexcept;
    // values (d' か d'w) のうち、tau の +-3% で最も小さい値。範囲外なら -1
    static float lowestValueNear (const std::array<float, 2048>& values, float tau, int maxLag) noexcept;
    // continuity の規則で選び直した整数の lag。規則が当てはまらなければ currentTau を返す
    int chooseContinuityTau (int currentTau, float deepestValue, int minLag, int maxLag) const noexcept;
    static float computeRmsDb (const std::array<float, 2048>& frame) noexcept;
    static float getParabolicOffset (float previous, float current, float next) noexcept;
    static float centsBetween (float a, float b) noexcept;

    // フレームとホップは解析レートのサンプル数
    static constexpr int frameLength = 2048;
    static constexpr int hopSize = 512;
    static constexpr float minFrequencyHz = 80.0f;
    static constexpr float maxFrequencyHz = 900.0f;
    static constexpr float rmsGateDb = -45.0f;
    // 有効な観測: RMS ゲートを通り、ピッチが範囲内で、confidence がこの値以上
    static constexpr float confidenceThreshold = 0.75f;
    static constexpr float veryHighConfidenceThreshold = 0.9f;
    static constexpr float smoothingAlpha = 0.2f; // 表示用のピッチだけに使う
    static constexpr float correctionFastAttackAlpha = 0.7f; // correctionInputPitchHz のフレームごとの平滑化
    static constexpr float holdTimeMs = 100.0f; // 有効な観測がこの時間ないと追跡を idle に戻す
    // 有声の判定と周期の選択は別に行う
    // 有声: 範囲内で最も深い CMNDF の谷が 1 - confidenceThreshold (0.25) より低い
    // 周期: candidateThreshold を下回る最初の谷
    // 0.30 は、合成した低い男声の母音 (E2-E3, a/i/u/e/o) で高すぎる誤りが出ない最大の値
    // バンドの音がかぶった入力でオクターブ下の誤りを 29.4% から 1.6% に減らした (0040 snr6、検出器の高域通過フィルタあり)
    static constexpr float candidateThreshold = 0.30f;
    // DetectorPeriodRule::ratio (テスト用) と、continuity の規則のヒステリシスの帯と離れる条件で使う
    // オフラインの比較で基準にした値。どの値も単独ではすべての基準を満たさなかった
    static constexpr float ratioRuleFactor = 20.0f;
    static constexpr float ratioRuleEpsilon = 0.003f;
    // continuity の規則 (0.7.1 からのプラグインの規則) の定数
    // 追っている谷の d' がこの値までなら、フレームの最も深い谷が浅い間は追っている谷に留まる (ヒステリシスの帯)
    // candidateThreshold を下回り d' が continuityLeaveRatio x (追っている谷の d' + ratioRuleEpsilon) 以下の短い lag の谷があれば、そちらへ移る
    // 追う幅は repeatedRawCents、帯のゲートは ratioRuleFactor、入る条件は candidateThreshold
    static constexpr float continuityStayThreshold = 0.45f;
    static constexpr float continuityLeaveRatio = 4.0f;
    // 検出器だけにかける高域通過フィルタ。PSOLA、dry、出力の経路には通さない
    // 4 次のバターワースで、双二次フィルタ 2 段
    // 120 Hz は E2-G#2 のシンセベースの基音をほぼ落とし、C3-D3 の声の基音は残す
    // 150 Hz では C3-D3 の合成した i と u の母音でオクターブ上の誤りが出た
    static constexpr float detectorHighpassHz = 120.0f;
    static constexpr std::array<double, 2> detectorHighpassQ { 0.5411961, 1.3065630 };
    // 88.2 kHz 以上では間引いた信号で検出する。フレーム、ホップ、lag の範囲と上の定数を
    // 44.1 kHz や 48 kHz で測ったときと同じに保つため
    // 間引きの倍率は、レートがこの値を下回る最小の 2 のべき乗
    static constexpr double maxAnalysisRateHz = 80000.0;
    // 間引く前の折り返し防止の低域通過フィルタ。4 次のバターワース (Q は上と同じ) で、解析レートの 0.25 倍
    // 解析レートのナイキストで約 24 dB、カットオフに折り返す周波数で約 38 dB 下がる
    // 声の f0 を決める成分は 5 kHz より下にある
    static constexpr double antiAliasCutoffRatio = 0.25;
    // 倍音の補正: とても高い confidence で参照からこれ以上離れたピッチは、補正せず新しい音とみなす
    static constexpr float newNoteCents = 350.0f;
    // DetectorGateMode::hysteresis (0.7.2 からのプラグインのゲート) でゲートを閉じる confidence
    // この値と 0.75 の間のフレームではゲートは開いたままで、ピッチは更新せず前の値を保つ
    // 100 ms の保持が切れると追跡は終わる
    static constexpr float hysteresisOffConfidence = 0.55f;
    // candidateThreshold を下回る谷がないとき、範囲全体の最小値を探す
    // 後の lag は、それまでの最小よりこの値を超えて深くなければ選ばない
    static constexpr float fallbackMinimumTolerance = 0.02f;
    static constexpr float correctionNearCents = 120.0f; // 補正の候補は参照からこの範囲内に限る
    static constexpr float repeatedRawCents = 80.0f; // 前のフレームと一致するとみなす幅
    static constexpr int correctionConfirmationFrames = 2; // 同じ補正がこのフレーム数続いたら採用する
    // とても高い confidence で一致するフレームがこの数続いたら補正しない
    static constexpr int highConfidenceRawFramesForUnlock = 3;

    double sampleRateHz = 44100.0;   // ホストのレート。保持の時間はホストのサンプルで数える
    double analysisRateHz = 44100.0; // sampleRateHz / decimationFactor。lag と Hz はこのレートで計算する
    int decimationFactor = 1;
    int decimationPhase = 0;
    int writeIndex = 0;
    int samplesUntilAnalysis = hopSize;
    int samplesSinceAccepted = 0; // 最後の有効な観測からのホストのサンプル数
    enum class TrackState { idle = 0, tracking = 1, holding = 2 };
    TrackState trackState = TrackState::idle;
    bool periodicOn = false;
    // テスト用の設定。prepare() で読む
    DetectorGateMode gateMode = DetectorGateMode::hysteresis;
    DetectorPeriodRule periodRule = DetectorPeriodRule::continuity;
    bool harmonicCorrectionSetting = true;
    // 倍音の補正の参照。途切れていない有効なフレームの並びの中で、補正の候補が出ず、
    // 前のフレームと repeatedRawCents 以内で一致した最新のフレームの生のピッチ (0 はなし)
    float correctionReferenceHz = 0.0f;
    float lastUnproposedRawHz = 0.0f; // 補正の候補が出なかった前のフレームのピッチ (0 はなし)
    int correctionCandidateMode = 0;
    int correctionCandidateFrames = 0;
    int highConfidenceRawFrames = 0;
    // continuity の規則が使う、最新の有効なフレームの lag (解析レート、0 はなし)
    // どの規則でも記録するが、読むのは continuity の規則だけ
    // 追跡器と一緒に消す (clearTracking、reset)。clearHarmonicCorrectionHistory() では消さない
    float continuityLag = 0.0f;
    int holdSamples = 4410;
    bool harmonicCorrectionEnabled = true;
    float previousRawPitchHz = 0.0f;
    PitchState state; // processBlock が返す値。検出器の分だけを埋める
    // 倍精度の転置直接形 II の双二次フィルタ。高いサンプルレートでは 120 Hz の極が z = 1 に近いため
    struct DetectorBiquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        float process (float input) noexcept
        {
            const auto x = static_cast<double> (input);
            const auto y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return static_cast<float> (y);
        }
    };
    std::array<DetectorBiquad, 2> detectorHighpass {};
    std::array<DetectorBiquad, 2> antiAliasLowpass {}; // decimationFactor > 1 のときだけ使う
    // 高域通過フィルタをかける前の入力。RMS ゲートだけが使う
    // 高域通過フィルタで薄くなった低い声がゲートにかからないようにする
    std::array<float, frameLength> rawRingBuffer {};
    std::array<float, frameLength> ringBuffer {}; // 高域通過フィルタをかけた入力。YIN が使う
    std::array<float, frameLength> analysisFrame {}; // ringBuffer を時間順に並べたもの
    std::array<float, frameLength> difference {}; // YIN の差分関数
    std::array<float, frameLength> cmndf {}; // 累積平均で正規化した差分関数 d'
    // 差分関数の計算方式。prepare() で getYinKernel() から読む
    YinKernel yinKernel = YinKernel::fft;
    YinDifferenceFft yinFft;
    // フレームの記録。テスト用の道具だけが使う
    // 谷はこの値より低い d' の極小値。オフラインで比べた規則の上限で最も高い 0.5 に余裕を足した値
    static constexpr float diagnosticDipCeiling = 0.6f;
    void recordFrameDiagnostics (int minLag, int maxLag, int bestTau, float interpolatedTau,
                                 float selectedValue, bool fallbackUsed) noexcept;
    bool frameLoggingEnabled = false;
    float probeHz = 0.0f;
    DetectorFrameDiagnostics frameDiagnostics;
    // フレームの記録だけに使う白色化した d'。検出器の判断には使わない
    DetectorWhitening whitening = DetectorWhitening::off;
    WhitenedPeriodicity whitened;
    std::array<float, frameLength> whitenedDPrime {};
};
} // namespace voxchord
