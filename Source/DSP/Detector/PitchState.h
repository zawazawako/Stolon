#pragma once

#include <cstdint>

namespace voxchord
{
// 追跡器の状態。holding は有効な観測が途切れ、保持の時間だけ前のピッチを保っている間。記録の数字は 0〜2
enum class TrackState { idle = 0, tracking = 1, holding = 2 };

// エンジンがブロックごとに作るピッチと診断の値。検出器の値は、最後に解析したフレームのもの
struct PitchState
{
    // ハーモニーと Lead Tune が読む値
    float correctionInputPitchHz = 0.0f; // ハーモニーが使うピッチ。保持中は前の値のまま、追跡が idle に戻ると 0
    // Lead Tune が使うピッチ。倍音の補正だけをかけ、平滑化しない。有効な観測でなければ 0
    float tunePitchHz = 0.0f;
    bool voiced = false; // periodic で、追跡が idle でない
    TrackState trackState = TrackState::idle;

    // ここから下は表示・テスト・診断用。音には影響しない

    // 検出器の出力
    float inputRmsDb = -100.0f; // 高域通過フィルタをかける前の入力の RMS (dBFS)
    float rawPitchHz = 0.0f; // YIN のピッチ。RMS ゲートにかかったときや谷がないときは 0
    float correctedPitchHz = 0.0f; // 倍音の補正をかけたピッチ。有効な観測でなければ 0
    float displayStablePitchHz = 0.0f; // correctionInputPitchHz をさらに平滑化した表示用のピッチ

    // 診断: Character の Amount。範囲に収めた値と、平滑化した値
    float characterAmountRaw = 0.0f;
    float characterAmountSmoothed = 0.0f;

    float confidence = 0.0f; // 1 - 範囲内で最も深い d'
    int harmonicCorrectionMode = 0; // 0 は補正なし。2 と 3 は 1/2 倍と 1/3 倍、-2 と -3 は 2 倍と 3 倍

    // 周期性のゲートと d' の記録。d' の -1 は範囲外か値なし
    bool periodic = false; // DetectorGateMode で決める周期性のゲート
    float selectedDipValue = -1.0f; // 選んだ周期の d'
    // 選んだ周期の 1/2 倍・2 倍・3 倍と、前のピッチの周期の近くで最も小さい d'
    float dPrimeAtHalf = -1.0f;
    float dPrimeAtDouble = -1.0f;
    float dPrimeAtTriple = -1.0f;
    float dPrimeAtPrevious = -1.0f;

    // 診断: 最も低い音の声部 (代表) の比と、比のクリップの回数
    float representativePitchRatioRaw = 0.0f; // 制限する前の比
    float representativePitchRatioClamped = 0.0f; // 使っているエンジンの範囲に制限した比
    uint32_t ratioClampHitCount = 0;
    // 診断: 声部 0 の PSOLA の分析マークの数。prepare() からの累計
    uint32_t psolaMarkCount = 0;
    uint32_t psolaMarkFallbackCount = 0;
    uint32_t psolaMarkSlipCount = 0;
    // Lead Tune がこのブロックで使ったピッチ。音程を直さなかったブロックでは 0
    float leadPitchHz = 0.0f;
    // Lead Tune がこのブロックで目指す半音 (Hz)。音程を直さなかったブロックでは 0
    float leadTargetHz = 0.0f;
};
} // namespace voxchord
