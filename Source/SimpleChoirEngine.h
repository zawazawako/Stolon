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
struct PitchState
{
    float inputRmsDb = -100.0f;
    float rawPitchHz = 0.0f;
    float correctedPitchHz = 0.0f;
    float displayStablePitchHz = 0.0f;
    float correctionInputPitchHz = 0.0f;
    float stablePitchHz = 0.0f;
    float harmonyPitchHz = 0.0f;
    // Lead Tune (Retune) path: harmonic-corrected pitch with no median/smoothing,
    // so the tuner snaps directly (0 when unvoiced). See directions/0708_9.md.
    float tunePitchHz = 0.0f;
    float ratioSmoothingCoefficient = 0.0f;
    float characterAmountRaw = 0.0f;
    float characterAmountSmoothed = 0.0f;
    float characterDeltaRms = 0.0f;
    float characterDeltaPeak = 0.0f;
    float characterDeltaRatioDb = -100.0f;
    float confidence = 0.0f;
    bool voiced = false;
    int harmonicCorrectionMode = 0;
    // Tracker state and d' diagnostics (directions/2026-11-29-tracker-two-axes.md).
    // The d' values are for logging only; -1 means out of range or not available.
    bool periodic = false;
    int trackState = 0; // 0 idle, 1 tracking, 2 holding
    float selectedDipValue = -1.0f;
    float dPrimeAtHalf = -1.0f;
    float dPrimeAtDouble = -1.0f;
    float dPrimeAtTriple = -1.0f;
    float dPrimeAtPrevious = -1.0f;
    int characterModeRaw = 0;
    int characterModeSanitized = 0;

    // D1 low-pitch diagnostics (observation only, see directions/0703_1.md)
    float windowPitchHz = 0.0f;
    int representativeVoiceMidiNote = -1;
    int representativeGrainWindowSamples = 0;
    float representativePitchRatioRaw = 0.0f;
    float representativePitchRatioClamped = 0.0f;
    float outputPeriodToWindowRatio = 0.0f;
    uint32_t ratioClampHitCount = 0;
    // PSOLA analysis marks of voice slot 0 since the last reset (diagnostics
    // only; directions/2026-11-30-psola-mark-correlation.md).
    uint32_t psolaMarkCount = 0;
    uint32_t psolaMarkFallbackCount = 0;
    uint32_t psolaMarkSlipCount = 0;
    float wetZeroCrossingHz = 0.0f;
    float wetZeroCrossingCentsDeviation = 0.0f;
    // The pitch the Lead Tune used this block (0 when it did not tune) and whether the
    // fast pitch measured it (diagnostics only; setLeadFastPitchCentreMs).
    float leadPitchHz = 0.0f;
    bool leadPitchFast = false;
    // The semitone the Lead Tune aims at this block, in Hz (0 when it did not tune).
    float leadTargetHz = 0.0f;
};

// Process-wide detector settings used to compare variants in the replay harness
// and tests (not user-visible). Read in SimplePitchDetector::prepare(), like the
// YIN kernel. Defaults: hysteresis gate (since 0.7.2), harmonic correction on.
enum class DetectorGateMode
{
    single,     // periodic = RMS >= -45 dBFS and confidence >= 0.75, decided per frame
                // (the plugin's rule up to 0.7.1)
    hysteresis  // on at confidence >= 0.75, off below 0.55 (or RMS gate); the plugin's
                // rule since 0.7.2 (TESTLOG: H1 blind listening, heard better with the
                // band 6 dB below the voice, not told apart elsewhere)
};

const char* getDetectorGateModeName (DetectorGateMode mode) noexcept;
void setDetectorGateMode (DetectorGateMode mode) noexcept;
DetectorGateMode getDetectorGateMode() noexcept;

// How the period is chosen among the CMNDF dips. The plugin never sets it, so it
// always uses the default, continuity (since 0.7.1). Test tools may choose another
// (directions/2026-12-03-loop1-ratio-rule-listening.md,
// directions/2026-12-04-k1-continuity-listening.md,
// directions/2026-12-04-k2-continuity-adoption.md).
enum class DetectorPeriodRule
{
    firstBelowThreshold, // the first dip below candidateThreshold (the plugin's rule up to 0.7.0)
    ratio,               // the first dip below candidateThreshold and within
                         // ratioRuleFactor x (deepest + ratioRuleEpsilon)
    continuity           // firstBelowThreshold, but keep the dip near the last valid
                         // frame's lag while it stays deep enough (K0's rule; the plugin's rule)
};

const char* getDetectorPeriodRuleName (DetectorPeriodRule rule) noexcept;
void setDetectorPeriodRule (DetectorPeriodRule rule) noexcept;
DetectorPeriodRule getDetectorPeriodRule() noexcept;

// Whitened d' (d'w) for the frame log. Test tools only: the plugin never sets it,
// and no detector decision reads d'w (directions/2026-12-04-w0-whitening-record.md).
enum class DetectorWhitening
{
    off = 0,
    flat, // band gains 1: a check of the scale against d'
    cut   // bands above 10% of the band power are attenuated (WhitenedPeriodicity)
};

const char* getDetectorWhiteningName (DetectorWhitening mode) noexcept;
void setDetectorWhitening (DetectorWhitening mode) noexcept;
DetectorWhitening getDetectorWhitening() noexcept;
void setDetectorHarmonicCorrection (bool enabled) noexcept;
bool getDetectorHarmonicCorrection() noexcept;

// Lead Tune note hysteresis in cents (not user-visible; 2026-12-06 Lead Tune loop).
// The tuned lead keeps its current semitone until the pitch is more than 50 + H cents from it.
// The plugin uses 20 since 0.7.3 (TESTLOG: blind A/B); 0 picks the nearest semitone on every
// block (the plugin's behaviour up to 0.7.2).
void setLeadNoteHysteresisCents (float cents) noexcept;
float getLeadNoteHysteresisCents() noexcept;

// Lead Tune fast pitch (test setting, 2026-12-06 Lead Tune loop; not user-visible).
// 0 (the default, the plugin's behaviour) tunes the lead from the detector's pitch, which
// is about 10 ms older than the audio the lead shifter reads and changes once per hop.
// A value > 0 re-measures the lead's pitch on every block from a short segment centred
// this many milliseconds before the newest input sample, searching only periods within
// +-150 cents of the detector's (SimpleChoirEngine::LeadPitchRefiner). The detector still
// decides voicing and the octave; the harmony is unaffected.
void setLeadFastPitchCentreMs (float ms) noexcept;
float getLeadFastPitchCentreMs() noexcept;

// Replay harness only, never set by the plugin: drive the harmony from a given
// pitch track instead of the detector's output (an "oracle" pitch), to test
// whether a distortion comes from detection errors. One entry per `hopSamples`
// input samples since the engine's last reset(). `hz` <= 0 keeps the detector's
// pitch; `voiced` (may be nullptr) is 1 or 0 to force the voiced/unvoiced split,
// -1 to keep the detector's. The detector itself still runs unchanged. The
// tables must outlive every engine that reads them; hz == nullptr turns it off.
void setPitchOverrideTrack (const float* hz, const signed char* voiced, int count, int hopSamples) noexcept;

// Detector frame diagnostics for test tools only (directions/2026-12-03-detector-dip-logging.md).
// Filled only when setDetectorFrameLogging (true) was set before prepare(); never read by the plugin.
struct DetectorFrameDiagnostics
{
    static constexpr int maxDips = 24;
    static constexpr int probeCount = 7; // T_o x 1/3, 1/2, 2/3, 1, 3/2, 2, 3
    uint32_t frameIndex = 0;   // analysis frames since reset; 0 = none yet
    float analysisRateHz = 0.0f;
    bool rmsGated = false;
    float rmsDb = -100.0f;
    int minLag = 0;
    int maxLag = 0;
    bool fallbackUsed = false; // no dip below candidateThreshold: the global-minimum fallback chose
    float selectedLag = -1.0f; // interpolated lag behind rawPitchHz; -1 = none
    float selectedValue = -1.0f;
    int deepestLag = -1;       // lag of the smallest d' in [minLag, maxLag]
    float deepestValue = -1.0f;
    float probeHz = 0.0f;      // oracle pitch used for the probes; 0 = none
    std::array<float, probeCount> probe {}; // lowest d' within +-3% of T_o x m; -1 = n/a
    int dipCount = 0;          // dips found; may exceed maxDips (only the first maxDips are kept)
    std::array<float, maxDips> dipLag {};   // parabolic-interpolated, in analysis-rate samples
    std::array<float, maxDips> dipValue {};
    // Whitened d' (setDetectorWhitening); -1 = n/a, and all -1 when whitening is off.
    int whitening = 0;                                // 0 off, 1 flat, 2 cut
    std::array<float, probeCount> whitenedProbe {};   // lowest d'w within +-3% of T_o x m
    std::array<float, maxDips> dipWhitened {};        // lowest d'w within +-3% of the dip's integer lag
};

// Test tools only, never set by the plugin: record DetectorFrameDiagnostics on every
// analysis frame. Read in SimplePitchDetector::prepare(), like the gate mode. Default off.
void setDetectorFrameLogging (bool enabled) noexcept;
bool getDetectorFrameLogging() noexcept;

// Test tools only, never set by the plugin: the oracle pitch for the frame
// diagnostics' probes (d' at multiples of the oracle period). Same layout as
// setPitchOverrideTrack: one entry per `hopSamples` input samples since the engine's
// last reset(); entries <= 0 mean no probe; hz == nullptr turns it off. The table
// must outlive every engine that reads it. It never changes the detector's output.
void setDipProbeTrack (const float* hz, int count, int hopSamples) noexcept;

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

class SimpleChoirEngine final
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;
    static void runPitchDetectorSelfTest();
    static void runPitchShifterSelfTest();
    static PitchShifterSelfTestSummary getPitchShifterSelfTestSummary() noexcept;

    void render (const juce::AudioBuffer<float>& dryInput,
                 juce::AudioBuffer<float>& wetOutput,
                 juce::AudioBuffer<float>& tunedLeadOutput,
                 const MidiVoiceState::NoteSnapshot& activeNotes,
                 int voiceLimit,
                 float spread,
                 float tune,
                 float glide,
                 int characterMode,
                 float characterAmountRaw,
                 float characterAmountSmoothed,
                 bool leadTuneEnabled,
                 bool psolaEnabled = false) noexcept;
    float getLastDetectedInputFrequencyHz() const noexcept { return lastDetectedInputFrequencyHz; }
    PitchState getPitchState() const noexcept { return pitchState; }
    // Test tools only: call from the thread that runs render().
    const DetectorFrameDiagnostics& getDetectorFrameDiagnostics() const noexcept { return pitchDetector.getFrameDiagnostics(); }
    void resetRatioClampHitCount() noexcept { ratioClampHitCounter.store (0, std::memory_order_relaxed); }

private:
    struct VoicePitchState
    {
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
        int lastCharacterMode = -1;
        float decimatorHoldValue = 0.0f;
        int decimatorHoldCounter = 0;
        float phaseA = 0.0f;
        float phaseB = 0.5f;
        float currentPitchRatio = 1.0f;
        float targetPitchRatio = 1.0f;
        float envelopeGain = 0.0f;
        float targetEnvelopeGain = 0.0f;
        float leftGain = 0.0f;
        float rightGain = 0.0f;
        float monoGain = 0.0f;
        float delayOffsetSamples = 0.0f;
        CharacterBiquad characterFilter1;
        CharacterBiquad characterFilter2;
        CharacterBiquad characterFilter3;
        int windowSamplesA = 1024;
        int windowSamplesB = 1024;
    };

    class SimplePitchDetector final
    {
    public:
        void prepare (double sampleRate); // not noexcept: the fft YIN kernel allocates
        void reset() noexcept;
        void setHarmonicCorrectionEnabled (bool shouldBeEnabled) noexcept;
        PitchState processBlock (const juce::AudioBuffer<float>& input) noexcept;
        // Frame diagnostics (test tools only; directions/2026-12-03-detector-dip-logging.md).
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
        float lowestDPrimeNear (float tau, int maxLag) const noexcept;
        // Same window as lowestDPrimeNear, on whitenedDPrime; -1 if out of range.
        float lowestWhitenedNear (float tau, int maxLag) const noexcept;
        // DetectorPeriodRule::continuity only: the integer lag to take instead of the
        // current rule's choice (currentTau when the rule does not apply).
        int chooseContinuityTau (int currentTau, float deepestValue, int minLag, int maxLag) const noexcept;
        static float computeRmsDb (const std::array<float, 2048>& frame) noexcept;
        static float getParabolicOffset (float previous, float current, float next) noexcept;
        static float centsBetween (float a, float b) noexcept;
        static float smoothFrequencyLog (float previous, float target, float alpha) noexcept;

        static constexpr int frameLength = 2048;
        static constexpr int hopSize = 512;
        static constexpr float minFrequencyHz = 80.0f;
        static constexpr float maxFrequencyHz = 900.0f;
        static constexpr float rmsGateDb = -45.0f;
        static constexpr float confidenceThreshold = 0.75f;
        static constexpr float veryHighConfidenceThreshold = 0.9f;
        static constexpr float smoothingAlpha = 0.2f; // display pitch only
        static constexpr float correctionFastAttackAlpha = 0.7f;
        static constexpr float holdTimeMs = 100.0f;
        // Voicing and candidate choice are separate decisions
        // (directions/2026-11-29-detector-highpass-candidate-threshold.md).
        // Voiced = the deepest CMNDF dip in range is below 1 - confidenceThreshold
        // (0.25), which is the same voicing decision as before 0.6.5.
        // The period is the first dip below candidateThreshold. 0.30 is the largest
        // value that kept synthetic low male vowels (E2-E3, a/i/u/e/o) free of
        // too-high errors; it cut octave-down errors with band bleed from 29.4% to
        // 1.6% (0040 snr6, with the detector high-pass).
        static constexpr float candidateThreshold = 0.30f;
        // DetectorPeriodRule::ratio (a test setting) and the continuity rule's
        // hysteresis zone and leave condition (the plugin's): the reference values from
        // loop 0, which found no R that passed all of its criteria on its own
        // (directions/2026-12-03-detector-dip-logging.md item 5.3).
        static constexpr float ratioRuleFactor = 20.0f;
        static constexpr float ratioRuleEpsilon = 0.003f;
        // DetectorPeriodRule::continuity only (the plugin's rule since 0.7.1):
        // K0's chosen pair (directions/2026-12-04-k0-continuity-offline.md, TESTLOG
        // 5dcb5dd and 85bdd3a). Stay on the tracked dip up to this d' when the frame's
        // deepest dip is shallow (hysteresis zone), and leave it for a shorter dip with
        // d' within this factor x (tracked d' + ratioRuleEpsilon). The tracking width is
        // repeatedRawCents, the zone's gate ratioRuleFactor, the entry candidateThreshold.
        static constexpr float continuityStayThreshold = 0.45f;
        static constexpr float continuityLeaveRatio = 4.0f;
        // Detector-only high-pass (the PSOLA, dry and output paths never see it).
        // 4th-order Butterworth, two biquads. 120 Hz removes most of a synth bass
        // fundamental in E2-G#2 while keeping C3-D3 voices' fundamentals; 150 Hz
        // produced octave-up errors on synthetic i/u vowels at C3-D3. Precedent:
        // Melodia's pre-filter (about 150 Hz, 2nd order) against bass energy.
        static constexpr float detectorHighpassHz = 120.0f;
        static constexpr std::array<double, 2> detectorHighpassQ { 0.5411961, 1.3065630 };
        // At 88.2 kHz and above the detector runs on a decimated copy, so the frame,
        // hop, lag range and every constant above behave as measured at 44.1/48 kHz
        // (directions/2026-11-29-detector-decimation-high-rates.md). The factor is
        // the smallest power of two that brings the rate below this limit.
        static constexpr double maxAnalysisRateHz = 80000.0;
        // Anti-alias low-pass before decimation: 4th-order Butterworth (same Q pair)
        // at 0.25 x the analysis rate. About 24 dB down at the analysis Nyquist and
        // 38 dB at the frequency that folds onto the cutoff; f0 evidence for a voice
        // sits below 5 kHz.
        static constexpr double antiAliasCutoffRatio = 0.25;
        // Harmonic correction: a raw pitch this far from the reference at very high
        // confidence is taken as a new note, not corrected (unchanged since 0.1).
        static constexpr float newNoteCents = 350.0f;
        // DetectorGateMode::hysteresis (the plugin's gate since 0.7.2): the periodic state
        // stays on down to this confidence. Frames between it and 0.75 keep the gate open
        // on the held pitch and never update it; the 100 ms hold still ends a run.
        static constexpr float hysteresisOffConfidence = 0.55f;
        static constexpr float fallbackMinimumTolerance = 0.02f;
        static constexpr float correctionNearCents = 120.0f;
        static constexpr float repeatedRawCents = 80.0f;
        static constexpr int correctionConfirmationFrames = 2;
        static constexpr int highConfidenceRawFramesForUnlock = 3;

        double sampleRateHz = 44100.0;   // host rate; the hold time counts host samples
        double analysisRateHz = 44100.0; // sampleRateHz / decimationFactor; lags and Hz use this
        int decimationFactor = 1;
        int decimationPhase = 0;
        int writeIndex = 0;
        int samplesUntilAnalysis = hopSize;
        int samplesSinceAccepted = 0;
        enum class TrackState { idle = 0, tracking = 1, holding = 2 };
        TrackState trackState = TrackState::idle;
        bool periodicOn = false;
        DetectorGateMode gateMode = DetectorGateMode::hysteresis;
        DetectorPeriodRule periodRule = DetectorPeriodRule::continuity;
        bool harmonicCorrectionSetting = true;
        // Reference for harmonic correction: the raw pitch of the latest frame that
        // agreed (within repeatedRawCents) with the previous frame, both with no
        // correction proposed, in the current unbroken run of valid frames (0 = none).
        float correctionReferenceHz = 0.0f;
        float lastUnproposedRawHz = 0.0f; // previous frame with no correction proposed (0 = none)
        int correctionCandidateMode = 0;
        int correctionCandidateFrames = 0;
        int highConfidenceRawFrames = 0;
        // DetectorPeriodRule::continuity's state L: the analysis-rate lag of the latest
        // valid frame (0 = none). Kept for every rule; only the continuity rule (the
        // plugin's) reads it.
        // Cleared with the tracker (clearTracking, reset), not by clearContinuityHistory().
        float continuityLag = 0.0f;
        int holdSamples = 4410;
        bool harmonicCorrectionEnabled = true;
        float previousRawPitchHz = 0.0f;
        PitchState state;
        // Transposed direct form II biquad in double precision (the 120 Hz pole
        // sits close to z = 1 at high sample rates).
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
        std::array<DetectorBiquad, 2> antiAliasLowpass {}; // used only when decimationFactor > 1
        // Unfiltered input, for the RMS gate only: the gate keeps its pre-0.6.5
        // behaviour, so a low voice is not gated because the high-pass thinned it.
        std::array<float, frameLength> rawRingBuffer {};
        std::array<float, frameLength> ringBuffer {}; // high-passed, for YIN
        std::array<float, frameLength> analysisFrame {};
        std::array<float, frameLength> difference {};
        std::array<float, frameLength> cmndf {};
        // Difference-function kernel, read from getYinKernel() in prepare()
        // (directions/2026-11-28-yin-kernels.md).
        YinKernel yinKernel = YinKernel::fft;
        YinDifferenceFft yinFft;
        // Frame diagnostics (test tools only; directions/2026-12-03-detector-dip-logging.md).
        // A dip is a local minimum of d' below this value: the highest cap of the rules
        // compared offline is 0.5, plus a margin.
        static constexpr float diagnosticDipCeiling = 0.6f;
        void recordFrameDiagnostics (int minLag, int maxLag, int bestTau, float interpolatedTau,
                                     float selectedValue, bool fallbackUsed) noexcept;
        bool frameLoggingEnabled = false;
        float probeHz = 0.0f;
        DetectorFrameDiagnostics frameDiagnostics;
        // Whitened d' for the frame log only (directions/2026-12-04-w0-whitening-record.md).
        // Nothing the detector decides reads it.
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
    // The same with note hysteresis (setLeadNoteHysteresisCents): keeps note (a MIDI number,
    // -1 = none) until the pitch is more than 50 + hysteresisCents from it, and updates it.
    static float getChromaticLeadPitchRatioWithHysteresis (float inputFrequencyHz, float hysteresisCents, int& note) noexcept;
    static float getCharacterPitchRatio (int slot, int characterMode, float characterAmount) noexcept;
    static float getCharacterGain (int slot, int characterMode, float characterAmount) noexcept;
    static float getCharacterDelayOffsetSamples (int slot, int characterMode, float characterAmount, double sampleRate) noexcept;
    static void configureCharacterTone (VoicePitchState& voice, int slot, int characterMode, float characterAmount, double sampleRate, float lfoPhase) noexcept;
    static float applyCharacterTone (VoicePitchState& voice, float sample, int slot, int characterMode, float characterAmount) noexcept;
    static void setPeakingFilter (VoicePitchState::CharacterBiquad& filter, float frequencyHz, float gainDb, float q, double sampleRate) noexcept;
    static void setHighShelfFilter (VoicePitchState::CharacterBiquad& filter, float frequencyHz, float gainDb, float q, double sampleRate) noexcept;
    static void setHighPassFilter (VoicePitchState::CharacterBiquad& filter, float frequencyHz, float q, double sampleRate) noexcept;
    static float applySoftSaturation (float sample, float drive, float amount) noexcept;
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

    static constexpr float minPitchRatio = 0.25f;
    static constexpr float maxPitchRatio = 8.0f;
    static constexpr float ratioSmoothingAlpha = 0.35f;
    static constexpr bool useInputSyncedPitchWindowByDefault = true;
    static constexpr float fixedPitchWindowSeconds = 0.018f;
    static constexpr float inputSyncedPitchWindowCycles = 6.0f;
    static constexpr int inputSyncedMinWindowSamples = 256;
    static constexpr int inputSyncedMaxWindowSamples = 4096;
    static constexpr float windowPitchSmoothingSeconds = 0.15f;
    static constexpr float maxWindowChangeRatioPerGrain = 1.25f;
    static constexpr int maxWindowChangeSamplesPerGrain = 512;
    static constexpr float noteTransitionRatioSmoothingSeconds = 0.008f;
    static constexpr float voiceAttackSeconds = 0.008f;
    static constexpr float voiceReleaseSeconds = 0.012f;
    static constexpr float leadAttackSeconds = 0.006f;
    static constexpr float leadReleaseSeconds = 0.010f;
    static constexpr float voiceEnvelopeSilenceThreshold = 0.0001f;
    static constexpr float baseVoiceGain = 0.45f;

    // D3 A/B experiment (branch exp/d3-psola, directions/0708_4.md):
    // per-voice TD-PSOLA bank, run every block so switching is instant.
    // Config = plan B50 at a 90 Hz provisioning floor (wet delay ~23.7 ms
    // @44.1 kHz; floor lowered from 110 Hz per user request, 0708_5). If
    // breathy/clean voices sound rough in the listening test, fall back to
    // plan B75 by setting psolaRightHalfFactor to 0.75f.
    static constexpr float psolaMinF0Hz = 90.0f;
    static constexpr float psolaRightHalfFactor = 0.5f;
    static constexpr float psolaGrainCapPeriods = 1.0f;
    static constexpr float psolaMinPitchRatio = 1.0f / 16.0f;
    static constexpr float psolaMaxPitchRatio = 8.0f;

    std::array<VoicePitchState, MidiVoiceState::maxVoices> voiceStates {};
    VoicePitchState leadVoiceState;
    int leadNote = -1;              // Lead Tune note hysteresis state (-1 = none)
    float leadNoteHysteresisCents = 0.0f; // read in prepare(), like the detector settings

    // Lead Tune fast pitch (setLeadFastPitchCentreMs). Keeps the recent input and measures
    // the period near a reference (the detector's pitch) with a normalised squared
    // difference over one period: the search range excludes the octaves, so a window this
    // short cannot pick the wrong one.
    class LeadPitchRefiner final
    {
    public:
        void prepare (double sampleRate) noexcept;
        void reset() noexcept;
        void push (const juce::AudioBuffer<float>& input) noexcept;
        // The pitch near referenceHz, from a segment centred centreSamples before the newest
        // sample (later when the segment would need future samples). 0 when the deepest
        // point is at the edge of the range or not deep enough; the caller keeps referenceHz.
        float refine (float referenceHz, float centreSamples) noexcept;

        static constexpr float searchCents = 150.0f;
        static constexpr float maxNormalisedDifference = 0.35f;
        static constexpr float minWindowSeconds = 0.003f;
        static constexpr float highpassHz = 60.0f;

    private:
        static constexpr int bufferSize = 8192; // power of two; >= 85 ms at 96 kHz
        std::array<float, bufferSize> ring {};
        std::array<float, bufferSize> segment {};
        int writePosition = 0;
        double sampleRateHz = 48000.0;
        float highpassCoefficient = 0.0f;
        float highpassPreviousInput = 0.0f;
        float highpassPreviousOutput = 0.0f;
    };

    LeadPitchRefiner leadPitchRefiner;
    float leadFastPitchCentreMs = 0.0f; // read in prepare()
    // Character "Vowel" formant sweep LFOs, one slow free-running phase per
    // slot (block-rate; directions/0708_6.md).
    std::array<float, MidiVoiceState::maxVoices> characterLfoPhases {};
    SimplePitchDetector pitchDetector;
    juce::AudioBuffer<float> delayBuffer;
    // PSOLA bank covers the harmony voices only. The tuned lead always uses the
    // window shifter regardless of engine mode (directions/0708_9.md item 1):
    // it replaces the dry monitor signal, where the window shifter's lower,
    // pitch-synced latency and its snappier retune behaviour feel more natural.
    std::array<PsolaShifter, MidiVoiceState::maxVoices> psolaVoiceShifters;
    std::array<float, MidiVoiceState::maxVoices> psolaTargetRatios {};
    std::array<float, MidiVoiceState::maxVoices> psolaCurrentRatios {};
    // Tracking highpass at 0.6 * target f0 per PSOLA voice: everything below
    // the output comb's fundamental is artifact energy (mark-reuse sidebands
    // at incommensurate ratios), so it can be removed without touching the
    // wanted harmonics (directions/0708_5.md item 2).
    std::array<VoicePitchState::CharacterBiquad, MidiVoiceState::maxVoices> psolaHighpassFilters {};
    // D4 voiced/unvoiced hysteresis feeding PsolaShifter::setVoicedAmount
    // (on: voiced && confidence > 0.75, off: !voiced || confidence < 0.55).
    bool psolaVoicedState = false;
    juce::AudioBuffer<float> psolaScratch; // ch0 = mono in, ch1..maxVoices = harmony voices
    float lastDetectedInputFrequencyHz = 0.0f;
    float windowPitchHz = 0.0f;
    std::int64_t renderedSamples = 0; // input samples since reset(), for setPitchOverrideTrack()
    PitchState pitchState;

    // D1 low-pitch diagnostics state (observation only, see directions/0703_1.md)
    std::atomic<uint32_t> ratioClampHitCounter { 0 };
    int wetZeroCrossingTrackedSlot = -1;
    double wetZeroCrossingLocalSampleIndex = 0.0;
    double wetZeroCrossingLastCrossingSampleIndex = -1.0;
    float wetZeroCrossingPreviousSample = 0.0f;
    float wetZeroCrossingEstimatedHz = 0.0f;

    int delayBufferSize = 0;
    int writeIndex = 0;
    int pitchWindowSamples = 1024;
    int minimumDelaySamples = 128;
    double currentSampleRate = 44100.0;
};

} // namespace voxchord
