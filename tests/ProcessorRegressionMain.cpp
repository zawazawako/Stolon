#include "PluginProcessor.h"
#include "DSP/Shifter/PsolaShifter.h"
#include "DSP/Detector/YinDifference.h"
#include "SyntheticSignals.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <tuple>
#include <memory>
#include <limits>
#include <random>
#include <string>
#include <utility>
#if defined (_MSC_VER) && defined (_DEBUG)
#include <crtdbg.h>
#endif
#include <vector>

namespace
{
int failures = 0;

void check (bool passed, const char* name)
{
    std::printf ("%s %s\n", passed ? "PASS" : "FAIL", name);
    failures += passed ? 0 : 1;
}

void setParameter (VoxChordAudioProcessor& processor, const char* id, float value)
{
    auto* parameter = processor.getValueTreeState().getParameter (id);
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

std::unique_ptr<VoxChordAudioProcessor> makeProcessor (int blockSize, bool highQuality = true,
                                                      double sampleRate = 44100.0,
                                                      const voxchord::EngineTestSettings& testSettings = {})
{
    auto processor = std::make_unique<VoxChordAudioProcessor>();
    processor->setEngineTestSettings (testSettings);
    setParameter (*processor, "dryWet", 1.0f);
    setParameter (*processor, "psolaEnabled", highQuality ? 1.0f : 0.0f);
    processor->prepareToPlay (sampleRate, blockSize);
    return processor;
}

void fillSine (juce::AudioBuffer<float>& buffer, int offset, double sampleRate = 44100.0)
{
    for (int i = 0; i < buffer.getNumSamples(); ++i)
        for (int c = 0; c < buffer.getNumChannels(); ++c)
            buffer.setSample (c, i, 0.2f * std::sin (static_cast<float> (
                2.0 * juce::MathConstants<double>::pi * 220.0 * (offset + i) / sampleRate)));
}

float difference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    float result = 0.0f;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
        {
            const auto delta = std::abs (a.getSample (c, i) - b.getSample (c, i));
            if (! std::isfinite (delta))
                return 1.0e30f;
            result = std::max (result, delta);
        }
    return result;
}

void variableBlocks (bool highQuality)
{
    auto actual = makeProcessor (512, highQuality);
    auto reference = makeProcessor (128, highQuality);
    juce::AudioBuffer<float> a (2, 128), b (2, 128);
    juce::MidiBuffer midi;
    float error = 0.0f;
    for (int block = 0; block < 80; ++block)
    {
        fillSine (a, block * 128);
        b.makeCopyOf (a);
        midi.clear();
        if (block == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        actual->processBlock (a, midi);
        reference->processBlock (b, midi);
        error = std::max (error, difference (a, b));
    }
    std::printf ("  variable-block max error: %.9g\n", error);
    check (error < 1.0e-6f, highQuality ? "short blocks: PSOLA" : "short blocks: psolaEnabled off (ignored, PSOLA)");
}

void oversizedDryBlock()
{
    auto processor = makeProcessor (64);
    setParameter (*processor, "dryWet", 0.0f);
    setParameter (*processor, "outputLevel", 0.0f);
    processor->prepareToPlay (44100.0, 64);
    juce::AudioBuffer<float> audio (2, 257);
    fillSine (audio, 0);
    juce::AudioBuffer<float> expected;
    expected.makeCopyOf (audio);
    juce::MidiBuffer midi;
    processor->processBlock (audio, midi);
    check (difference (audio, expected) < 1.0e-6f, "oversized block preserves dry audio");
}

void zeroBlockSizeHint()
{
    auto processor = makeProcessor (0);
    setParameter (*processor, "dryWet", 0.0f);
    setParameter (*processor, "outputLevel", 0.0f);
    processor->prepareToPlay (44100.0, 0);
    juce::AudioBuffer<float> audio (2, 16), expected;
    fillSine (audio, 0);
    expected.makeCopyOf (audio);
    juce::MidiBuffer midi;
    processor->processBlock (audio, midi);
    check (difference (audio, expected) < 1.0e-6f, "zero preparation block hint still permits dry processing");
}

void midiTiming()
{
    auto actual = makeProcessor (512);
    auto reference = makeProcessor (512);
    juce::AudioBuffer<float> a (2, 512), b (2, 512);
    juce::MidiBuffer empty;
    for (int block = 0; block < 20; ++block)
    {
        fillSine (a, block * 512);
        b.makeCopyOf (a);
        actual->processBlock (a, empty);
        reference->processBlock (b, empty);
    }
    fillSine (a, 20 * 512);
    b.makeCopyOf (a);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 128);
    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 384);
    actual->processBlock (a, midi);
    const int starts[] { 0, 128, 384 };
    const int lengths[] { 128, 256, 128 };
    for (int part = 0; part < 3; ++part)
    {
        juce::AudioBuffer<float> section (b.getArrayOfWritePointers(), 2, starts[part], lengths[part]);
        midi.clear();
        if (part == 1) midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        if (part == 2) midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
        reference->processBlock (section, midi);
    }
    check (a.getMagnitude (0, 128, 256) > 1.0e-5f, "in-block short note produces audio");
    check (difference (a, b) < 1.0e-6f, "MIDI timestamps match explicitly split blocks");
}
void zeroLengthDoesNotAdvance()
{
    auto actual = makeProcessor (128);
    auto reference = makeProcessor (128);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> a (2, 128), b (2, 128), zero (2, 0);
    float error = 0.0f;
    for (int block = 0; block < 80; ++block)
    {
        actual->processBlock (zero, midi);
        fillSine (a, block * 128);
        b.makeCopyOf (a);
        if (block == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        actual->processBlock (a, midi);
        reference->processBlock (b, midi);
        midi.clear();
        error = std::max (error, difference (a, b));
    }
    check (error < 1.0e-6f, "zero-length callbacks do not advance DSP");
}

bool noNotes (const VoxChordAudioProcessor& processor)
{
    for (auto note : processor.getActiveMidiNotes())
        if (note >= 0) return false;
    return true;
}

void midiLifecycle()
{
    auto processor = makeProcessor (128);
    juce::AudioBuffer<float> audio (2, 128);
    juce::MidiBuffer midi;
    auto send = [&] (const juce::MidiMessage& message)
    {
        midi.clear();
        midi.addEvent (message, 0);
        audio.clear();
        processor->processBlock (audio, midi);
    };
    for (const int cc : { 120, 121, 123 })
    {
        send (juce::MidiMessage::noteOn (1, 60, 0.8f));
        send (juce::MidiMessage::controllerEvent (1, cc, 0));
        check (noNotes (*processor), "CC 120/121/123 clears held notes");
    }
    send (juce::MidiMessage::noteOn (1, 60, 0.8f));
    send (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (0)));
    check (noNotes (*processor), "velocity-zero Note On releases note");
    for (int note = 48; note < 64; ++note)
        send (juce::MidiMessage::noteOn (1, note, 0.8f));
    int active = 0;
    for (auto note : processor->getActiveMidiNotes()) active += note >= 0 ? 1 : 0;
    check (active == voxchord::MidiVoiceState::maxVoices, "voice stealing respects voice limit");
    setParameter (*processor, "voiceCount", 1.0f);
    midi.clear();
    processor->processBlock (audio, midi);
    active = 0;
    for (auto note : processor->getActiveMidiNotes()) active += note >= 0 ? 1 : 0;
    check (active == 1, "voice limit decrease releases extra slots");
    processor->panic();
    processor->processBlock (audio, midi);
    check (noNotes (*processor), "Panic clears held notes");
    // Single モードの Last-Note Priority（最新優先・離鍵時の復帰）
    send (juce::MidiMessage::noteOn (1, 60, 0.8f));
    send (juce::MidiMessage::noteOn (1, 64, 0.8f));
    check (processor->getActiveMidiNotes()[0] == 64, "Single mode switches to latest note");
    send (juce::MidiMessage::noteOff (1, 64));
    check (processor->getActiveMidiNotes()[0] == 60, "Single mode returns to previous held note on release");
    send (juce::MidiMessage::noteOn (1, 67, 0.8f));
    send (juce::MidiMessage::noteOff (1, 60));
    check (processor->getActiveMidiNotes()[0] == 67, "Single mode ignores release of non-sounding held note");
    send (juce::MidiMessage::noteOff (1, 67));
    check (noNotes (*processor), "Single mode goes silent when last held note is released");
    send (juce::MidiMessage::noteOn (1, 60, 0.8f));
    processor->reset();
    check (noNotes (*processor), "host reset clears held notes");
    send (juce::MidiMessage::noteOn (1, 60, 0.8f));
    processor->releaseResources();
    check (noNotes (*processor), "releaseResources clears held notes");
    midi.clear();
    processor->processBlock (audio, midi);
    check (audio.getMagnitude (0, audio.getNumSamples()) == 0.0f, "released processor outputs silence");
    processor->prepareToPlay (48000.0, 64);
    send (juce::MidiMessage::noteOn (1, 62, 0.8f));
    check (! noNotes (*processor), "prepare after release accepts notes");
}

void resetClearsAudioHistory()
{
    auto actual = makeProcessor (128);
    auto reference = makeProcessor (128);
    juce::AudioBuffer<float> a (2, 128), b (2, 128);
    juce::MidiBuffer midi;
    for (int block = 0; block < 80; ++block)
    {
        fillSine (a, block * 128);
        midi.clear();
        if (block == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        actual->processBlock (a, midi);
    }
    actual->reset();
    float error = 0.0f;
    for (int block = 0; block < 40; ++block)
    {
        a.clear(); b.clear();
        midi.clear();
        if (block == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        actual->processBlock (a, midi);
        reference->processBlock (b, midi);
        error = std::max (error, difference (a, b));
    }
    check (error < 1.0e-6f, "host reset removes old audio and filter history");
}

void invalidAudioAndState()
{
    auto processor = makeProcessor (64);
    setParameter (*processor, "dryWet", 0.5f);
    juce::AudioBuffer<float> audio (2, 64);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    bool finite = true;
    for (int block = 0; block < 100; ++block)
    {
        fillSine (audio, block * 64);
        if (block == 0)
        {
            audio.setSample (0, 0, std::numeric_limits<float>::quiet_NaN());
            audio.setSample (0, 1, std::numeric_limits<float>::infinity());
            audio.setSample (0, 2, -std::numeric_limits<float>::infinity());
        }
        processor->processBlock (audio, midi);
        midi.clear();
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 64; ++i) finite &= std::isfinite (audio.getSample (c, i));
    }
    check (finite, "NaN/Inf input does not poison output or DSP history");
    setParameter (*processor, "character", 0.73f);
    juce::MemoryBlock state;
    processor->getStateInformation (state);
    auto restored = makeProcessor (64);
    restored->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    check (std::abs (restored->getValueTreeState().getRawParameterValue ("character")->load() - 0.73f) < 1.0e-6f,
           "APVTS state round trip preserves parameters");
    const char garbage[] = "not a plugin state";
    restored->setStateInformation (garbage, sizeof (garbage));
    check (std::abs (restored->getValueTreeState().getRawParameterValue ("character")->load() - 0.73f) < 1.0e-6f,
           "invalid state leaves parameters unchanged");
}

void formatMatrix()
{
    bool finite = true;
    for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto highQuality : { false, true })
            for (const int channels : { 1, 2 })
            {
                auto processor = makeProcessor (128, highQuality, rate);
                auto layout = processor->getBusesLayout();
                layout.inputBuses.set (0, channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
                layout.outputBuses.set (0, channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
                finite &= processor->setBusesLayout (layout);
                setParameter (*processor, "voiceCount", 8.0f);
                processor->prepareToPlay (rate, 128);
                int offset = 0;
                for (int iteration = 0; iteration < 36; ++iteration)
                {
                    const int sizes[] { 0, 1, 63, 128, 257, 1024 };
                    const int count = sizes[iteration % 6];
                    juce::AudioBuffer<float> audio (channels, count);
                    fillSine (audio, offset, rate);
                    juce::MidiBuffer midi;
                    for (int voice = 0; voice < 8; ++voice)
                        midi.addEvent (juce::MidiMessage::noteOn (1, 24 + voice * 11, 0.8f), 0);
                    midi.addEvent (juce::MidiMessage::noteOn (1, iteration % 2 == 0 ? 0 : 127, 1.0f), 0);
                    if (iteration % 3 == 0) midi.addEvent (juce::MidiMessage::allNotesOff (1), count / 2);
                    setParameter (*processor, "character", 1.0f);
                    setParameter (*processor, "characterMode", static_cast<float> (iteration % 4));
                    setParameter (*processor, "leadTuneEnabled", iteration % 2 == 0 ? 1.0f : 0.0f);
                    processor->processBlock (audio, midi);
                    for (int c = 0; c < channels; ++c)
                        for (int i = 0; i < count; ++i) finite &= std::isfinite (audio.getSample (c, i));
                    offset += count;
                }
            }
    check (finite, "format matrix: 4 rates, mono/stereo, psolaEnabled on/off (both PSOLA), variable sizes, extreme notes/Character");
}

#if defined (_MSC_VER) && defined (_DEBUG)
thread_local bool watchHeap = false;
thread_local int heapOperations = 0;
int __cdecl allocationHook (int, void*, size_t, int blockType, long, const unsigned char*, int)
{
    if (watchHeap && blockType != _CRT_BLOCK) ++heapOperations;
    return 1;
}
#endif

void midiAllocation()
{
    auto processor = makeProcessor (64);
    juce::AudioBuffer<float> audio (2, 257);
    fillSine (audio, 0);
    std::vector<juce::uint8> payload (4096, 1);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::createSysExMessage (payload.data(), static_cast<int> (payload.size())), 10);
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 20);
    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 200);
    midi.addEvent (juce::MidiMessage::midiClock(), 30);
#if defined (_MSC_VER) && defined (_DEBUG)
    const auto previousHook = _CrtSetAllocHook (allocationHook);
    heapOperations = 0;
    watchHeap = true;
#endif
    for (int callback = 0; callback < 32; ++callback)
    {
        fillSine (audio, callback * 257);
        processor->processBlock (audio, midi);
    }
#if defined (_MSC_VER) && defined (_DEBUG)
    watchHeap = false;
    _CrtSetAllocHook (previousHook);
    check (heapOperations == 0, "audio callback: zero CRT heap operations with SysEx and chunked MIDI");
#endif
    check (noNotes (*processor), "SysEx/clock ignored; following Note On/Off still handled");
}

// YIN difference kernels (directions/2026-11-28-yin-kernels.md): simd and fft
// must reproduce the reference loop up to rounding, write nothing above maxTau,
// and the default must be simd.
std::vector<float> harmonicFrame (double fundamentalHz, float scale)
{
    std::vector<float> frame (2048);
    for (size_t n = 0; n < frame.size(); ++n)
    {
        auto value = 0.0;
        for (int h = 1; h <= 8; ++h)
            value += (0.3 / h) * std::sin (2.0 * juce::MathConstants<double>::pi * fundamentalHz * h
                                           * static_cast<double> (n) / 44100.0);
        frame[n] = static_cast<float> (value) * scale;
    }
    return frame;
}

void yinKernels()
{
    using namespace voxchord;
    constexpr int frameLength = 2048;
    const int maxTaus[] = { 553, 601, 1201 };

    std::vector<std::pair<const char*, std::vector<float>>> frames;
    {
        std::mt19937 rng (1);
        std::uniform_real_distribution<float> uniform (-0.5f, 0.5f);
        std::vector<float> noise (frameLength);
        for (auto& s : noise)
            s = uniform (rng);
        frames.emplace_back ("noise", noise);
    }
    frames.emplace_back ("tone220", harmonicFrame (220.0, 1.0f));
    frames.emplace_back ("tone96", harmonicFrame (96.0, 1.0f));
    frames.emplace_back ("tone880", harmonicFrame (880.0, 1.0f));
    frames.emplace_back ("quiet", harmonicFrame (220.0, 0.003f));
    frames.emplace_back ("silence", std::vector<float> (frameLength, 0.0f));

    YinDifferenceFft fft;
    fft.prepare (frameLength);

    for (const char* kernel : { "simd", "fft" })
    {
        auto boundsOk = true;

        for (const auto& [name, frame] : frames)
        {
            auto matches = true;

            for (const auto maxTau : maxTaus)
            {
                std::vector<float> reference (frameLength, -1.0f), candidate (frameLength, -1.0f);
                computeYinDifferenceReference (frame.data(), frameLength, maxTau, reference.data());

                if (std::string (kernel) == "simd")
                    computeYinDifferenceSimd (frame.data(), frameLength, maxTau, candidate.data());
                else
                    fft.compute (frame.data(), frameLength, maxTau, candidate.data());

                auto mean = 0.0;
                for (int tau = 1; tau <= maxTau; ++tau)
                    mean += reference[static_cast<size_t> (tau)];
                mean /= maxTau;

                const auto tolerance = 1.0e-4 * mean + 1.0e-12;
                matches = matches && candidate[0] == 0.0f;
                for (int tau = 1; tau <= maxTau; ++tau)
                    matches = matches && std::abs (static_cast<double> (candidate[static_cast<size_t> (tau)])
                                                   - reference[static_cast<size_t> (tau)]) <= tolerance;

                for (int tau = maxTau + 1; tau < frameLength; ++tau)
                    boundsOk = boundsOk && candidate[static_cast<size_t> (tau)] == -1.0f;
            }

            const auto label = std::string ("yin kernel: ") + kernel + " matches reference (" + name + ")";
            check (matches, label.c_str());
        }

        const auto label = std::string ("yin kernel: ") + kernel + " writes only up to maxTau";
        check (boundsOk, label.c_str());
    }

    check (DetectorSettings{}.yinKernel == YinKernel::fft, "yin kernel: default is fft");

#if defined (_MSC_VER) && defined (_DEBUG)
    // The fft kernel allocates in prepare() only; the audio callback must not.
    EngineTestSettings fftSettings;
    fftSettings.detector.yinKernel = YinKernel::fft;
    auto processor = makeProcessor (64, true, 44100.0, fftSettings);
    juce::AudioBuffer<float> audio (2, 257);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 64, 0.8f), 0);
    const auto previousHook = _CrtSetAllocHook (allocationHook);
    heapOperations = 0;
    watchHeap = true;
    for (int callback = 0; callback < 32; ++callback)
    {
        fillSine (audio, callback * 257);
        processor->processBlock (audio, midi);
        midi.clear();
    }
    watchHeap = false;
    _CrtSetAllocHook (previousHook);
    check (heapOperations == 0, "yin kernel: fft audio callback makes zero CRT heap operations");
#endif
}

// --- Detector robustness (directions/2026-11-29-detector-highpass-candidate-threshold.md)

// Formant, Vowel, vowelA/I/U, normalisedRms, makeVowel and makeBass live in
// SyntheticSignals.h, shared with the replay harness.
using namespace voxchord::testsignals;

std::vector<float> makeSine (double f0, int length, double sampleRate, double rms)
{
    std::vector<double> signal (static_cast<size_t> (length));
    for (int i = 0; i < length; ++i)
        signal[static_cast<size_t> (i)] = std::sin (2.0 * juce::MathConstants<double>::pi * f0 * i / sampleRate);
    return normalisedRms (std::move (signal), rms);
}

voxchord::PitchState runDetector (const std::vector<float>& signal, double sampleRate,
                                 const voxchord::EngineTestSettings& testSettings = {})
{
    constexpr int blockSize = 128;
    auto processor = makeProcessor (blockSize, true, sampleRate, testSettings);
    juce::AudioBuffer<float> audio (2, blockSize);
    juce::MidiBuffer midi;
    for (size_t offset = 0; offset + blockSize <= signal.size(); offset += blockSize)
    {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < blockSize; ++i)
                audio.setSample (c, i, signal[offset + static_cast<size_t> (i)]);
        processor->processBlock (audio, midi);
    }
    return processor->getPitchState();
}

bool pitchWithin (float measuredHz, double trueHz, double cents)
{
    return measuredHz > 0.0f && std::abs (1200.0 * std::log2 (measuredHz / trueHz)) <= cents;
}

// A harmonic tone whose fundamental fades after a clean start, as when a singer turns
// away from the mic (12-02 far): harmonics 1-8 fall as 1/n, then from 0.35 s (50 ms
// crossfade) H1 drops to 0.05 and H3 becomes the strongest. The first-dip rule (the
// plugin's up to 0.7.0) then reads 3 x f0; the continuity rule keeps the period
// (directions/2026-12-04-k2-continuity-adoption.md item 4).
std::vector<float> makeWeakFundamentalAfterOnset (double f0, int length, double sampleRate, double rms)
{
    constexpr double before[] = { 1.0, 0.5, 0.33, 0.25, 0.2, 0.17, 0.14, 0.12 };
    constexpr double after[] = { 0.05, 0.3, 1.0, 0.2, 0.1, 0.08, 0.05, 0.04 };
    const auto switchAt = 0.35 * sampleRate, fade = 0.05 * sampleRate;
    std::vector<double> signal (static_cast<size_t> (length));
    for (int i = 0; i < length; ++i)
    {
        const auto g = juce::jlimit (0.0, 1.0, (i - switchAt) / fade);
        double value = 0.0;
        for (int h = 1; h <= 8; ++h)
            value += ((1.0 - g) * before[h - 1] + g * after[h - 1])
                   * std::sin (2.0 * juce::MathConstants<double>::pi * f0 * h * i / sampleRate);
        signal[static_cast<size_t> (i)] = value;
    }
    return normalisedRms (std::move (signal), rms);
}

// Runs the detector checks at one host rate. From 88.2 kHz the detector decimates
// (directions/2026-11-29-detector-decimation-high-rates.md), so every rate must
// behave like 44.1 kHz.
void detectorChecksAtRate (double rate)
{
    const auto length = static_cast<int> (0.7 * rate);
    const auto rateTag = " @ " + std::to_string (static_cast<int> (rate)) + " Hz";

    // Low male vowels must not jump an octave (or a twelfth) up.
    const std::tuple<const char*, double, const Vowel*> lowVoices[] = {
        { "i at C3 130.81 Hz", 130.81, &vowelI },
        { "u at D3 146.83 Hz", 146.83, &vowelU },
        { "a at E2 82.41 Hz", 82.41, &vowelA },
    };
    for (const auto& [name, f0, vowel] : lowVoices)
    {
        const auto state = runDetector (makeVowel (f0, *vowel, length, rate, 0.1), rate);
        const auto label = std::string ("detector: low male vowel ") + name + " detected, voiced" + rateTag;
        check (state.voiced && pitchWithin (state.diagnostics.rawPitchHz, f0, 50.0), label.c_str());
    }

    // A bass one octave below at the voice's RMS makes the mixture truly periodic at 2T.
    // Before 0.6.5 (no detector high-pass, threshold 0.25) these returned the bass/octave-down pitch.
    const std::pair<double, double> voiceAndBass[] = { { 196.0, 98.0 }, { 174.61, 87.31 } };
    for (const auto& [voiceHz, bassHz] : voiceAndBass)
    {
        auto mix = makeVowel (voiceHz, vowelA, length, rate, 0.1);
        const auto bass = makeBass (bassHz, 8, length, rate, 0.1);
        for (size_t i = 0; i < mix.size(); ++i)
            mix[i] += bass[i];
        const auto state = runDetector (mix, rate);
        const auto label = "detector: voice " + std::to_string (static_cast<int> (voiceHz)) + " Hz over a bass an octave below is the voice" + rateTag;
        check (pitchWithin (state.diagnostics.rawPitchHz, voiceHz, 50.0), label.c_str());
    }

    // A fundamental that fades after a clean start keeps its pitch (the continuity rule, since
    // 0.7.1). The premise check runs the same signal through the first-dip rule, which must
    // read it 3x up; otherwise the signal no longer tests anything.
    for (const auto f0 : { 196.0, 262.0 })
    {
        const auto signal = makeWeakFundamentalAfterOnset (f0, length, rate, 0.1);
        voxchord::EngineTestSettings firstDip;
        firstDip.detector.periodRule = voxchord::DetectorPeriodRule::firstBelowThreshold;
        const auto first = runDetector (signal, rate, firstDip);
        const auto state = runDetector (signal, rate);
        const auto name = std::to_string (static_cast<int> (f0)) + " Hz";
        const auto premise = "detector: premise, the first-dip rule reads a faded fundamental " + name + " 3x up" + rateTag;
        check (pitchWithin (first.diagnostics.rawPitchHz, 3.0 * f0, 50.0), premise.c_str());
        const auto label = "detector: a fundamental " + name + " that fades after a clean start keeps its pitch" + rateTag;
        check (state.voiced && pitchWithin (state.diagnostics.rawPitchHz, f0, 50.0), label.c_str());
    }

    // The RMS gate reads the unfiltered input: an 85 Hz tone at -40 dBFS RMS (about -52 dB after
    // the high-pass) stays above the -45 dB gate.
    {
        const auto state = runDetector (makeSine (85.0, length, rate, 0.01), rate);
        const auto label = "detector: RMS gate uses the unfiltered input (85 Hz at -40 dBFS stays voiced)" + rateTag;
        check (state.voiced && pitchWithin (state.diagnostics.rawPitchHz, 85.0, 50.0), label.c_str());
    }

    // The 0.1.11 self-test frequencies.
    auto sinesOk = true;
    for (const auto f0 : { 100.0, 150.0, 220.0, 261.63, 329.63, 440.0, 523.25, 600.0, 659.25, 700.0, 800.0, 880.0 })
    {
        const auto state = runDetector (makeSine (f0, length, rate, 0.14), rate);
        if (! pitchWithin (state.diagnostics.rawPitchHz, f0, 20.0))
        {
            std::printf ("  sine %.2f Hz -> raw %.2f Hz\n", f0, static_cast<double> (state.diagnostics.rawPitchHz));
            sinesOk = false;
        }
    }
    const auto label = "detector: sines 100-880 Hz within 20 cents" + rateTag;
    check (sinesOk, label.c_str());

    // Just under the 900 Hz ceiling. At a 44.1 kHz analysis rate the period (49.27 samples) puts
    // the integer dip on minLag (49); the parabolic step must use the real d' at minLag - 1.
    // With the old clamp it read d'(minLag) twice, moved the lag to 48.5 and gave 909 Hz.
    {
        const auto state = runDetector (makeSine (895.0, length, rate, 0.14), rate);
        const auto edgeLabel = "detector: 895 Hz sine at the lag floor stays voiced within 20 cents" + rateTag;
        check (state.voiced && pitchWithin (state.diagnostics.rawPitchHz, 895.0, 20.0), edgeLabel.c_str());
    }
}

void detectorRobustness()
{
    check (voxchord::DetectorSettings{}.periodRule == voxchord::DetectorPeriodRule::continuity,
           "detector: default period rule is continuity (since 0.7.1)");
    for (const auto rate : { 44100.0, 88200.0, 96000.0, 192000.0 })
        detectorChecksAtRate (rate);
}

// --- Two-axis tracker (directions/2026-11-29-tracker-two-axes.md)

constexpr Vowel femaleA {{ { 850.0, 100.0 }, { 1220.0, 120.0 }, { 2810.0, 170.0 } }};
constexpr Vowel femaleI {{ { 310.0, 70.0 }, { 2790.0, 140.0 }, { 3310.0, 180.0 } }};
constexpr Vowel femaleU {{ { 370.0, 70.0 }, { 950.0, 100.0 }, { 2670.0, 160.0 } }};

double formantGain (double f, const Vowel& vowel)
{
    auto gain = 1.0;
    for (const auto& formant : vowel)
    {
        const auto x = f / formant.hz;
        gain /= std::sqrt ((1.0 - x * x) * (1.0 - x * x)
                           + std::pow (f * formant.bandwidthHz / (formant.hz * formant.hz), 2.0));
    }
    return gain;
}

// Phase-continuous vowel segments (f0 = 0 gives silence), so a leap has no click.
std::vector<float> makeVowelSequence (const std::vector<std::pair<double, double>>& f0AndSeconds,
                                      const Vowel& vowel, double sampleRate, double rms)
{
    std::vector<double> signal;
    auto phase = 0.0;
    auto peakSegmentEnergy = 0.0;
    for (const auto& [f0, seconds] : f0AndSeconds)
    {
        const auto length = static_cast<int> (seconds * sampleRate);
        auto energy = 0.0;
        for (int i = 0; i < length; ++i)
        {
            auto s = 0.0;
            if (f0 > 0.0)
            {
                phase += 2.0 * juce::MathConstants<double>::pi * f0 / sampleRate;
                for (int k = 1; k * f0 < 5000.0; ++k)
                    s += formantGain (k * f0, vowel) / k * std::sin (k * phase);
            }
            signal.push_back (s);
            energy += s * s;
        }
        if (length > 0)
            peakSegmentEnergy = std::max (peakSegmentEnergy, energy / length);
    }
    // Scale so the loudest segment has the requested RMS (silence stays silent).
    const auto gain = peakSegmentEnergy > 0.0 ? rms / std::sqrt (peakSegmentEnergy) : 0.0;
    std::vector<float> result (signal.size());
    for (size_t i = 0; i < signal.size(); ++i)
        result[i] = static_cast<float> (signal[i] * gain);
    return result;
}

// The detector state after every 128-sample block.
std::vector<voxchord::PitchState> runDetectorTrace (const std::vector<float>& signal, double sampleRate,
                                                   const voxchord::EngineTestSettings& testSettings = {})
{
    constexpr int blockSize = 128;
    auto processor = makeProcessor (blockSize, true, sampleRate, testSettings);
    juce::AudioBuffer<float> audio (2, blockSize);
    juce::MidiBuffer midi;
    std::vector<voxchord::PitchState> trace;
    for (size_t offset = 0; offset + blockSize <= signal.size(); offset += blockSize)
    {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < blockSize; ++i)
                audio.setSample (c, i, signal[offset + static_cast<size_t> (i)]);
        processor->processBlock (audio, midi);
        trace.push_back (processor->getPitchState());
    }
    return trace;
}

// A vowel a at 220 Hz (0.1 RMS) for 1.6 s with white-noise bursts from noiseBurstStart to
// noiseBurstEnd: 40 ms each (5 ms ramps) every 120 ms, at noiseBurstRms. Then
// noise alone at the same level for 0.3 s from noiseOnlyStart. Fixed seed. 0.09 puts every
// burst frame in 0.55-0.75 (0.06: none; 0.11: some below 0.55, which ends the gate by design).
constexpr double noiseBurstStart = 0.5, noiseBurstEnd = 1.3, noiseOnlyStart = 1.6;
constexpr double noiseBurstRms = 0.09;

std::vector<float> makeVowelWithNoiseBursts (double sampleRate)
{
    auto signal = makeVowelSequence ({ { 220.0, noiseOnlyStart }, { 0.0, 0.3 } }, vowelA, sampleRate, 0.1);
    juce::Random random (20261205);
    const auto noiseScale = noiseBurstRms * std::sqrt (3.0); // uniform [-1, 1] has RMS 1/sqrt(3)
    for (size_t i = 0; i < signal.size(); ++i)
    {
        const auto t = static_cast<double> (i) / sampleRate;
        auto gain = 0.0;
        if (t >= noiseOnlyStart)
        {
            gain = 1.0;
        }
        else if (t >= noiseBurstStart && t < noiseBurstEnd)
        {
            const auto inBurst = std::fmod (t - noiseBurstStart, 0.12);
            if (inBurst < 0.04)
                gain = juce::jmin (1.0, inBurst / 0.005, (0.04 - inBurst) / 0.005);
        }
        const auto noise = 2.0 * random.nextDouble() - 1.0;
        signal[i] += static_cast<float> (gain * noiseScale * noise);
    }
    return signal;
}

void trackerChecks()
{
    constexpr double rate = 44100.0;
    const auto blockSeconds = 128.0 / rate;

    // Female vowels: voiced, and the tracked pitch is the sung note.
    const std::pair<const char*, const Vowel*> femaleVowels[] = { { "a", &femaleA }, { "i", &femaleI }, { "u", &femaleU } };
    auto femaleOk = true;
    for (const auto& [name, vowel] : femaleVowels)
        for (const auto f0 : { 261.63, 523.25, 783.99 })
        {
            const auto state = runDetector (makeVowel (f0, *vowel, static_cast<int> (0.7 * rate), rate, 0.1), rate);
            if (! (state.voiced && pitchWithin (state.correctionInputPitchHz, f0, 50.0)))
            {
                std::printf ("  female %s %.2f Hz -> tracked %.2f Hz, voiced %d\n", name, f0,
                             static_cast<double> (state.correctionInputPitchHz), state.voiced ? 1 : 0);
                femaleOk = false;
            }
        }
    check (femaleOk, "tracker: synthetic female vowels a/i/u at 262/523/784 Hz are tracked and voiced");

    // A leap must not drop the gate on confident frames, and the new note is reached quickly.
    for (const auto to : { 330.0, 440.0 })
    {
        const auto trace = runDetectorTrace (makeVowelSequence ({ { 220.0, 0.6 }, { to, 0.6 } }, vowelA, rate, 0.1), rate);
        auto drops = 0;
        auto reachedAt = -1.0;
        for (size_t b = 0; b < trace.size(); ++b)
        {
            const auto t = static_cast<double> (b + 1) * blockSeconds;
            if (t <= 0.6 || t > 0.95)
                continue;
            if (trace[b].diagnostics.confidence >= 0.75f && ! trace[b].voiced)
                ++drops;
            if (reachedAt < 0.0 && pitchWithin (trace[b].correctionInputPitchHz, to, 50.0))
                reachedAt = t - 0.6;
        }
        const auto label = "tracker: leap 220 -> " + std::to_string (static_cast<int> (to))
                         + " Hz keeps the gate on confident frames and reaches the new note within 100 ms";
        if (drops != 0 || reachedAt < 0.0 || reachedAt > 0.1)
            std::printf ("  leap to %.0f Hz: gate drops %d, reached after %.3f s\n", to, drops, reachedAt);
        check (drops == 0 && reachedAt >= 0.0 && reachedAt <= 0.1, label.c_str());
    }

    // After a silence longer than the hold, the tracker forgets the old note and the
    // first tracked value of the next note is that note (no glide from 110 Hz).
    {
        const auto trace = runDetectorTrace (makeVowelSequence ({ { 110.0, 0.5 }, { 0.0, 0.25 }, { 220.0, 0.4 } }, vowelA, rate, 0.1), rate);
        auto wentIdle = false;
        auto firstTracked = 0.0f;
        for (size_t b = 0; b < trace.size(); ++b)
        {
            const auto t = static_cast<double> (b + 1) * blockSeconds;
            if (t > 0.5 && t < 0.75 && trace[b].trackState == voxchord::TrackState::idle && trace[b].correctionInputPitchHz <= 0.0f)
                wentIdle = true;
            if (t >= 0.75 && trace[b].trackState == voxchord::TrackState::tracking)
            {
                firstTracked = trace[b].correctionInputPitchHz;
                break;
            }
        }
        if (! wentIdle || ! pitchWithin (firstTracked, 220.0, 50.0))
        {
            std::printf ("  reset: went idle %d, first tracked %.2f Hz\n", wentIdle ? 1 : 0, static_cast<double> (firstTracked));
        }
        check (wentIdle && pitchWithin (firstTracked, 220.0, 50.0),
               "tracker: a silence longer than the hold clears the pitch; the next note starts at its own pitch");
    }

    // Hysteresis gate (the plugin's since 0.7.2): short noise bursts over a sung vowel, as
    // band peaks over a voice, pull confidence into 0.55-0.75 without ending the note. The
    // gate stays open on the held pitch, and noise alone after the vowel closes it. The
    // premise check runs the same signal with the single gate (the plugin's up to 0.7.1),
    // which must drop the gate in the bursts; otherwise the signal no longer tests anything.
    {
        const auto signal = makeVowelWithNoiseBursts (rate);
        voxchord::EngineTestSettings singleGate;
        singleGate.detector.gateMode = voxchord::DetectorGateMode::single;
        const auto singleTrace = runDetectorTrace (signal, rate, singleGate);
        const auto trace = runDetectorTrace (signal, rate);

        auto singleDrops = 0, drops = 0, wrong = 0, zoneBlocks = 0, belowZone = 0;
        auto closedAt = -1.0;
        for (size_t b = 0; b < trace.size(); ++b)
        {
            const auto t = static_cast<double> (b + 1) * blockSeconds;
            if (t > noiseBurstStart && t <= noiseBurstEnd)
            {
                singleDrops += singleTrace[b].voiced ? 0 : 1;
                drops += trace[b].voiced ? 0 : 1;
                if (trace[b].voiced && ! pitchWithin (trace[b].correctionInputPitchHz, 220.0, 50.0))
                    ++wrong;
                if (trace[b].diagnostics.confidence >= 0.55f && trace[b].diagnostics.confidence < 0.75f)
                    ++zoneBlocks;
                if (trace[b].diagnostics.confidence < 0.55f)
                    ++belowZone;
            }
            if (closedAt < 0.0 && t > noiseOnlyStart && ! trace[b].voiced)
                closedAt = t - noiseOnlyStart;
        }
        std::printf ("  noise bursts: single drops %d, hysteresis drops %d, wrong %d, zone blocks %d, below zone %d, "
                     "closed %.3f s into noise alone\n", singleDrops, drops, wrong, zoneBlocks, belowZone, closedAt);
        check (singleDrops >= 20 && zoneBlocks >= 20 && belowZone == 0,
               "tracker: premise, noise bursts over a vowel put confidence in 0.55-0.75 and drop the single gate");
        check (drops == 0 && wrong == 0,
               "tracker: the hysteresis gate stays open on the sung pitch through noise bursts");
        check (closedAt >= 0.0 && closedAt <= 0.06,
               "tracker: noise alone after the vowel closes the hysteresis gate within 60 ms");
    }

    check (voxchord::DetectorSettings{}.gateMode == voxchord::DetectorGateMode::hysteresis && voxchord::DetectorSettings{}.harmonicCorrection,
           "tracker: defaults are hysteresis gate (since 0.7.2) and harmonic correction on");
}

// Harmonic tone with a slow vibrato and 20 ms fades. levelsDb gives each harmonic's
// level; the 3rd harmonic moves from thirdStartDb to thirdEndDb between changeStart
// and changeEnd seconds.
std::vector<float> makeHarmonicTone (double f0, const std::vector<double>& levelsDb, double thirdStartDb, double thirdEndDb,
                                     double changeStart, double changeEnd, double seconds, double sampleRate, double rms)
{
    const auto length = static_cast<int> (seconds * sampleRate);
    std::vector<double> signal (static_cast<size_t> (length), 0.0);
    const auto twoPi = 2.0 * juce::MathConstants<double>::pi;
    auto phase = 0.0;
    for (int i = 0; i < length; ++i)
    {
        const auto t = i / sampleRate;
        const auto f = f0 * std::pow (2.0, 20.0 / 1200.0 * std::sin (twoPi * 5.5 * t));
        phase += twoPi * f / sampleRate;
        const auto progress = juce::jlimit (0.0, 1.0, (t - changeStart) / (changeEnd - changeStart));
        auto s = 0.0;
        for (size_t k = 0; k < levelsDb.size(); ++k)
        {
            const auto db = k == 2 ? thirdStartDb + (thirdEndDb - thirdStartDb) * progress : levelsDb[k];
            s += juce::Decibels::decibelsToGain (db, -200.0) * std::sin (static_cast<double> (k + 1) * phase);
        }
        const auto fade = std::min ({ 1.0, i / (0.02 * sampleRate), (length - i) / (0.02 * sampleRate) });
        signal[static_cast<size_t> (i)] = s * fade;
    }
    return normalisedRms (std::move (signal), rms);
}

// Supported low range (since 0.6.10): voices from A1 (110 Hz, Live naming) up.
// The harmonic levels were measured where a pressed low "u" (about 101 Hz) was
// detected an octave up: the 3rd harmonic fell from -5 to -14 dB late in the note
// while the fundamental stayed strongest. At G1 (98/100.5 Hz) the 120 Hz detector
// high-pass lowers the fundamental by about 7-8 dB and this octave-up error is a
// known limitation (the 0.6.8 dip-evidence correction was removed in 0.6.10; see
// SPEC "Pitch Detector"). A1 must keep its own pitch.
// --- Lead Tune note hysteresis (0.7.3; TESTLOG 2026-12-06, blind A/B)

// The processor state after every 128-sample block, with Lead Tune on.
std::vector<voxchord::PitchState> runLeadTrace (const std::vector<float>& signal, double sampleRate,
                                               const voxchord::EngineTestSettings& testSettings = {})
{
    constexpr int blockSize = 128;
    auto processor = std::make_unique<VoxChordAudioProcessor>();
    processor->setEngineTestSettings (testSettings);
    setParameter (*processor, "leadTuneEnabled", 1.0f);
    processor->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> audio (2, blockSize);
    juce::MidiBuffer midi;
    std::vector<voxchord::PitchState> trace;
    for (size_t offset = 0; offset + blockSize <= signal.size(); offset += blockSize)
    {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < blockSize; ++i)
                audio.setSample (c, i, signal[offset + static_cast<size_t> (i)]);
        processor->processBlock (audio, midi);
        trace.push_back (processor->getPitchState());
    }
    return trace;
}

int midiNoteOf (float hz)
{
    return hz > 0.0f ? juce::roundToInt (69.0 + 12.0 * std::log2 (static_cast<double> (hz) / 440.0)) : -1;
}

// The Lead Tune's target note in every tuned block from fromSeconds on.
std::vector<std::pair<double, int>> leadNotes (const std::vector<voxchord::PitchState>& trace, double fromSeconds)
{
    std::vector<std::pair<double, int>> notes;
    for (size_t b = 0; b < trace.size(); ++b)
    {
        const auto t = static_cast<double> (b + 1) * 128.0 / 48000.0;
        if (t >= fromSeconds && trace[b].diagnostics.leadTargetHz > 0.0f)
            notes.emplace_back (t, midiNoteOf (trace[b].diagnostics.leadTargetHz));
    }
    return notes;
}

void leadTuneChecks()
{
    const auto rate = 48000.0;
    const auto pluginHysteresis = voxchord::EngineTestSettings{}.leadNoteHysteresisCents;
    check (pluginHysteresis == 20.0f, "lead tune: the default note hysteresis is 20 cents (since 0.7.3)");

    const auto runWithHysteresis = [&] (const std::vector<float>& signal, float cents)
    {
        voxchord::EngineTestSettings settings;
        settings.leadNoteHysteresisCents = cents;
        return runLeadTrace (signal, rate, settings);
    };
    const auto changes = [] (const std::vector<std::pair<double, int>>& notes)
    {
        auto count = 0;
        for (size_t i = 1; i < notes.size(); ++i)
            count += notes[i].second != notes[i - 1].second ? 1 : 0;
        return count;
    };

    // A voice wobbling across the half-semitone: G3 + 45 c +- 15 c at 5 Hz for 2 s (5 ms
    // phase-continuous steps). Without hysteresis the target flips between G3 and G#3 (the
    // premise); with the plugin's 20 cents it keeps one note.
    {
        std::vector<std::pair<double, double>> segments;
        for (auto t = 0.0; t < 2.0; t += 0.005)
            segments.emplace_back (440.0 * std::pow (2.0, (-1400.0 + 45.0 + 15.0 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.0 * t)) / 1200.0), 0.005);
        const auto signal = makeVowelSequence (segments, vowelA, rate, 0.1);
        const auto offNotes = leadNotes (runWithHysteresis (signal, 0.0f), 0.2);
        const auto onNotes = leadNotes (runLeadTrace (signal, rate), 0.2);
        std::printf ("  lead wobble: target changes without hysteresis %d, with %.0f c %d (tuned blocks %zu)\n",
                     changes (offNotes), static_cast<double> (pluginHysteresis), changes (onNotes), onNotes.size());
        check (changes (offNotes) >= 6 && offNotes.size() > 500,
               "lead tune: premise, a voice wobbling across the half-semitone flips the nearest-semitone target");
        check (changes (onNotes) == 0 && onNotes.size() > 500,
               "lead tune: with note hysteresis the target keeps one note through the wobble");
    }

    // A clean step G3 -> A3 (+200 c), both 10 c sharp: the target reaches A3 no later than
    // without hysteresis (within one detector hop) and stays there.
    {
        const auto sharp = std::pow (2.0, 10.0 / 1200.0);
        const auto signal = makeVowelSequence ({ { 196.0 * sharp, 0.6 }, { 220.0 * sharp, 0.6 } }, vowelA, rate, 0.1);
        const auto reach = [] (const std::vector<std::pair<double, int>>& notes, bool& stays)
        {
            auto at = -1.0;
            stays = true;
            for (const auto& [t, note] : notes)
            {
                if (t <= 0.6)
                    continue;
                if (at < 0.0 && note == 57)
                    at = t - 0.6;
                else if (at >= 0.0 && note != 57)
                    stays = false;
            }
            return at;
        };
        auto offStays = true, onStays = true;
        const auto offAt = reach (leadNotes (runWithHysteresis (signal, 0.0f), 0.0), offStays);
        const auto onAt = reach (leadNotes (runLeadTrace (signal, rate), 0.0), onStays);
        std::printf ("  lead step G3 -> A3: reached after %.3f s without hysteresis, %.3f s with\n", offAt, onAt);
        check (offAt >= 0.0 && onAt >= 0.0 && onAt <= offAt + 0.012 && onAt <= 0.1 && onStays,
               "lead tune: with note hysteresis a clean semitone step G3 -> A3 is followed as fast as without");
    }
}

void harmonicEvidenceChecks()
{
    const std::vector<double> levels { 0.0, -2.0, -5.0, -1.0, -24.0, -27.0, -32.0, -39.0, -45.0, -44.0 };

    for (const auto rate : { 44100.0, 48000.0 })
        for (const auto f0 : { 110.0 })
        {
            const auto trace = runDetectorTrace (makeHarmonicTone (f0, levels, -5.0, -14.0, 0.6, 0.7, 1.5, rate, 0.05), rate);
            const auto blockSeconds = 128.0 / rate;
            auto frames = 0;
            auto correct = 0;
            for (size_t b = 0; b < trace.size(); ++b)
            {
                const auto t = static_cast<double> (b + 1) * blockSeconds;
                if (t < 0.2 || t > 1.3 || trace[b].diagnostics.confidence < 0.75f)
                    continue;
                ++frames;
                if (pitchWithin (trace[b].correctionInputPitchHz, f0, 50.0))
                    ++correct;
            }
            const auto passed = frames > 0 && correct >= frames * 95 / 100;
            const auto label = "detector: low note whose 3rd harmonic fades mid-note at " + juce::String (f0, 1).toStdString()
                             + " Hz, " + std::to_string (static_cast<int> (rate)) + " Hz keeps its own pitch";
            if (! passed)
                std::printf ("  %.1f Hz at %.0f Hz: %d of %d confident blocks within 50 cents\n", f0, rate, correct, frames);
            check (passed, label.c_str());
        }
}

// Pitch of a steady output stretch by normalised autocorrelation (40-1000 Hz): the
// shortest lag that is a local maximum within 10 % of the best one, refined by a parabola.
double outputPitchHz (const std::vector<float>& x, double rate)
{
    const auto minLag = static_cast<int> (rate / 1000.0);
    const auto maxLag = static_cast<int> (rate / 40.0);
    if (x.size() < static_cast<size_t> (maxLag) * 3)
        return 0.0;

    double energy = 0.0;
    for (const auto v : x)
        energy += static_cast<double> (v) * v;
    if (energy <= 1.0e-9)
        return 0.0;

    std::vector<double> r (static_cast<size_t> (maxLag) + 2, 0.0);
    for (int lag = minLag; lag <= maxLag + 1; ++lag)
    {
        double sum = 0.0;
        for (size_t i = 0; i + static_cast<size_t> (lag) < x.size(); ++i)
            sum += static_cast<double> (x[i]) * x[i + static_cast<size_t> (lag)];
        r[static_cast<size_t> (lag)] = sum / energy;
    }

    double best = 0.0;
    for (int lag = minLag + 1; lag <= maxLag; ++lag)
        best = std::max (best, r[static_cast<size_t> (lag)]);

    for (int lag = minLag + 1; lag <= maxLag; ++lag)
    {
        const auto a = r[static_cast<size_t> (lag - 1)], b = r[static_cast<size_t> (lag)], c = r[static_cast<size_t> (lag + 1)];
        if (b >= 0.9 * best && b >= a && b >= c)
        {
            const auto den = a - 2.0 * b + c;
            const auto offset = std::abs (den) > 1.0e-12 ? std::clamp (0.5 * (a - c) / den, -0.5, 0.5) : 0.0;
            return rate / (lag + offset);
        }
    }
    return 0.0;
}

// The harmony ratio range end to end (directions/2026-11-30-pitch-ratio-clamp.md):
// a high voice (C4, 523 Hz, Live naming) and one held key; the wet output's pitch is
// measured over a steady stretch. The PSOLA engine must reach keys more than two
// octaves below the voice (its clamp is 1/16). Until 0.6.10 a Classic-range clamp in
// getPitchRatioForNote stopped it at 0.25. Since 0.6.13 psolaEnabled is ignored, so
// "off" must also give the PSOLA result (the Classic engine is no longer reachable).
struct HarmonyResult
{
    double pitchHz = 0.0;     // measured on the wet output
    double ratioUsed = 0.0;   // PitchState::representativePitchRatioClamped at the end
};

HarmonyResult harmonyPitchFor (bool highQuality, double rate, double inputHz, int midiNote)
{
    constexpr int block = 256;
    auto processor = makeProcessor (block, highQuality, rate);
    const std::vector<double> levels { 0.0, -4.0, -8.0, -12.0, -16.0, -20.0, -24.0, -28.0 };
    const auto input = makeHarmonicTone (inputHz, levels, -8.0, -8.0, 0.0, 1.0, 1.6, rate, 0.1); // constant 3rd harmonic

    juce::AudioBuffer<float> audio (2, block);
    std::vector<float> output;
    output.reserve (input.size());

    for (size_t start = 0; start + block <= input.size(); start += block)
    {
        for (int i = 0; i < block; ++i)
            for (int c = 0; c < 2; ++c)
                audio.setSample (c, i, input[start + static_cast<size_t> (i)]);

        juce::MidiBuffer midi;
        if (start == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, midiNote, 0.8f), 0);
        processor->processBlock (audio, midi);

        for (int i = 0; i < block; ++i)
            output.push_back (audio.getSample (0, i));
    }

    const auto from = static_cast<size_t> (0.9 * rate), to = static_cast<size_t> (1.3 * rate);
    HarmonyResult result;
    result.pitchHz = outputPitchHz (std::vector<float> (output.begin() + static_cast<std::ptrdiff_t> (from),
                                                        output.begin() + static_cast<std::ptrdiff_t> (to)), rate);
    result.ratioUsed = processor->getPitchState().diagnostics.representativePitchRatioClamped;
    return result;
}

void pitchRatioRange()
{
    const auto inputHz = 523.25; // C4, Live naming
    const auto keyHz = [] (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); };
    const auto centsOff = [] (double measured, double wanted) { return measured > 0.0 ? std::abs (1200.0 * std::log2 (measured / wanted)) : 1.0e9; };

    // Output pitch must follow the key; the ratio the engine reports must be the one it uses.
    struct Case { bool hq; double rate; int note; const char* label; };
    const Case cases[] {
        { true, 44100.0, 61, "High Quality, key C#3 (ratio 0.53)" },
        { true, 44100.0, 49, "High Quality, key C#2 (ratio 0.26)" },
        { true, 44100.0, 43, "High Quality, key G1 (ratio 0.19), below the Classic clamp" },
        { true, 44100.0, 37, "High Quality, key C#1 (ratio 0.13), below the Classic clamp" },
        { true, 48000.0, 37, "High Quality at 48 kHz, key C#1 (ratio 0.13)" },
        { false, 44100.0, 37, "psolaEnabled off (ignored since 0.6.13), key C#1 (ratio 0.13)" } };

    for (const auto& c : cases)
    {
        const auto r = harmonyPitchFor (c.hq, c.rate, inputHz, c.note);
        const auto wantedRatio = keyHz (c.note) / inputHz;
        const auto pitchOk = centsOff (r.pitchHz, keyHz (c.note)) <= 50.0;
        const auto ratioOk = centsOff (r.ratioUsed, wantedRatio) <= 50.0;
        if (! pitchOk || ! ratioOk)
            std::printf ("  %s: output %.1f Hz (key %.1f Hz), ratio used %.3f (wanted %.3f)\n",
                         c.label, r.pitchHz, keyHz (c.note), r.ratioUsed, wantedRatio);
        check (pitchOk, (std::string ("harmony ratio: voice C4, ") + c.label + ", output follows the key").c_str());
        check (ratioOk, (std::string ("harmony ratio: voice C4, ") + c.label + ", reported ratio is the one used").c_str());
    }
}

// PSOLA analysis marks (directions/2026-11-30-psola-mark-correlation.md).
// Synthetic voice: a smooth glottal pulse train (open quotient oq, closing part
// closeFraction of it, differentiated for lip radiation) with +-30 cent / 5.5 Hz
// vibrato, 0.4 % period jitter and 6 % shimmer, through three formant resonators,
// plus breath noise 35 dB down. The "hard a" family puts a strong, narrow first
// formant near 750-850 Hz, which gives the glottal peak and the next formant peak
// almost the same height, as measured on the recorded sustained "a".
struct SyntheticVowel
{
    std::array<std::array<double, 2>, 3> formants; // { frequency Hz, bandwidth Hz }
    double openQuotient = 0.6;
    double closeFraction = 0.4;
    bool invert = false;
};

std::vector<float> makeSyntheticVowel (double f0, const SyntheticVowel& v, double seconds, double rate, uint32_t seed)
{
    const auto n = static_cast<size_t> (seconds * rate);
    std::vector<double> source (n, 0.0);
    std::mt19937 random (seed);
    std::uniform_real_distribution<double> uniform (-0.5, 0.5);
    double phase = 0.0, amplitude = 1.0, jitter = 0.0;

    for (size_t i = 0; i < n; ++i)
    {
        const auto t = static_cast<double> (i) / rate;
        const auto f = f0 * std::pow (2.0, (30.0 / 1200.0) * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t)) * (1.0 + jitter);
        const auto previous = phase;
        phase += f / rate;
        if (std::floor (phase) != std::floor (previous))
        {
            jitter = 0.004 * uniform (random);
            amplitude = 1.0 + 0.06 * uniform (random);
        }
        const auto u = phase - std::floor (phase);
        const auto rise = v.openQuotient * (1.0 - v.closeFraction);
        source[i] = amplitude * (u < rise ? 0.5 * (1.0 - std::cos (juce::MathConstants<double>::pi * u / rise))
                               : u < v.openQuotient ? std::cos (juce::MathConstants<double>::halfPi * (u - rise) / (v.openQuotient - rise))
                               : 0.0);
    }

    for (size_t i = n - 1; i > 0; --i)
        source[i] -= source[i - 1];

    for (const auto& formant : v.formants)
    {
        const auto r = std::exp (-juce::MathConstants<double>::pi * formant[1] / rate);
        const auto a1 = 2.0 * r * std::cos (2.0 * juce::MathConstants<double>::pi * formant[0] / rate);
        const auto a2 = -r * r;
        double y1 = 0.0, y2 = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const auto y = source[i] + a1 * y1 + a2 * y2;
            y2 = y1;
            y1 = y;
            source[i] = y;
        }
    }

    double peak = 0.0;
    for (const auto s : source)
        peak = std::max (peak, std::abs (s));

    std::vector<float> out (n);
    const auto sign = v.invert ? -1.0 : 1.0;
    for (size_t i = 0; i < n; ++i)
        out[i] = static_cast<float> (sign * 0.3 * source[i] / peak + 0.3 * 0.018 * uniform (random));
    return out;
}

// Runs one shifter (the plugin's PSOLA settings) with the true pitch per block and
// returns the share of marks after 0.3 s that lie more than 0.1 period from the prediction.
double markSlipPercent (const std::vector<float>& input, double f0, double rate, voxchord::PsolaMarkRule rule)
{
    voxchord::PsolaShifter shifter;
    shifter.prepare (rate, rule);
    shifter.setPitchRatio (1.5f);
    shifter.setVoiced (true);

    constexpr int block = 128;
    std::vector<float> output (block);
    const auto warmUp = static_cast<size_t> (0.3 * rate);
    bool counting = false;

    for (size_t start = 0; start + block <= input.size(); start += block)
    {
        const auto t = static_cast<double> (start) / rate;
        shifter.setInputPitchHz (static_cast<float> (f0 * std::pow (2.0, (30.0 / 1200.0) * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t))));
        if (! counting && start >= warmUp)
        {
            shifter.resetMarkStats();
            counting = true;
        }
        shifter.processBlock (input.data() + start, output.data(), block);
    }

    const auto& stats = shifter.getMarkStats();
    return stats.marks > 0 ? 100.0 * static_cast<double> (stats.slips) / static_cast<double> (stats.marks) : 100.0;
}

// After reset the shifter has no period, so it places no marks while silent, but
// writePos keeps advancing. The first voiced block must start marking near writePos,
// not catch up on every mark since reset inside one sample (0.7.4 dropout).
void psolaLongSilenceOnset()
{
    constexpr double rate = 48000.0;
    constexpr int block = 512;
    voxchord::PsolaShifter shifter;
    shifter.prepare (rate);
    shifter.setPitchRatio (1.5f);
    shifter.setVoiced (true);

    std::vector<float> silence (block, 0.0f), tone (block), output (block);
    for (int i = 0; i < block; ++i)
        tone[static_cast<size_t> (i)] = 0.3f * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / rate));

    for (const auto silentSeconds : { 60.0, 5.0 }) // the second pass follows reset(), as PANIC does
    {
        shifter.reset();
        shifter.resetMarkStats();

        for (int b = 0; b < static_cast<int> (silentSeconds * rate) / block; ++b)
            shifter.processBlock (silence.data(), output.data(), block);

        shifter.setInputPitchHz (220.0f);
        shifter.processBlock (tone.data(), output.data(), block);

        // one block holds 512 / 218 = 2.3 periods
        const auto label = "psola: first voiced block after " + std::to_string (static_cast<int> (silentSeconds))
                         + " s of silence places only its own marks (" + std::to_string (shifter.getMarkStats().marks) + ")";
        check (shifter.getMarkStats().marks <= 4, label.c_str());
    }
}

void psolaMarkChecks()
{
    using voxchord::PsolaMarkRule;
    check (voxchord::EngineTestSettings{}.psolaMarkRule == PsolaMarkRule::correlation, "psola marks: default is correlation");
    check (voxchord::EngineTestSettings{}.psolaRightHalfWidthFactor == voxchord::PsolaShifter::defaultRightHalfWidthFactor,
           "psola right half: default is the plugin's");

    std::vector<std::pair<std::string, SyntheticVowel>> standard {
        { "a", { { { { 730, 90 }, { 1090, 110 }, { 2440, 170 } } } } },
        { "i", { { { { 270, 60 }, { 2290, 100 }, { 3010, 120 } } } } },
        { "u", { { { { 300, 60 }, { 870, 90 }, { 2240, 120 } } } } },
        { "e", { { { { 530, 70 }, { 1840, 100 }, { 2480, 140 } } } } },
        { "o", { { { { 570, 80 }, { 840, 90 }, { 2410, 140 } } } } } };

    std::vector<std::pair<std::string, SyntheticVowel>> hardA;
    for (const auto f1 : { 750.0, 850.0 })
        for (const auto b1 : { 40.0, 60.0, 90.0 })
            for (const auto oq : { 0.5, 0.7 })
                for (const auto close : { 0.2, 0.4 })
                    for (const auto invert : { false, true })
                        hardA.push_back ({ "hard a " + std::to_string (static_cast<int> (f1)) + "/" + std::to_string (static_cast<int> (b1)),
                                           { { { { f1, b1 }, { 1150, 110 }, { 2500, 170 } } }, oq, close, invert } });

    for (const auto rate : { 44100.0, 48000.0 })
    {
        int signals = 0, newOver = 0, oldOver = 0;
        double worst = 0.0;
        std::string worstLabel;

        // The strongest-peak rule only runs on the hard-a family (enough to show the
        // test sees the fault, and it keeps the Debug run short).
        const auto run = [&] (const std::string& label, const SyntheticVowel& vowel, int midiNote, bool alsoOldRule)
        {
            const auto f0 = 440.0 * std::pow (2.0, (midiNote - 69) / 12.0);
            const auto input = makeSyntheticVowel (f0, vowel, 1.0, rate, static_cast<uint32_t> (midiNote * 31 + label.size()));
            const auto slipNew = markSlipPercent (input, f0, rate, PsolaMarkRule::correlation);
            if (alsoOldRule)
                oldOver += markSlipPercent (input, f0, rate, PsolaMarkRule::highestPeak) > 2.0 ? 1 : 0;
            ++signals;
            newOver += slipNew > 2.0 ? 1 : 0;
            if (slipNew > worst)
            {
                worst = slipNew;
                worstLabel = label + " at " + std::to_string (static_cast<int> (std::lround (f0))) + " Hz";
            }
        };

        for (const auto& [label, vowel] : standard)
            for (int note = 43; note <= 79; note += 3) // G1 .. G4 (Live naming), every 3 semitones
                run (label, vowel, note, false);

        for (const auto& [label, vowel] : hardA)
            for (int note = 43; note <= 67; note += 3) // G1 .. G3
                run (label, vowel, note, true);

        const auto rateText = std::to_string (static_cast<int> (rate)) + " Hz";
        std::printf ("  %s: %d signals; correlation rule over 2 %%: %d (worst %.1f %% at %s); strongest-peak rule over 2 %%: %d\n",
                     rateText.c_str(), signals, newOver, worst, worstLabel.c_str(), oldOver);
        check (newOver == 0, ("psola marks: correlation keeps every synthetic vowel under 2 % slips, " + rateText).c_str());
        check (oldOver >= 10, ("psola marks: the strongest-peak rule slips on the hard-a vowels (the test sees the fault), " + rateText).c_str());
    }
}

std::unique_ptr<VoxChordAudioProcessor> makeProcessorOfType (juce::AudioProcessor::WrapperType type)
{
    // setTypeOfNextNewPlugin is thread-local and is not reset by JUCE, so put it
    // back at once: every other test must keep building wrapperType_Undefined.
    juce::AudioProcessor::setTypeOfNextNewPlugin (type);
    auto processor = std::make_unique<VoxChordAudioProcessor>();
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
    return processor;
}

// Feeds a 220 Hz sine on ch1 only (ch0 silent) through the dry path for ~0.5 s
// and returns the output peak of the last block.
float lastBlockPeakWithSignalOnCh1Only (juce::AudioProcessor::WrapperType type, float inputSource)
{
    constexpr double rate = 44100.0;
    constexpr int blockSize = 512;
    auto processor = makeProcessorOfType (type);
    setParameter (*processor, "dryWet", 0.0f);
    setParameter (*processor, "inputSource", inputSource);
    processor->prepareToPlay (rate, blockSize);

    juce::AudioBuffer<float> audio (2, blockSize);
    juce::MidiBuffer midi;
    auto peak = 0.0f;
    for (int block = 0; block < 44; ++block)
    {
        audio.clear();
        for (int i = 0; i < blockSize; ++i)
            audio.setSample (1, i, 0.2f * std::sin (static_cast<float> (
                2.0 * juce::MathConstants<double>::pi * 220.0 * (block * blockSize + i) / rate)));
        processor->processBlock (audio, midi);
        peak = audio.getMagnitude (0, blockSize);
    }
    return peak;
}

void inputRouting()
{
    constexpr float autoDetect = 0.0f, input2 = 2.0f;
    constexpr float silent = 1.0e-4f, audible = 0.05f;
    const auto vst3 = juce::AudioProcessor::wrapperType_VST3;
    const auto standalone = juce::AudioProcessor::wrapperType_Standalone;

    check (lastBlockPeakWithSignalOnCh1Only (vst3, input2) < silent,
           "input routing: VST3 ignores Input 2 and reads ch0 only");
    check (lastBlockPeakWithSignalOnCh1Only (vst3, autoDetect) < silent,
           "input routing: VST3 ignores Auto and reads ch0 only");
    check (lastBlockPeakWithSignalOnCh1Only (standalone, input2) > audible,
           "input routing: Standalone Input 2 reads ch1");
    check (lastBlockPeakWithSignalOnCh1Only (standalone, autoDetect) > audible,
           "input routing: Standalone Auto picks the louder ch1");

    auto processor = std::make_unique<VoxChordAudioProcessor>();
    auto inputSourceFound = false, inputSourceAutomatable = true, othersAutomatable = true;
    auto engineFound = false, engineAutomatable = true;
    for (auto* parameter : processor->getParameters())
    {
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter);
        if (withId != nullptr && withId->getParameterID() == "inputSource")
        {
            inputSourceFound = true;
            inputSourceAutomatable = parameter->isAutomatable();
        }
        else if (withId != nullptr && withId->getParameterID() == "psolaEnabled")
        {
            engineFound = true;
            engineAutomatable = parameter->isAutomatable();
        }
        else
        {
            othersAutomatable &= parameter->isAutomatable();
        }
    }
    check (inputSourceFound && ! inputSourceAutomatable && engineFound && ! engineAutomatable && othersAutomatable,
           "parameters: inputSource and the ignored psolaEnabled are not automatable, every other parameter still is");
}
}

// A rate outside 8 kHz to 768 kHz (or NaN) leaves the processor released and silent.
// A later prepare with a valid rate brings the sound back.
void invalidSampleRate()
{
    const double badRates[] = { 0.0, std::numeric_limits<double>::quiet_NaN(), 4000.0, 1.0e6 };
    for (const auto rate : badRates)
    {
        auto processor = makeProcessor (64);
        processor->prepareToPlay (rate, 64);
        juce::AudioBuffer<float> audio (2, 64);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        float peak = 0.0f;
        for (int block = 0; block < 40; ++block)
        {
            fillSine (audio, block * 64);
            processor->processBlock (audio, midi);
            midi.clear();
            peak = std::max (peak, audio.getMagnitude (0, 64));
        }
        const auto label = "sample rate " + juce::String (rate) + " leaves the processor silent";
        check (peak == 0.0f, label.toRawUTF8());

        processor->prepareToPlay (44100.0, 64);
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        peak = 0.0f;
        for (int block = 0; block < 40; ++block)
        {
            fillSine (audio, block * 64);
            processor->processBlock (audio, midi);
            midi.clear();
            peak = std::max (peak, audio.getMagnitude (0, 64));
        }
        const auto recoverLabel = "a valid prepare after sample rate " + juce::String (rate) + " makes sound again";
        check (peak > 0.0f, recoverLabel.toRawUTF8());
    }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    if (argc > 1 && juce::String (argv[1]) == "--ui-preview")
    {
        // Test executable only: inspect the actual Release editor without
        // initialising audio/MIDI devices or reading the user's settings.
        auto processor = std::make_unique<VoxChordAudioProcessor>();
        juce::DialogWindow::LaunchOptions options;
        options.dialogTitle = "Stolon Release UI Check";
        options.useNativeTitleBar = true;
        options.content.setOwned (processor->createEditor());
        std::unique_ptr<juce::DialogWindow> window (options.create());
        window->setVisible (true);
        juce::Timer::callAfterDelay (20000, [] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
        juce::MessageManager::getInstance()->runDispatchLoop();
        return 0;
    }
    variableBlocks (false);
    variableBlocks (true);
    oversizedDryBlock();
    zeroBlockSizeHint();
    midiTiming();
    zeroLengthDoesNotAdvance();
    midiLifecycle();
    resetClearsAudioHistory();
    invalidAudioAndState();
    invalidSampleRate();
    formatMatrix();
    inputRouting();
    midiAllocation();
    yinKernels();
    detectorRobustness();
    trackerChecks();
    leadTuneChecks();
    harmonicEvidenceChecks();
    psolaMarkChecks();
    psolaLongSilenceOnset();
    pitchRatioRange();
    std::printf ("Failures: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
