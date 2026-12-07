#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include <juce_audio_basics/juce_audio_basics.h>

#include "MidiVoiceState.h"
#include "PsolaShifter.h"
#include "WhitenedPeriodicity.h"
#include "YinDifference.h"

namespace voxchord
{
// エンジンがブロックごとに作るピッチと診断の値。Debug の UI とテスト用の道具が読む
// 検出器の値は、最後に解析したフレームのもの
struct PitchState
{
    // 検出器の出力
    float inputRmsDb = -100.0f; // 高域通過フィルタをかける前の入力の RMS (dBFS)
    float rawPitchHz = 0.0f; // YIN のピッチ。RMS ゲートにかかったときや谷がないときは 0
    float correctedPitchHz = 0.0f; // 倍音の補正をかけたピッチ。有効な観測でなければ 0
    float displayStablePitchHz = 0.0f; // correctionInputPitchHz をさらに平滑化した表示用のピッチ
    float correctionInputPitchHz = 0.0f; // ハーモニーが使うピッチ。保持中は前の値のまま、追跡が idle に戻ると 0
    float stablePitchHz = 0.0f; // displayStablePitchHz と同じ値
    float harmonyPitchHz = 0.0f; // correctionInputPitchHz と同じ値
    // Lead Tune が使うピッチ。倍音の補正だけをかけ、平滑化しない。有効な観測でなければ 0
    float tunePitchHz = 0.0f;

    // 診断: ハーモニーの比が目標に追いつく 1 サンプルあたりの係数と、Character の効き具合
    float ratioSmoothingCoefficient = 0.0f;
    float characterAmountRaw = 0.0f;
    float characterAmountSmoothed = 0.0f;
    float characterDeltaRms = 0.0f; // Character をかける前後の差
    float characterDeltaPeak = 0.0f;
    float characterDeltaRatioDb = -100.0f; // 差の RMS を入力の RMS との比にしたもの

    float confidence = 0.0f; // 1 - 範囲内で最も深い d'
    bool voiced = false; // periodic で、追跡が idle でない
    int harmonicCorrectionMode = 0; // 0 は補正なし。2 と 3 は 1/2 倍と 1/3 倍、-2 と -3 は 2 倍と 3 倍

    // 追跡器の状態と d' の記録。d' は記録用で、-1 は範囲外か値なし
    bool periodic = false; // DetectorGateMode で決める周期性のゲート
    int trackState = 0; // 0 idle, 1 tracking, 2 holding
    float selectedDipValue = -1.0f; // 選んだ周期の d'
    // 選んだ周期の 1/2 倍・2 倍・3 倍と、前のピッチの周期の近くで最も小さい d'
    float dPrimeAtHalf = -1.0f;
    float dPrimeAtDouble = -1.0f;
    float dPrimeAtTriple = -1.0f;
    float dPrimeAtPrevious = -1.0f;
    int characterModeRaw = 0; // 診断: 受け取った Character のモードと、範囲に収めた値
    int characterModeSanitized = 0;

    // 診断: 最も低い音の声部を代表として見る。音には影響しない
    float windowPitchHz = 0.0f; // 窓方式のシフターの窓の長さを決めるピッチ
    int representativeVoiceMidiNote = -1; // -1 は鳴っている声部なし
    int representativeGrainWindowSamples = 0; // 代表の声部の、窓方式のシフターの窓の長さ
    float representativePitchRatioRaw = 0.0f; // 制限する前の比
    float representativePitchRatioClamped = 0.0f; // 使っているエンジンの範囲に制限した比
    float outputPeriodToWindowRatio = 0.0f; // 目標の音の周期と窓の長さの比
    uint32_t ratioClampHitCount = 0;
    // 診断: 声部 0 の PSOLA の分析マークの数。prepare() からの累計
    uint32_t psolaMarkCount = 0;
    uint32_t psolaMarkFallbackCount = 0;
    uint32_t psolaMarkSlipCount = 0;
    // 診断: 代表の声部の wet を零交差で測った周波数と、目標の音とのずれ (セント)
    float wetZeroCrossingHz = 0.0f;
    float wetZeroCrossingCentsDeviation = 0.0f;
    // Lead Tune がこのブロックで使ったピッチと、それを速いピッチで測ったか。音程を直さなかったブロックでは 0
    float leadPitchHz = 0.0f;
    bool leadPitchFast = false;
    // Lead Tune がこのブロックで目指す半音 (Hz)。音程を直さなかったブロックでは 0
    float leadTargetHz = 0.0f;
};

// 検出器の設定。プロセス全体で共有し、テスト用の道具やリプレイのハーネスで比べるのに使う
// ユーザーには見えない。SimplePitchDetector::prepare() で読む。既定はプラグインの動作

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

// Lead Tune の音のヒステリシス (セント)。ユーザーには見えない設定で、エンジンの prepare() で読む
// 直したリードは、ピッチが今の半音から 50 + H セント離れるまでその半音を保つ
// プラグインは 20 を使う。0 にすると毎ブロック最も近い半音を選ぶ
void setLeadNoteHysteresisCents (float cents) noexcept;
float getLeadNoteHysteresisCents() noexcept;

// Lead Tune の速いピッチ (ミリ秒)。テスト用の設定で、エンジンの prepare() で読む
// 既定の 0 では検出器のピッチでリードの音程を直す。このピッチはリードのシフターが読む音より約 10 ms 古く、
// ホップごとにしか変わらない
// 0 より大きくすると、最新の入力からこの時間だけ前を中心にした短い区間で、ブロックごとにリードのピッチを測り直す
// 探すのは検出器のピッチの +-150 セントの周期だけ (LeadPitchRefiner)。有声かどうかとオクターブは検出器が決め、
// ハーモニーには影響しない
void setLeadFastPitchCentreMs (float ms) noexcept;
float getLeadFastPitchCentreMs() noexcept;

// リプレイのハーネス専用で、プラグインは設定しない。検出器の出力の代わりに、与えたピッチの列 (正解ピッチ) で
// ハーモニーを動かす。歪みが検出の誤りから来ているかを確かめるのに使う
// エンジンの最後の reset() から hopSamples 入力サンプルごとに 1 要素
// hz が 0 以下の要素は検出器のピッチのまま。voiced (nullptr でもよい) は 1 か 0 で有声と無声を強制し、-1 で検出器のまま
// 検出器そのものは変わらず動く。配列は読むエンジンより長く生きていること。hz == nullptr で無効になる
void setPitchOverrideTrack (const float* hz, const signed char* voiced, int count, int hopSamples) noexcept;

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
// SimplePitchDetector::prepare() で読む。既定は無効
void setDetectorFrameLogging (bool enabled) noexcept;
bool getDetectorFrameLogging() noexcept;

// テスト用の道具専用で、プラグインは設定しない。フレームの記録で、正解の周期の倍数の d' を測るための正解ピッチ
// 並びは setPitchOverrideTrack と同じで、エンジンの最後の reset() から hopSamples 入力サンプルごとに 1 要素
// 0 以下の要素は探らない。hz == nullptr で無効になる。配列は読むエンジンより長く生きていること
// 検出器の出力は変わらない
void setDipProbeTrack (const float* hz, int count, int hopSamples) noexcept;

// 窓方式のシフターの自己診断の結果。固定の窓と入力に同期した窓の 2 通りを測る
struct PitchShifterSelfTestModeSummary
{
    bool hasRun = false;
    bool passed = false;
    float maxErrorCents = 0.0f;
    float worstInputHz = 0.0f;
    float worstRatio = 0.0f;
    float worstActualRatio = 0.0f;
    float worstMeasuredHz = 0.0f;
};

struct PitchShifterSelfTestSummary
{
    PitchShifterSelfTestModeSummary fixedWindow;
    PitchShifterSelfTestModeSummary inputSyncedWindow;
};

// render に渡す 1 区間分の設定。プロセッサがパラメータから読んで詰める
struct RenderSettings
{
    int voiceLimit = MidiVoiceState::maxVoices;
    float spread = 0.0f;
    float tune = 0.0f;
    float glide = 0.0f;
    int characterMode = 0;
    float characterAmountRaw = 0.0f;
    float characterAmountSmoothed = 0.0f;
    bool leadTuneEnabled = false;
    // プラグインは常に true。false では窓方式のシフターでハーモニーを作る。テスト用の道具だけが使う
    bool psolaEnabled = true;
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
    static PitchShifterSelfTestSummary getPitchShifterSelfTestSummary() noexcept;

    void render (const juce::AudioBuffer<float>& dryInput,
                 juce::AudioBuffer<float>& wetOutput,
                 juce::AudioBuffer<float>& tunedLeadOutput,
                 const MidiVoiceState::NoteSnapshot& activeNotes,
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

        int lastMidiNote = -1;
        bool wasActive = false;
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
        float delayOffsetSamples = 0.0f; // Character の声部ごとの遅れ。窓方式のシフターだけが使う
        CharacterBiquad characterFilter1;
        CharacterBiquad characterFilter2;
        CharacterBiquad characterFilter3;
        // 窓方式のシフターの 2 つの窓の長さ。窓が一周するたびに目標の長さへ近づける
        int windowSamplesA = 1024;
        int windowSamplesB = 1024;
    };

    // 入力のピッチの検出器。YIN でフレームごとに周期を求め、倍音の補正と追跡器を通して PitchState にまとめる
    class SimplePitchDetector final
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
        void clearContinuityHistory() noexcept;
        // tau の +-3% で最も小さい d'。範囲外なら -1
        float lowestDPrimeNear (float tau, int maxLag) const noexcept;
        // lowestDPrimeNear と同じ範囲を whitenedDPrime で探す。範囲外なら -1
        float lowestWhitenedNear (float tau, int maxLag) const noexcept;
        // continuity の規則で選び直した整数の lag。規則が当てはまらなければ currentTau を返す
        int chooseContinuityTau (int currentTau, float deepestValue, int minLag, int maxLag) const noexcept;
        static float computeRmsDb (const std::array<float, 2048>& frame) noexcept;
        static float getParabolicOffset (float previous, float current, float next) noexcept;
        static float centsBetween (float a, float b) noexcept;
        static float smoothFrequencyLog (float previous, float target, float alpha) noexcept;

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
        // 追跡器と一緒に消す (clearTracking、reset)。clearContinuityHistory() では消さない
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

    static int countActiveVoices (const MidiVoiceState::NoteSnapshot& activeNotes, int voiceLimit) noexcept;
    static float getPanForVoice (int activeIndex, int activeCount, float spread) noexcept;
    static float getPitchRatioForNote (int midiNote, float inputFrequencyHz) noexcept;
    static float applyTuneToRatio (float pitchRatio, float tune) noexcept;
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
    static float getCharacterDelayOffsetSamples (int slot, int characterMode, float characterAmount, double sampleRate) noexcept;
    static void configureCharacterTone (VoicePitchState& voice, int slot, int characterMode, float characterAmount, double sampleRate, float lfoPhase) noexcept;
    static float applyCharacterTone (VoicePitchState& voice, float sample, int slot, int characterMode, float characterAmount) noexcept;
    static void setPeakingFilter (VoicePitchState::CharacterBiquad& filter, float frequencyHz, float gainDb, float q, double sampleRate) noexcept;
    static void setHighShelfFilter (VoicePitchState::CharacterBiquad& filter, float frequencyHz, float gainDb, float q, double sampleRate) noexcept;
    static void setHighPassFilter (VoicePitchState::CharacterBiquad& filter, float frequencyHz, float q, double sampleRate) noexcept;
    static float applySoftSaturation (float sample, float drive, float amount) noexcept;
    // 窓方式のシフター
    static int getFixedPitchWindowSamples (double sampleRate) noexcept;
    static int getInputSyncedPitchWindowSamples (float inputFrequencyHz, double sampleRate) noexcept;
    static int getLimitedPitchWindowSamples (int currentWindowSamples, int targetWindowSamples) noexcept;
    static float getWindowPitchSmoothingCoefficient (int samples, double sampleRate) noexcept;
    static float smoothFrequencyLog (float previous, float target, float alpha) noexcept;
    static float readMonoInput (const juce::AudioBuffer<float>& input, int sample) noexcept;
    static float wrapPhase (float phase) noexcept;
    static float windowGain (float phase) noexcept;

    float updateWindowPitchHz (float correctionInputPitchHz, int samples) noexcept;
    void updateWetZeroCrossing (float sampleValue) noexcept;
    void resetVoice (VoicePitchState& voice) noexcept;
    float readDelayLine (float delaySamples) const noexcept;
    float renderPitchShiftedSample (VoicePitchState& voice,
                                    float glideCoefficient,
                                    float delayOffsetSamples,
                                    int targetWindowSamples) noexcept;

    // 窓方式のシフターの比の範囲と窓の長さ
    static constexpr float minPitchRatio = 0.25f;
    static constexpr float maxPitchRatio = 8.0f;
    static constexpr float ratioSmoothingAlpha = 0.35f;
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

    // Lead Tune の速いピッチ (setLeadFastPitchCentreMs)。最近の入力を保ち、参照 (検出器のピッチ) の近くで
    // 1 周期分の正規化した二乗差から周期を測る。探す範囲にオクターブを含めないので、短い区間でもオクターブを誤らない
    class LeadPitchRefiner final
    {
    public:
        void prepare (double sampleRate) noexcept;
        void reset() noexcept;
        void push (const juce::AudioBuffer<float>& input) noexcept;
        // referenceHz の近くのピッチ。最新のサンプルから centreSamples 前を中心にした区間で測る
        // 区間が未来のサンプルを要るときは中心を後ろにずらす
        // 最も深い点が範囲の端にあるか十分深くなければ 0 を返し、呼び出し側は referenceHz を使う
        float refine (float referenceHz, float centreSamples) noexcept;

        static constexpr float searchCents = 150.0f;
        static constexpr float maxNormalisedDifference = 0.35f;
        static constexpr float minWindowSeconds = 0.003f;
        static constexpr float highpassHz = 60.0f;

    private:
        static constexpr int bufferSize = 8192; // 2 のべき乗。96 kHz で 85 ms 以上
        std::array<float, bufferSize> ring {};
        std::array<float, bufferSize> segment {};
        int writePosition = 0;
        double sampleRateHz = 48000.0;
        float highpassCoefficient = 0.0f;
        float highpassPreviousInput = 0.0f;
        float highpassPreviousOutput = 0.0f;
    };

    LeadPitchRefiner leadPitchRefiner;
    float leadFastPitchCentreMs = 0.0f; // prepare() で読む
    // Character の Vowel でフォルマントを揺らす LFO の位相。声部ごとに 1 つ、ブロックごとに進める
    std::array<float, MidiVoiceState::maxVoices> characterLfoPhases {};
    SimplePitchDetector pitchDetector;
    juce::AudioBuffer<float> delayBuffer; // 窓方式のシフターが読む入力の遅延線
    // PSOLA はハーモニーの声部だけに使う。直したリードは常に窓方式のシフターを使う
    // リードは dry の代わりに鳴るので、遅れが短く音程の切り替えが速い窓方式のほうが自然に聞こえる
    std::array<PsolaShifter, MidiVoiceState::maxVoices> psolaVoiceShifters;
    std::array<float, MidiVoiceState::maxVoices> psolaTargetRatios {};
    std::array<float, MidiVoiceState::maxVoices> psolaCurrentRatios {};
    // PSOLA の声部ごとに、目標の f0 の 0.6 倍で高域通過フィルタをかける
    // 出力の基音より低い成分はマークの使い回しで出る側帯波なので、欲しい倍音を削らずに落とせる
    std::array<VoicePitchState::CharacterBiquad, MidiVoiceState::maxVoices> psolaHighpassFilters {};
    // PsolaShifter::setVoicedAmount に渡す有声と無声。検出器の voiced をそのまま使う
    bool psolaVoicedState = false;
    juce::AudioBuffer<float> psolaScratch; // ch0 はモノの入力、ch1..maxVoices はハーモニーの声部
    float lastDetectedInputFrequencyHz = 0.0f;
    float windowPitchHz = 0.0f; // 窓の長さを決めるピッチ。correctionInputPitchHz を平滑化したもの
    // reset() からの入力のサンプル数。setPitchOverrideTrack と setDipProbeTrack の位置に使う
    std::int64_t renderedSamples = 0;
    PitchState pitchState;

    // 診断
    uint32_t ratioClampHitCount = 0; // prepare() でだけ 0 に戻す。PANIC や reset() では消さない
    // 代表の声部の wet の零交差
    int wetZeroCrossingTrackedSlot = -1;
    double wetZeroCrossingLocalSampleIndex = 0.0;
    double wetZeroCrossingLastCrossingSampleIndex = -1.0;
    float wetZeroCrossingPreviousSample = 0.0f;
    float wetZeroCrossingEstimatedHz = 0.0f;

    int delayBufferSize = 0;
    int writeIndex = 0; // delayBuffer の書き込み位置
    int pitchWindowSamples = 1024; // 固定の窓の長さ
    int minimumDelaySamples = 128; // 窓の読み出し位置の最小の遅れ。約 4 ms
    double currentSampleRate = 44100.0;
};

} // namespace voxchord
