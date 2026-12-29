// Field-report diagnostics: reproduces, offline and deterministically, the
// conditions reported from a VST3 session (Ableton Live 12 / UR22C) that cannot
// be reproduced here for lack of an audio interface.
//
// A console AudioProcessor reports wrapperType_Undefined, and the processor only
// enables the Input Source selector for wrapperType_Standalone, so this harness
// exercises exactly the code path a VST3 host takes.
//
// Experiments:
//   E1  input routing        - which physical channel the engine actually reads
//   E2  MIDI block splitting - cost and output drift when a host delivers many
//                              sample-accurate MIDI events per block
//   E3  pitch robustness     - octave/harmonic correction and ratio clamping as
//                              the input gets noisier
//
// Tooling only: no plugin, DSP or parameter behaviour is changed by this file.

#include "PluginProcessor.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>

namespace
{
constexpr double rigSampleRate = 48000.0; // Live default on the reported rig
constexpr int hostBlockSize = 512;

void setParameter (VoxChordAudioProcessor& processor, const char* id, float value)
{
    auto* parameter = processor.getValueTreeState().getParameter (id);
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

std::unique_ptr<VoxChordAudioProcessor> makeProcessor (float dryWet = 1.0f)
{
    auto processor = std::make_unique<VoxChordAudioProcessor>();
    setParameter (*processor, voxchord::ParameterIDs::dryWet, dryWet);
    setParameter (*processor, voxchord::ParameterIDs::psolaEnabled, 1.0f);
    setParameter (*processor, voxchord::ParameterIDs::voiceCount, 4.0f);
    processor->prepareToPlay (rigSampleRate, hostBlockSize);
    return processor;
}

// A crude but vowel-like source: harmonic stack with 1/n rolloff and slow
// vibrato. Enough structure for YIN to lock onto, unlike a pure sine.
struct VoiceSource
{
    double phase = 0.0;
    double vibratoPhase = 0.0;
    double baseHz = 196.0; // G3

    float next()
    {
        const auto vibrato = std::sin (vibratoPhase) * 0.012; // +/- ~20 cents
        const auto f0 = baseHz * (1.0 + vibrato);
        phase += 2.0 * juce::MathConstants<double>::pi * f0 / rigSampleRate;
        vibratoPhase += 2.0 * juce::MathConstants<double>::pi * 5.0 / rigSampleRate;

        auto value = 0.0;
        for (auto harmonic = 1; harmonic <= 8; ++harmonic)
            value += std::sin (phase * harmonic) / harmonic;

        return static_cast<float> (value * 0.18);
    }
};

float rmsDb (const juce::AudioBuffer<float>& buffer, int channel, int numSamples)
{
    auto sum = 0.0;
    for (auto i = 0; i < numSamples; ++i)
    {
        const auto s = buffer.getSample (channel, i);
        sum += static_cast<double> (s) * s;
    }
    const auto rms = std::sqrt (sum / juce::jmax (1, numSamples));
    return rms > 1.0e-9 ? static_cast<float> (20.0 * std::log10 (rms)) : -120.0f;
}

float centsBetween (float a, float b)
{
    if (a <= 0.0f || b <= 0.0f)
        return 0.0f;
    return 1200.0f * std::log2 (a / b);
}

// ---------------------------------------------------------------------------
// E1: which input channel does the engine actually read, and does the Input
// Source parameter do anything on the VST3 path?
// ---------------------------------------------------------------------------
void experimentInputRouting()
{
    std::printf ("\n=== E1  input routing (VST3 code path) ===\n");
    std::printf ("%-14s %-10s %10s %12s %12s\n", "signal on", "selector", "engineRMS", "detectedHz", "outRMSdB");

    const char* placements[] = { "ch0 only", "ch1 only", "both" };
    const struct { const char* name; float value; } selectors[] = {
        { "Auto", 0.0f }, { "Input 1", 1.0f }, { "Input 2", 2.0f }, { "Mix 1+2", 3.0f }
    };

    for (auto placement = 0; placement < 3; ++placement)
    {
        for (const auto& selector : selectors)
        {
            auto processor = makeProcessor();
            setParameter (*processor, voxchord::ParameterIDs::inputSource, selector.value);

            VoiceSource voice;
            juce::AudioBuffer<float> buffer (2, hostBlockSize);
            juce::MidiBuffer midi;
            auto lastPitch = 0.0f;
            auto lastEngineRms = -120.0f;
            auto outRms = -120.0f;

            for (auto block = 0; block < 90; ++block) // ~1 s
            {
                buffer.clear();
                for (auto i = 0; i < hostBlockSize; ++i)
                {
                    const auto s = voice.next();
                    if (placement == 0 || placement == 2) buffer.setSample (0, i, s);
                    if (placement == 1 || placement == 2) buffer.setSample (1, i, s);
                }

                midi.clear();
                if (block == 2)
                    midi.addEvent (juce::MidiMessage::noteOn (1, 67, 0.8f), 0);

                processor->processBlock (buffer, midi);

                const auto state = processor->getPitchState();
                lastPitch = state.correctionInputPitchHz;
                lastEngineRms = state.diagnostics.inputRmsDb;
                outRms = rmsDb (buffer, 0, hostBlockSize);
            }

            std::printf ("%-14s %-10s %10.1f %12.1f %12.1f\n",
                         placements[placement], selector.name, lastEngineRms, lastPitch, outRms);
        }
    }
}

// ---------------------------------------------------------------------------
// E2: a DAW delivers sample-accurate MIDI, so one host block can be split into
// many render() calls. Does that cost CPU, and does it change the output?
// ---------------------------------------------------------------------------
// `splitting == false` sends the same number of MIDI events as sustain-pedal CC,
// which processBlock filters out before it splits the buffer. That isolates the
// cost and effect of splitting from the cost of carrying MIDI at all.
void experimentBlockSplitting (int characterMode, const char* characterName)
{
    std::printf ("\n=== E2  MIDI block splitting, Character = %s ===\n", characterName);
    std::printf ("%-18s %14s %10s %10s %12s %12s\n",
                 "events/block", "ms per s audio", "outRMSdB", "outPeak", "diffRMSdB", "diffMax");

    struct Config { int count; bool splitting; const char* label; };
    const Config configs[] = {
        { 0,  true,  "0 (reference)" },
        { 16, false, "16 CC (no split)" },
        { 4,  true,  "4 noteOff (split)" },
        { 16, true,  "16 noteOff (split)" },
        { 64, true,  "64 noteOff (split)" },
    };

    std::vector<float> reference;

    for (const auto& config : configs)
    {
        const auto splits = config.count;
        auto processor = makeProcessor();
        setParameter (*processor, voxchord::ParameterIDs::characterMode, static_cast<float> (characterMode));
        setParameter (*processor, voxchord::ParameterIDs::character, 1.0f);

        VoiceSource voice;
        juce::AudioBuffer<float> buffer (2, hostBlockSize);
        juce::MidiBuffer midi;
        std::vector<float> captured;
        captured.reserve (90 * hostBlockSize);

        const auto start = std::chrono::steady_clock::now();

        for (auto block = 0; block < 90; ++block)
        {
            for (auto i = 0; i < hostBlockSize; ++i)
            {
                const auto s = voice.next();
                buffer.setSample (0, i, s);
                buffer.setSample (1, i, s);
            }

            midi.clear();
            if (block == 2)
            {
                midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
                midi.addEvent (juce::MidiMessage::noteOn (1, 64, 0.8f), 1);
                midi.addEvent (juce::MidiMessage::noteOn (1, 67, 0.8f), 2);
                midi.addEvent (juce::MidiMessage::noteOn (1, 72, 0.8f), 3);
            }

            // Note Off for a note nobody is holding: it splits the block exactly
            // like real traffic but cannot change the voice state. The CC variant
            // is filtered out before splitting, so it is the control.
            for (auto s = 0; s < splits; ++s)
            {
                const auto position = (s + 1) * hostBlockSize / (splits + 1);
                midi.addEvent (config.splitting ? juce::MidiMessage::noteOff (1, 1)
                                                : juce::MidiMessage::controllerEvent (1, 64, 0),
                               position);
            }

            processor->processBlock (buffer, midi);

            if (block >= 10)
                for (auto i = 0; i < hostBlockSize; ++i)
                    captured.push_back (buffer.getSample (0, i));
        }

        const auto elapsed = std::chrono::duration<double, std::milli> (
                                 std::chrono::steady_clock::now() - start).count();
        const auto msPerSecondAudio = elapsed / (90.0 * hostBlockSize / rigSampleRate);

        auto maxDiff = 0.0f;
        auto diffSum = 0.0;
        auto outSum = 0.0;
        auto outPeak = 0.0f;

        for (size_t i = 0; i < captured.size(); ++i)
        {
            outSum += static_cast<double> (captured[i]) * captured[i];
            outPeak = juce::jmax (outPeak, std::abs (captured[i]));
        }

        if (reference.empty())
        {
            reference = captured;
        }
        else
        {
            const auto count = juce::jmin (reference.size(), captured.size());
            for (size_t i = 0; i < count; ++i)
            {
                const auto delta = reference[i] - captured[i];
                maxDiff = juce::jmax (maxDiff, std::abs (delta));
                diffSum += static_cast<double> (delta) * delta;
            }
        }

        const auto toDb = [] (double sum, size_t n)
        {
            const auto rms = std::sqrt (sum / juce::jmax (size_t (1), n));
            return rms > 1.0e-9 ? 20.0 * std::log10 (rms) : -120.0;
        };

        std::printf ("%-18s %14.2f %10.1f %10.4f %12.1f %12.6f\n",
                     config.label, msPerSecondAudio,
                     toDb (outSum, captured.size()), outPeak,
                     reference.empty() ? -120.0 : toDb (diffSum, captured.size()),
                     maxDiff);
    }
}

// ---------------------------------------------------------------------------
// E4: where does the processing cost actually go? Answers whether the load the
// user sees in a DAW meter is simply what this plugin costs.
// ---------------------------------------------------------------------------
void experimentCostBreakdown()
{
    std::printf ("\n=== E4  cost breakdown (Release, %.0f Hz, block %d) ===\n", rigSampleRate, hostBlockSize);
    std::printf ("%-8s %-10s %-10s %16s %14s\n", "voices", "engine", "character", "ms per s audio", "% of one core");

    const int voiceCounts[] = { 1, 2, 4, 8 };
    const bool engines[] = { true, false };
    const float characters[] = { 0.0f, 1.0f };

    for (const auto voices : voiceCounts)
    {
        for (const auto highQuality : engines)
        {
            for (const auto character : characters)
            {
                auto processor = makeProcessor();
                setParameter (*processor, voxchord::ParameterIDs::voiceCount, static_cast<float> (voices));
                setParameter (*processor, voxchord::ParameterIDs::psolaEnabled, highQuality ? 1.0f : 0.0f);
                setParameter (*processor, voxchord::ParameterIDs::character, character);

                VoiceSource voice;
                juce::AudioBuffer<float> buffer (2, hostBlockSize);
                juce::MidiBuffer midi;

                // Warm up the voices before timing.
                for (auto block = 0; block < 20; ++block)
                {
                    for (auto i = 0; i < hostBlockSize; ++i)
                    {
                        const auto s = voice.next();
                        buffer.setSample (0, i, s);
                        buffer.setSample (1, i, s);
                    }
                    midi.clear();
                    if (block == 2)
                        for (auto v = 0; v < voices; ++v)
                            midi.addEvent (juce::MidiMessage::noteOn (1, 60 + v * 4, 0.8f), v);
                    processor->processBlock (buffer, midi);
                }

                constexpr auto timedBlocks = 180;
                auto totalMs = 0.0;
                auto worstBlockMs = 0.0;

                // Per-block timing, not just the total: YIN runs once per hop,
                // so cost arrives in bursts and the worst block is what decides
                // whether a small host buffer underruns.
                for (auto block = 0; block < timedBlocks; ++block)
                {
                    for (auto i = 0; i < hostBlockSize; ++i)
                    {
                        const auto s = voice.next();
                        buffer.setSample (0, i, s);
                        buffer.setSample (1, i, s);
                    }
                    midi.clear();

                    const auto start = std::chrono::steady_clock::now();
                    processor->processBlock (buffer, midi);
                    const auto blockMs = std::chrono::duration<double, std::milli> (
                                             std::chrono::steady_clock::now() - start).count();
                    totalMs += blockMs;
                    worstBlockMs = juce::jmax (worstBlockMs, blockMs);
                }

                const auto audioSeconds = timedBlocks * hostBlockSize / rigSampleRate;
                const auto msPerSecond = totalMs / audioSeconds;
                const auto blockBudgetMs = 1000.0 * hostBlockSize / rigSampleRate;

                std::printf ("%-8d %-10s %-10s %16.2f %13.1f%%   worst block %.2f ms = %.0f%% of %.2f ms budget\n",
                             voices, highQuality ? "HQ/PSOLA" : "Classic",
                             character > 0.5f ? "100%" : "0%",
                             msPerSecond, msPerSecond / 10.0,
                             worstBlockMs, 100.0 * worstBlockMs / blockBudgetMs, blockBudgetMs);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// E3: how does detection behave as the input gets noisier, and how often does
// the shift ratio saturate for a low target note?
// ---------------------------------------------------------------------------
void experimentPitchRobustness()
{
    std::printf ("\n=== E3  pitch robustness vs input noise (target note = MIDI 36) ===\n");
    std::printf ("%-10s %12s %12s %14s %14s %12s\n",
                 "SNR dB", "medianHz", "err cents", "octaveFrames", "unvoicedFr", "clampHits");

    const float snrs[] = { 60.0f, 30.0f, 20.0f, 12.0f, 6.0f };

    for (const auto snr : snrs)
    {
        auto processor = makeProcessor();
        setParameter (*processor, voxchord::ParameterIDs::voiceCount, 1.0f);

        VoiceSource voice;
        std::mt19937 rng (12345);
        std::normal_distribution<float> noise (0.0f, 1.0f);
        const auto noiseGain = std::pow (10.0f, -snr / 20.0f) * 0.18f;

        juce::AudioBuffer<float> buffer (2, hostBlockSize);
        juce::MidiBuffer midi;

        std::vector<float> pitches;
        auto octaveFrames = 0;
        auto unvoicedFrames = 0;
        auto lastClampHits = 0u;

        for (auto block = 0; block < 180; ++block) // ~2 s
        {
            for (auto i = 0; i < hostBlockSize; ++i)
            {
                const auto s = voice.next() + noise (rng) * noiseGain;
                buffer.setSample (0, i, s);
                buffer.setSample (1, i, s);
            }

            midi.clear();
            if (block == 2)
                midi.addEvent (juce::MidiMessage::noteOn (1, 36, 0.8f), 0); // C1: forces a small ratio

            processor->processBlock (buffer, midi);

            if (block < 20)
                continue;

            const auto state = processor->getPitchState();
            lastClampHits = state.diagnostics.ratioClampHitCount;

            if (! state.voiced || state.correctionInputPitchHz <= 0.0f)
            {
                ++unvoicedFrames;
                continue;
            }

            pitches.push_back (state.correctionInputPitchHz);

            if (state.diagnostics.harmonicCorrectionMode != 0)
                ++octaveFrames;
        }

        auto median = 0.0f;
        if (! pitches.empty())
        {
            std::sort (pitches.begin(), pitches.end());
            median = pitches[pitches.size() / 2];
        }

        std::printf ("%-10.0f %12.1f %12.1f %14d %14d %12u\n",
                     snr, median, centsBetween (median, 196.0f),
                     octaveFrames, unvoicedFrames, lastClampHits);
    }
}
}

int main()
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;

    std::printf ("Stolon field diagnostics - %.0f Hz, host block %d, VST3 code path\n",
                 rigSampleRate, hostBlockSize);

    experimentInputRouting();
    experimentBlockSplitting (0, "Warm");
    experimentBlockSplitting (2, "Vowel");
    experimentPitchRobustness();
    experimentCostBreakdown();

    std::printf ("\ndone\n");
    return 0;
}
