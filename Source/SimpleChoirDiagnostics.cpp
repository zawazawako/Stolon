#include "SimpleChoirEngine.h"

#include <cmath>
#include <limits>
#include <vector>

// エンジンの自己テストと、その計測に使う関数。開発用で、オーディオの処理中には呼ばない
namespace voxchord
{
namespace
{
    // ログに出すピッチの文字列。検出なしは --
    juce::String formatSelfTestPitch (float pitchHz)
    {
        if (pitchHz <= 0.0f)
            return "--";

        return juce::String (pitchHz, 1) + " Hz";
    }

    // 最後に実行したシフターの自己テストの結果
    PitchShifterSelfTestSummary& pitchShifterSelfTestSummary() noexcept
    {
        static PitchShifterSelfTestSummary summary;
        return summary;
    }

    // 倍音補正の種類をログ用の文字列にする
    juce::String describeHarmonicCorrectionMode (int mode)
    {
        switch (mode)
        {
            case 2:  return "raw/2";
            case 3:  return "raw/3";
            case -2: return "raw*2";
            case -3: return "raw*3";
            default: break;
        }

        return "none";
    }

    // measuredHz が expectedHz から何セントずれているか
    float centsError (float measuredHz, float expectedHz)
    {
        if (measuredHz <= 0.0f || expectedHz <= 0.0f)
            return 0.0f;

        return 1200.0f * std::log2 (measuredHz / expectedHz);
    }

    // 負から正へのゼロ交差の平均間隔から周波数を測る
    float measureFrequencyFromPositiveZeroCrossings (const std::vector<float>& samples, double sampleRate)
    {
        if (samples.size() < 2 || sampleRate <= 0.0)
            return 0.0f;

        // 交差の位置。サンプルの間は線形補間で求める
        std::vector<double> crossings;
        crossings.reserve (samples.size() / 64);

        for (size_t index = 1; index < samples.size(); ++index)
        {
            const auto previous = samples[index - 1];
            const auto current = samples[index];

            if (previous < 0.0f && current >= 0.0f)
            {
                const auto denominator = static_cast<double> (current - previous);
                const auto fraction = std::abs (denominator) > 0.0000001
                                          ? static_cast<double> (-previous) / denominator
                                          : 0.0;

                crossings.push_back (static_cast<double> (index - 1) + fraction);
            }
        }

        if (crossings.size() < 2)
            return 0.0f;

        // 周期の平均
        auto periodSum = 0.0;

        for (size_t index = 1; index < crossings.size(); ++index)
            periodSum += crossings[index] - crossings[index - 1];

        const auto averagePeriodSamples = periodSum / static_cast<double> (crossings.size() - 1);

        if (averagePeriodSamples <= 0.0)
            return 0.0f;

        return static_cast<float> (sampleRate / averagePeriodSamples);
    }

    // 値を 1 つずつ受け取り、最小・最大・平均を集計する
    struct RunningStats
    {
        void add (float value) noexcept
        {
            if (count == 0)
            {
                min = value;
                max = value;
            }
            else
            {
                min = juce::jmin (min, value);
                max = juce::jmax (max, value);
            }

            sum += static_cast<double> (value);
            ++count;
        }

        float average() const noexcept
        {
            return count > 0 ? static_cast<float> (sum / static_cast<double> (count)) : 0.0f;
        }

        double sum = 0.0;
        float min = 0.0f;
        float max = 0.0f;
        int count = 0;
    };

    struct SpectralPeak
    {
        float frequencyHz = 0.0f;
        float magnitude = 0.0f;
    };

    // スペクトルの分析結果。大きい順に 5 つのピークと、期待した周波数と測った周波数のビン
    struct SpectralDiagnostics
    {
        std::array<SpectralPeak, 5> topPeaks {};
        SpectralPeak expectedBin;
        SpectralPeak measuredBin;
        float binResolutionHz = 0.0f;
    };

    // 位相が 0〜1 の端で折り返したか。進む向きは phaseDelta の符号で決まる
    bool didPhaseWrap (float previous, float current, float phaseDelta) noexcept
    {
        if (phaseDelta > 0.0f)
            return current < previous;

        if (phaseDelta < 0.0f)
            return current > previous;

        return false;
    }

    // リングバッファ上の 2 つの位置の差。バッファの端をまたいだ分を補正する
    float circularDelta (float current, float previous, int bufferSize) noexcept
    {
        auto delta = current - previous;
        const auto size = static_cast<float> (bufferSize);
        const auto halfSize = size * 0.5f;

        if (delta > halfSize)
            delta -= size;
        else if (delta < -halfSize)
            delta += size;

        return delta;
    }

    // Hann 窓をかけた区間の 1 ビンの振幅を Goertzel 法で求める。窓の和で正規化する
    float goertzelMagnitudeForBin (const std::vector<float>& samples, int startSample, int sampleCount, int bin)
    {
        if (sampleCount <= 1 || bin <= 0)
            return 0.0f;

        const auto omega = juce::MathConstants<double>::twoPi * static_cast<double> (bin) / static_cast<double> (sampleCount);
        const auto coefficient = 2.0 * std::cos (omega);
        auto q0 = 0.0;
        auto q1 = 0.0;
        auto q2 = 0.0;
        auto windowSum = 0.0;

        for (int index = 0; index < sampleCount; ++index)
        {
            const auto window = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi
                                                       * static_cast<double> (index)
                                                       / static_cast<double> (sampleCount - 1));
            const auto value = static_cast<double> (samples[static_cast<size_t> (startSample + index)]) * window;
            q0 = value + coefficient * q1 - q2;
            q2 = q1;
            q1 = q0;
            windowSum += window;
        }

        const auto magnitudeSquared = q1 * q1 + q2 * q2 - coefficient * q1 * q2;
        const auto magnitude = std::sqrt (juce::jmax (0.0, magnitudeSquared));
        return static_cast<float> (magnitude / juce::jmax (1.0, windowSum));
    }

    // 大きい順に並んだ peaks に candidate を入れる。末尾からあふれた 1 つは捨てる
    void insertSpectralPeak (std::array<SpectralPeak, 5>& peaks, SpectralPeak candidate) noexcept
    {
        for (int index = 0; index < static_cast<int> (peaks.size()); ++index)
        {
            if (candidate.magnitude <= peaks[static_cast<size_t> (index)].magnitude)
                continue;

            for (auto move = static_cast<int> (peaks.size()) - 1; move > index; --move)
                peaks[static_cast<size_t> (move)] = peaks[static_cast<size_t> (move - 1)];

            peaks[static_cast<size_t> (index)] = candidate;
            break;
        }
    }

    // 出力の末尾の最大 32768 サンプルについて 20〜4000 Hz のスペクトルを調べる
    SpectralDiagnostics analyseSpectrum (const std::vector<float>& samples,
                                         double sampleRate,
                                         float expectedHz,
                                         float measuredHz)
    {
        SpectralDiagnostics diagnostics;

        if (samples.size() < 4096 || sampleRate <= 0.0)
            return diagnostics;

        const auto analysisSamples = juce::jmin (32768, static_cast<int> (samples.size()));
        const auto startSample = static_cast<int> (samples.size()) - analysisSamples;
        const auto binHz = static_cast<float> (sampleRate / static_cast<double> (analysisSamples));
        const auto minBin = juce::jmax (1, static_cast<int> (std::floor (20.0f / binHz)));
        const auto maxBin = juce::jmin (analysisSamples / 2 - 1, static_cast<int> (std::ceil (4000.0f / binHz)));
        diagnostics.binResolutionHz = binHz;

        // 各ビンの振幅
        std::vector<float> magnitudes (static_cast<size_t> (maxBin + 1), 0.0f);

        for (auto bin = minBin; bin <= maxBin; ++bin)
            magnitudes[static_cast<size_t> (bin)] = goertzelMagnitudeForBin (samples, startSample, analysisSamples, bin);

        // 極大のビンを大きい順に 5 つ残す
        for (auto bin = minBin + 1; bin < maxBin; ++bin)
        {
            const auto previous = magnitudes[static_cast<size_t> (bin - 1)];
            const auto current = magnitudes[static_cast<size_t> (bin)];
            const auto next = magnitudes[static_cast<size_t> (bin + 1)];

            if (current >= previous && current >= next)
                insertSpectralPeak (diagnostics.topPeaks, { static_cast<float> (bin) * binHz, current });
        }

        // 期待した周波数と測った周波数に最も近いビン
        const auto expectedBin = juce::jlimit (minBin, maxBin, juce::roundToInt (expectedHz / binHz));
        const auto measuredBin = juce::jlimit (minBin, maxBin, juce::roundToInt (measuredHz / binHz));
        diagnostics.expectedBin = { static_cast<float> (expectedBin) * binHz, magnitudes[static_cast<size_t> (expectedBin)] };
        diagnostics.measuredBin = { static_cast<float> (measuredBin) * binHz, magnitudes[static_cast<size_t> (measuredBin)] };
        return diagnostics;
    }

    // スペクトルもログに出すテストケース
    bool shouldReportSpectrum (float inputHz, float ratio) noexcept
    {
        return (std::abs (inputHz - 440.0f) < 0.01f && std::abs (ratio - 0.5f) < 0.001f)
            || (std::abs (inputHz - 660.0f) < 0.01f && std::abs (ratio - 0.5f) < 0.001f)
            || (std::abs (inputHz - 880.0f) < 0.01f && std::abs (ratio - 0.5f) < 0.001f)
            || (std::abs (inputHz - 440.0f) < 0.01f && std::abs (ratio - 2.0f) < 0.001f);
    }
}

// 検出器の自己テスト。サイン波を 1 秒ずつ通し、最後のブロックの検出結果をログに出す
void SimpleChoirEngine::runPitchDetectorSelfTest()
{
    SimplePitchDetector detector;
    detector.prepare (48000.0);
    detector.setHarmonicCorrectionEnabled (false);

    constexpr double testSampleRate = 48000.0;
    constexpr int testSamples = 48000;
    constexpr int blockSize = 512;
    constexpr std::array<float, 12> testFrequencies {{
        100.0f, 150.0f, 220.0f, 261.63f, 329.63f, 440.0f,
        523.25f, 600.0f, 659.25f, 700.0f, 800.0f, 880.0f
    }};

    juce::AudioBuffer<float> block (1, blockSize);

    // 1 回目: 100〜880 Hz。倍音補正なし
    DBG ("VoxChord PitchDetector SelfTest: range 80-900 Hz, harmonic correction OFF");

    for (const auto frequencyHz : testFrequencies)
    {
        detector.reset();
        detector.setHarmonicCorrectionEnabled (false);

        auto phase = 0.0;
        PitchState result;

        // サイン波を 1 ブロックずつ作って検出器に通す
        for (int processed = 0; processed < testSamples; processed += blockSize)
        {
            const auto samplesThisBlock = juce::jmin (blockSize, testSamples - processed);
            block.clear();

            for (int sample = 0; sample < samplesThisBlock; ++sample)
            {
                block.setSample (0,
                                 sample,
                                 0.35f * std::sin (static_cast<float> (phase)));

                phase += juce::MathConstants<double>::twoPi * static_cast<double> (frequencyHz) / testSampleRate;

                if (phase >= juce::MathConstants<double>::twoPi)
                    phase -= juce::MathConstants<double>::twoPi;
            }

            result = detector.processBlock (block);
        }

        DBG (juce::String ("SelfTest ") + juce::String (frequencyHz, 2) + " Hz -> Raw: "
             + formatSelfTestPitch (result.rawPitchHz)
             + ", Corrected: " + formatSelfTestPitch (result.correctedPitchHz)
             + ", Stable: " + formatSelfTestPitch (result.displayStablePitchHz)
             + ", Confidence: " + juce::String (result.confidence, 2));
    }

    // 2 回目: 検出範囲の下限 80 Hz の前後。倍音補正を有効にし、補正が働くかをログに出す
    constexpr std::array<float, 9> lowFrequencyTestFrequencies {{
        50.0f, 60.0f, 65.0f, 70.0f, 80.0f, 90.0f, 100.0f, 110.0f, 130.0f
    }};

    DBG ("VoxChord PitchDetector SelfTest (low-freq extension): range 50-130 Hz, harmonic correction ON");

    for (const auto frequencyHz : lowFrequencyTestFrequencies)
    {
        detector.reset();
        detector.setHarmonicCorrectionEnabled (true);

        auto phase = 0.0;
        PitchState result;

        // サイン波を 1 ブロックずつ作って検出器に通す
        for (int processed = 0; processed < testSamples; processed += blockSize)
        {
            const auto samplesThisBlock = juce::jmin (blockSize, testSamples - processed);
            block.clear();

            for (int sample = 0; sample < samplesThisBlock; ++sample)
            {
                block.setSample (0,
                                 sample,
                                 0.35f * std::sin (static_cast<float> (phase)));

                phase += juce::MathConstants<double>::twoPi * static_cast<double> (frequencyHz) / testSampleRate;

                if (phase >= juce::MathConstants<double>::twoPi)
                    phase -= juce::MathConstants<double>::twoPi;
            }

            result = detector.processBlock (block);
        }

        DBG (juce::String ("SelfTest(low) ") + juce::String (frequencyHz, 2) + " Hz -> Raw: "
             + formatSelfTestPitch (result.rawPitchHz)
             + ", Corrected: " + formatSelfTestPitch (result.correctedPitchHz)
             + ", Stable: " + formatSelfTestPitch (result.displayStablePitchHz)
             + ", Confidence: " + juce::String (result.confidence, 2)
             + ", HarmonicCorrection: " + describeHarmonicCorrectionMode (result.harmonicCorrectionMode));
    }
}

// 窓方式のシフターの自己テスト。比を固定してサイン波をずらし、出力の周波数が目標の ±10 セントに収まるかを調べる
void SimpleChoirEngine::runPitchShifterSelfTest()
{
    struct TestCase
    {
        float inputFrequencyHz = 0.0f;
        float ratio = 1.0f;
        bool useInputSyncedWindow = false;
    };

    constexpr double testSampleRate = 48000.0;
    constexpr int maxBlockSize = 512;
    // 1.2 秒流し、最初の 0.35 秒は測らない
    constexpr int totalSamples = 57600;
    constexpr int skipSamples = 16800;
    // 先頭の 9 件は固定長の窓、残りは入力の周期に合わせた窓
    constexpr std::array<TestCase, 44> testCases {{
        { 440.0f, 1.0f },
        { 660.0f, 1.0f },
        { 880.0f, 1.0f },
        { 220.0f, 2.0f },
        { 440.0f, 2.0f },
        { 440.0f, 1.5f },
        { 440.0f, 0.5f },
        { 660.0f, 0.5f },
        { 880.0f, 0.5f },
        { 440.0f, 0.5f, true },
        { 660.0f, 0.5f, true },
        { 880.0f, 0.5f, true },
        { 440.0f, 2.0f, true },
        { 100.0f, 0.5f, true },
        { 100.0f, 0.75f, true },
        { 100.0f, 1.0f, true },
        { 100.0f, 1.5f, true },
        { 100.0f, 2.0f, true },
        { 150.0f, 0.5f, true },
        { 150.0f, 0.75f, true },
        { 150.0f, 1.0f, true },
        { 150.0f, 1.5f, true },
        { 150.0f, 2.0f, true },
        { 220.0f, 0.5f, true },
        { 220.0f, 0.75f, true },
        { 220.0f, 1.0f, true },
        { 220.0f, 1.5f, true },
        { 220.0f, 2.0f, true },
        { 330.0f, 0.5f, true },
        { 330.0f, 0.75f, true },
        { 330.0f, 1.0f, true },
        { 330.0f, 1.5f, true },
        { 330.0f, 2.0f, true },
        { 440.0f, 0.75f, true },
        { 440.0f, 1.0f, true },
        { 440.0f, 1.5f, true },
        { 660.0f, 0.75f, true },
        { 660.0f, 1.0f, true },
        { 660.0f, 1.5f, true },
        { 660.0f, 2.0f, true },
        { 880.0f, 0.75f, true },
        { 880.0f, 1.0f, true },
        { 880.0f, 1.5f, true },
        { 880.0f, 2.0f, true }
    }};

    DBG ("VoxChord PitchShifter SelfTest: fixed ratio, Character=0, Glide disabled, VoiceCount=1 equivalent");
    DBG (juce::String ("VoxChord PitchShifter SelfTest: input-synced window prototype cycles ")
         + juce::String (inputSyncedPitchWindowCycles, 1)
         + ", clamp " + juce::String (inputSyncedMinWindowSamples)
         + "-" + juce::String (inputSyncedMaxWindowSamples)
         + " samples, no empirical ratio correction");

    auto summary = PitchShifterSelfTestSummary {};
    summary.fixedWindow.hasRun = true;
    summary.fixedWindow.passed = true;
    summary.inputSyncedWindow.hasRun = true;
    summary.inputSyncedWindow.passed = true;

    for (const auto testCase : testCases)
    {
        SimpleChoirEngine engine;
        engine.prepare (testSampleRate, maxBlockSize);

        // 声部 0 を発音中にし、比を最初から目標の値にする
        auto& voice = engine.voiceStates[0];
        voice.wasActive = true;
        voice.lastMidiNote = 0;
        voice.phaseA = 0.0f;
        voice.phaseB = 0.5f;
        voice.currentPitchRatio = testCase.ratio;
        voice.targetPitchRatio = testCase.ratio;

        std::vector<float> output;
        output.reserve (totalSamples - skipSamples);

        auto phase = 0.0;
        auto* delay = engine.delayBuffer.getWritePointer (0);

        // 窓の長さを決めて声部に設定する
        const auto windowSamples = testCase.useInputSyncedWindow
                                       ? getInputSyncedPitchWindowSamples (testCase.inputFrequencyHz, testSampleRate)
                                       : engine.pitchWindowSamples;
        const auto inputPeriodSamples = static_cast<float> (testSampleRate / static_cast<double> (testCase.inputFrequencyHz));
        voice.windowSamplesA = windowSamples;
        voice.windowSamplesB = windowSamples;

        // 2 つの読み出し位置 A と B の計測の初期値
        const auto phaseDelta = (1.0f - testCase.ratio) / static_cast<float> (windowSamples);
        const auto baseDelay = static_cast<float> (engine.minimumDelaySamples);
        auto previousPhaseA = voice.phaseA;
        auto previousPhaseB = voice.phaseB;
        auto previousDelayA = baseDelay + previousPhaseA * static_cast<float> (voice.windowSamplesA);
        auto previousDelayB = baseDelay + previousPhaseB * static_cast<float> (voice.windowSamplesB);
        auto previousReadA = static_cast<float> (engine.writeIndex) - previousDelayA;
        auto previousReadB = static_cast<float> (engine.writeIndex) - previousDelayB;
        int lastWrapA = -1;
        int lastWrapB = -1;
        RunningStats delayStepAStats;
        RunningStats delayStepBStats;
        RunningStats readStepAStats;
        RunningStats readStepBStats;
        RunningStats wrapIntervalAStats;
        RunningStats wrapIntervalBStats;

        // 1 サンプルずつ入力を書き込んでシフターを通し、A と B の動きを集計する
        for (int sample = 0; sample < totalSamples; ++sample)
        {
            const auto input = 0.35f * std::sin (static_cast<float> (phase));
            delay[engine.writeIndex] = input;

            // Glide の係数 1 で比をすぐ目標にし、Character の遅延は 0 にする
            const auto shifted = engine.renderPitchShiftedSample (voice, 1.0f, 0.0f, windowSamples);

            // このサンプルでの遅延と読み出し位置
            const auto currentDelayA = baseDelay + voice.phaseA * static_cast<float> (voice.windowSamplesA);
            const auto currentDelayB = baseDelay + voice.phaseB * static_cast<float> (voice.windowSamplesB);
            const auto currentReadA = static_cast<float> ((engine.writeIndex + 1) % engine.delayBufferSize) - currentDelayA;
            const auto currentReadB = static_cast<float> ((engine.writeIndex + 1) % engine.delayBufferSize) - currentDelayB;
            const auto wrappedA = didPhaseWrap (previousPhaseA, voice.phaseA, phaseDelta);
            const auto wrappedB = didPhaseWrap (previousPhaseB, voice.phaseB, phaseDelta);

            // 1 サンプルあたりの遅延と読み出し位置の変化。折り返したサンプルは除く
            if (sample > 0 && ! wrappedA)
            {
                delayStepAStats.add (currentDelayA - previousDelayA);
                readStepAStats.add (circularDelta (currentReadA, previousReadA, engine.delayBufferSize));
            }

            if (sample > 0 && ! wrappedB)
            {
                delayStepBStats.add (currentDelayB - previousDelayB);
                readStepBStats.add (circularDelta (currentReadB, previousReadB, engine.delayBufferSize));
            }

            // 折り返しの間隔
            if (wrappedA)
            {
                if (lastWrapA >= 0)
                    wrapIntervalAStats.add (static_cast<float> (sample - lastWrapA));

                lastWrapA = sample;
            }

            if (wrappedB)
            {
                if (lastWrapB >= 0)
                    wrapIntervalBStats.add (static_cast<float> (sample - lastWrapB));

                lastWrapB = sample;
            }

            if (sample >= skipSamples)
                output.push_back (shifted);

            // 書き込み位置と入力の位相を進める
            engine.writeIndex = (engine.writeIndex + 1) % engine.delayBufferSize;

            phase += juce::MathConstants<double>::twoPi
                   * static_cast<double> (testCase.inputFrequencyHz)
                   / testSampleRate;

            if (phase >= juce::MathConstants<double>::twoPi)
                phase -= juce::MathConstants<double>::twoPi;

            previousPhaseA = voice.phaseA;
            previousPhaseB = voice.phaseB;
            previousDelayA = currentDelayA;
            previousDelayB = currentDelayB;
            previousReadA = currentReadA;
            previousReadB = currentReadB;
        }

        // 出力の周波数をゼロ交差から測り、目標とのずれを求める
        const auto expectedHz = testCase.inputFrequencyHz * testCase.ratio;
        const auto measuredHz = measureFrequencyFromPositiveZeroCrossings (output, testSampleRate);
        const auto errorCents = centsError (measuredHz, expectedHz);
        const auto absoluteErrorCents = std::abs (errorCents);
        const auto actualRatio = testCase.inputFrequencyHz > 0.0f ? measuredHz / testCase.inputFrequencyHz : 0.0f;
        const auto actualRatioOverTarget = testCase.ratio > 0.0f ? actualRatio / testCase.ratio : 0.0f;
        const auto delayStepPerSample = phaseDelta * static_cast<float> (windowSamples);
        const auto theoreticalReadSpeed = 1.0f - delayStepPerSample;
        const auto withinTenCents = std::abs (errorCents) <= 10.0f;
        const auto windowMode = testCase.useInputSyncedWindow ? "input-synced" : "fixed";

        // 窓の種類ごとに最も悪いケースを残す。1 件でも ±10 セントを超えたら FAIL
        auto& modeSummary = testCase.useInputSyncedWindow ? summary.inputSyncedWindow : summary.fixedWindow;

        if (absoluteErrorCents > modeSummary.maxErrorCents)
        {
            modeSummary.maxErrorCents = absoluteErrorCents;
            modeSummary.worstInputHz = testCase.inputFrequencyHz;
            modeSummary.worstRatio = testCase.ratio;
            modeSummary.worstActualRatio = actualRatio;
            modeSummary.worstMeasuredHz = measuredHz;
        }

        if (! withinTenCents)
            modeSummary.passed = false;

        // このケースの結果をログに出す
        DBG (juce::String ("PitchShifterSelfTest input ")
             + juce::String (testCase.inputFrequencyHz, 1) + " Hz"
             + ", ratio " + juce::String (testCase.ratio, 3)
             + ", windowMode " + windowMode
             + " -> expected " + juce::String (expectedHz, 1) + " Hz"
             + ", measured " + juce::String (measuredHz, 2) + " Hz"
             + ", error " + juce::String (errorCents, 2) + " cents"
             + ", actual ratio " + juce::String (actualRatio, 6)
             + ", actual/target " + juce::String (actualRatioOverTarget, 6)
             + ", phaseDelta " + juce::String (phaseDelta, 9)
             + ", delayStep " + juce::String (delayStepPerSample, 6)
             + ", theoreticalReadSpeed " + juce::String (theoreticalReadSpeed, 6)
             + ", measuredDelayStepA avg/min/max/count "
             + juce::String (delayStepAStats.average(), 6) + "/"
             + juce::String (delayStepAStats.min, 6) + "/"
             + juce::String (delayStepAStats.max, 6) + "/"
             + juce::String (delayStepAStats.count)
             + ", measuredDelayStepB avg/min/max/count "
             + juce::String (delayStepBStats.average(), 6) + "/"
             + juce::String (delayStepBStats.min, 6) + "/"
             + juce::String (delayStepBStats.max, 6) + "/"
             + juce::String (delayStepBStats.count)
             + ", measuredReadStepA avg/min/max/count "
             + juce::String (readStepAStats.average(), 6) + "/"
             + juce::String (readStepAStats.min, 6) + "/"
             + juce::String (readStepAStats.max, 6) + "/"
             + juce::String (readStepAStats.count)
             + ", measuredReadStepB avg/min/max/count "
             + juce::String (readStepBStats.average(), 6) + "/"
             + juce::String (readStepBStats.min, 6) + "/"
             + juce::String (readStepBStats.max, 6) + "/"
             + juce::String (readStepBStats.count)
             + ", phaseWrapA count/avg/min/max "
             + juce::String (wrapIntervalAStats.count) + "/"
             + juce::String (wrapIntervalAStats.average(), 3) + "/"
             + juce::String (wrapIntervalAStats.min, 3) + "/"
             + juce::String (wrapIntervalAStats.max, 3)
             + ", phaseWrapB count/avg/min/max "
             + juce::String (wrapIntervalBStats.count) + "/"
             + juce::String (wrapIntervalBStats.average(), 3) + "/"
             + juce::String (wrapIntervalBStats.min, 3) + "/"
             + juce::String (wrapIntervalBStats.max, 3)
             + ", within +/-10 cents: " + juce::String (withinTenCents ? "yes" : "no")
             + ", pitchWindowSamples: " + juce::String (windowSamples)
             + ", fixedPitchWindowSamples: " + juce::String (engine.pitchWindowSamples)
             + ", inputPeriodSamples: " + juce::String (inputPeriodSamples, 3)
             + ", inputSyncedWindowCycles: " + juce::String (inputSyncedPitchWindowCycles, 1)
             + ", minimumDelaySamples: " + juce::String (engine.minimumDelaySamples)
             + ", ratio smoothing/glide disabled: yes");

        if (shouldReportSpectrum (testCase.inputFrequencyHz, testCase.ratio))
        {
            const auto spectrum = analyseSpectrum (output, testSampleRate, expectedHz, measuredHz);
            auto spectrumText = juce::String ("PitchShifterSpectrum input ")
                              + juce::String (testCase.inputFrequencyHz, 1) + " Hz"
                              + ", ratio " + juce::String (testCase.ratio, 3)
                              + ", windowMode " + windowMode
                              + ", expected " + juce::String (expectedHz, 1) + " Hz"
                              + ", zeroCrossMeasured " + juce::String (measuredHz, 2) + " Hz"
                              + ", peak frequency used for measured result: zeroCrossMeasured"
                              + ", binResolution " + juce::String (spectrum.binResolutionHz, 3) + " Hz"
                              + ", expectedBin " + juce::String (spectrum.expectedBin.frequencyHz, 2) + " Hz/"
                              + juce::String (spectrum.expectedBin.magnitude, 6)
                              + ", measuredBin " + juce::String (spectrum.measuredBin.frequencyHz, 2) + " Hz/"
                              + juce::String (spectrum.measuredBin.magnitude, 6)
                              + ", top5";

            for (const auto peak : spectrum.topPeaks)
            {
                spectrumText += " | " + juce::String (peak.frequencyHz, 2) + " Hz/"
                              + juce::String (peak.magnitude, 6);
            }

            DBG (spectrumText);
        }
    }

    // 結果を保存し、窓の種類ごとのまとめをログに出す
    pitchShifterSelfTestSummary() = summary;

    const auto logSummary = [] (const char* label, const PitchShifterSelfTestModeSummary& modeSummary)
    {
        DBG (juce::String ("PitchShifterSelfTest summary ")
             + label + ": "
             + (modeSummary.passed ? "PASS" : "FAIL")
             + ", max error " + juce::String (modeSummary.maxErrorCents, 2) + " cents"
             + ", worst input " + juce::String (modeSummary.worstInputHz, 1) + " Hz"
             + ", worst ratio " + juce::String (modeSummary.worstRatio, 3)
             + ", worst actual ratio " + juce::String (modeSummary.worstActualRatio, 6)
             + ", worst measured " + juce::String (modeSummary.worstMeasuredHz, 2) + " Hz");
    };

    logSummary ("fixed", summary.fixedWindow);
    logSummary ("input-synced", summary.inputSyncedWindow);
}

// 最後に実行したシフターの自己テストの結果
PitchShifterSelfTestSummary SimpleChoirEngine::getPitchShifterSelfTestSummary() noexcept
{
    return pitchShifterSelfTestSummary();
}

} // namespace voxchord
