#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

// TD-PSOLA のピッチシフター。モノラルの 1 声部ぶんで、ハーモニーの声部ごとに 1 つ使う。
// メモリは prepare() でだけ確保する。processBlock() は確保もロックもしない。
//
// 仕組み。時間は伸縮せず、ピッチだけを変える
//  - 分析の印: 入力の周期 P ごとに置く。位置は「前の印 + P」の ±P/4 の範囲で探す。
//    約 700 Hz のローパスを通したガイドの山のうち高いもの最大 4 つから、
//    直前 1 周期の入力が前の印の直前 1 周期と最もよく相関するものを選ぶ。
//    ただし最も高い山がそれより 1.25 倍以上高ければ、最も高い山を選ぶ。
//    前の印や山がないとき、相関が 0.5 未満のときは、ガイドの最大値の位置にする。
//  - 合成の印: 同じ時間軸に、出力の周期 P / 比 ごとに置く。
//  - 合成の印ごとに、最も近い分析の印のまわりを Hann 窓で切り出し、窓と一緒に出力のリングに足す。
//    出力は足した窓の和で割って正規化する。
//  - 粒の左半分の幅 H = max(P, min(出力の周期, cap × P))。右半分の幅は rightHalfWidthFactor × H。
//    cap = 1 は低レイテンシで、比が 1 / (1 + rightHalfWidthFactor) より下だと粒の間に隙間ができる。
//    cap >= 1 / minRatio なら隙間はできないが、レイテンシとにじみが増える。
//
// レイテンシは prepare() の設定ごとに一定:
//    latency = 左半分の最大 + 右半分の最大 + 最長の周期 / 2 + 64
// 最悪の値は minInputF0Hz と minPitchRatio で前もって決める。
// 山の探索に要る先読みは、粒の右半分を待つ間に済む。
// 最長の周期 / 2 の分があるので、どの合成の印も半周期以内にある分析の印を使える。粒の中身の遅れは平均 0 になる。
// 右半分を短くすると、スペクトルの鋭さと引き換えにレイテンシが減る。

namespace voxchord
{
// 分析の印の決め方。ユーザーのパラメータではなくテスト用の設定で、prepare() に渡す。プラグインは correlation を使う
// highestPeak は 0.6.9 より前の規則で、比較のために残している (VoxChordReplay --psola-marks)
enum class PsolaMarkRule
{
    highestPeak = 0,
    correlation = 1
};

const char* getPsolaMarkRuleName (PsolaMarkRule rule) noexcept;

// 診断: 分析の印の数。音声の処理は読まない。prepare() からの数で、reset() では消えない
struct PsolaMarkStats
{
    uint32_t marks = 0;      // 確定した分析の印
    uint32_t fallbacks = 0;  // correlation の規則のもとで、ガイドの最大値で決めた印
    uint32_t slips = 0;      // 予測した位置 (前の印 + P) から 0.1 周期より離れた印
};

class PsolaShifter final
{
public:
    void prepare (double sampleRate, PsolaMarkRule markRuleToUse = PsolaMarkRule::correlation);
    void reset() noexcept;

    // 比が 1 より大きいと上げる。比は 1/16〜8 (HarmonyVoice が収めている)。次に置く粒から効く
    void setTargetPitchRatio (float ratio) noexcept;

    // 検出した入力の基本周波数。0 以下なら前の値を保つ
    void setInputPitchHz (float f0Hz) noexcept;

    // 有声と無声の切り替え。1 はピッチを変えた音、0 はレイテンシを合わせた dry をそのまま出す。
    // 子音や息のピッチは変えない。約 15 ms でクロスフェードする
    void setVoicedAmount (float amount) noexcept;

    void processBlock (const float* input, float* output, int numSamples) noexcept;

    // 診断
    const PsolaMarkStats& getMarkStats() const noexcept { return markStats; }
    void resetMarkStats() noexcept { markStats = {}; }

private:
    void advanceMarksAndGrains() noexcept;
    void seedFirstMarkGuess() noexcept;
    void finalizeReadyMarks() noexcept;
    std::int64_t strongestGuidePeak (std::int64_t guess, int searchHalf) const noexcept;
    std::int64_t bestCorrelatedPeak (std::int64_t guess, int searchHalf) const noexcept;
    struct GuidePeaks;
    GuidePeaks highestGuidePeaks (std::int64_t guess, int searchHalf) const noexcept;
    double inputEnergy (std::int64_t start, int length) const noexcept;
    double normalizedCorrelation (std::int64_t referenceStart, double referenceEnergy,
                                  std::int64_t candidateStart, int length) const noexcept;
    void placeReadyGrains() noexcept;
    void placeGrain (std::int64_t analysisMark, double synthMark,
                     int leftHalfWidth, int rightHalfWidth, float gain) noexcept;
    int currentGrainHalfWidth() const noexcept;
    float grainGainFor (int leftHalfWidth, int rightHalfWidth, double periodOut) const noexcept;

    static constexpr int ringSizePow2 = 17; // 131072 サンプル。44.1 kHz で約 3 秒
    static constexpr int ringSize = 1 << ringSizePow2;
    static constexpr int ringMask = ringSize - 1;
    static constexpr int maxStoredMarks = 16;
    static constexpr float absoluteMinRatio = 1.0f / 16.0f;
    static constexpr float absoluteMaxRatio = 8.0f;

    // 粒の幅とレイテンシの設定 (B50)。44.1 kHz で wet の遅れは約 23.7 ms
    // - 入力の f0 の下限を 90 Hz として、最長の周期を決める
    // - 粒の半幅の上限は入力の 1 周期 (cap)。1 より大きくすると、元の周期が出力に戻って音程が揺れた (0.3.2)
    // - 窓の右半分 (未来側) を左半分の 0.5 倍にして遅れを短くする
    static constexpr float minInputF0Hz = 90.0f;
    static constexpr float grainCapPeriods = 1.0f;
    static constexpr float rightHalfWidthFactor = 0.5f;

    // 分析の印を相関で選ぶときの定数。値は 2026-11-30 の録音 (テイクと音の組が 106) で決めた
    // - 候補 4 つ: 制限なしと同じ結果。2 つではずれが 2 % を超える組が 2 つ残った。
    //   無声の区間での計算量も抑える。1 つの範囲にガイドの山が最大 92 ある
    // - 0.5: 安定した有声の印では、最良の相関が下位 1 % でも 0.93 を超えた。
    //   ガイドの最大値に戻るのは無声のフレームと音の変わり目だけ
    // - 1.25: 最も高い山が、最も相関の高い山よりこれだけ高ければ最も高い山に移る。
    //   最大値の規則が安定していた所で、その印から 0.15 周期より離れた印が 7.9 % から 2.4 % に減った。
    //   ずれが 2 % を超える組はなかった。1.5 では 3.6 % 残った
    // - markSlipFraction: 診断で slips と数える距離。周期に対する割合
    static constexpr int maxMarkCandidates = 4;
    static constexpr double minMarkCorrelation = 0.5;
    static constexpr float markReanchorRatio = 1.25f;
    static constexpr double markSlipFraction = 0.1;

    // 印の候補にするガイドの山。高い順
    struct GuidePeaks
    {
        std::int64_t positions[maxMarkCandidates] = {};
        float heights[maxMarkCandidates] = {};
        int count = 0;
    };

    // reset() からの通し番号で読み書きするリング。添字は通し番号の下位 ringSizePow2 ビット
    struct Ring
    {
        std::vector<float> samples;

        void allocate() { samples.assign (ringSize, 0.0f); }
        void clear() noexcept { std::fill (samples.begin(), samples.end(), 0.0f); }
        float& operator[] (std::int64_t position) noexcept { return samples[static_cast<size_t> (position & ringMask)]; }
        float operator[] (std::int64_t position) const noexcept { return samples[static_cast<size_t> (position & ringMask)]; }
    };

    // 入力の側
    Ring inputRing;
    Ring guideRing; // 入力に約 700 Hz の 1 次ローパスをかけたもの。山の探索に使う
    // 出力の側。粒を足していき、取り出すときに窓の和で割る
    Ring outputRing;
    Ring outputWindowSumRing;

    // 確定した分析の印。古い順に最大 maxStoredMarks 個
    struct MarkHistory
    {
        std::int64_t positions[maxStoredMarks] = {};
        int count = 0;

        void clear() noexcept { count = 0; }
        void push (std::int64_t mark) noexcept; // いっぱいなら最も古い印を捨てる
        std::int64_t latest() const noexcept { return count > 0 ? positions[count - 1] : -1; } // なければ -1
        int countPlaceable (int rightHalfWidth, std::int64_t writePos) const noexcept;
        std::int64_t nearestPlaceable (std::int64_t position, int placeableCount) const noexcept;
    };

    MarkHistory analysisMarks;

    double sampleRateHz = 44100.0;
    double inputPeriodSamples = 0.0;   // 最初に有声のピッチが来るまで 0
    double minPeriodSamples = 32.0;
    double maxPeriodSamples = 512.0;
    float currentRatio = 1.0f;
    float guideCoefficient = 0.1f;
    float guideState = 0.0f;

    // 遅い音量の正規化 (約 250 ms)。wet の RMS を入力の RMS に合わせる。
    // 暗い声を高く上げたときのように、素材によって変わる音量の低下を補う。粒ごとの固定のゲインは別にかける
    struct LevelMatcher
    {
        float inputEnergy = 0.0f;
        float outputEnergy = 0.0f;
        float gain = 1.0f;

        void reset() noexcept { inputEnergy = 0.0f; outputEnergy = 0.0f; gain = 1.0f; }
        void update (float blockInputEnergy, float blockOutputEnergy, int numSamples, double sampleRate) noexcept;
    };

    // 有声と無声のクロスフェードの量。1 で wet だけ、0 で同じ遅れの dry だけ
    struct VoicedCrossfade
    {
        float target = 1.0f;
        float smoothed = 1.0f;
        float coefficient = 0.01f;

        void reset() noexcept { target = 1.0f; smoothed = 1.0f; }
        float next() noexcept { smoothed += coefficient * (target - smoothed); return smoothed; } // 1 サンプル進める
    };

    LevelMatcher levelMatcher;
    VoicedCrossfade voiced;

    int maxGrainHalfWidth = 0;
    int searchHalfMax = 0;
    int latencySamples = 0;

    // 位置はすべて reset() から数えたサンプルの通し番号
    std::int64_t writePos = 0;         // 書き込んだサンプルの数
    double nextMarkGuess = -1.0;       // 次の分析の印の予測位置
    double nextSynthMark = -1.0;       // 次の合成の印の位置
    PsolaMarkRule markRule = PsolaMarkRule::correlation;
    PsolaMarkStats markStats;
};

} // namespace voxchord
