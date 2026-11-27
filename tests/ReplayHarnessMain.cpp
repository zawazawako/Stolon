// Replay harness (directions/2026-11-27-distortion-replay-harness.md).
//
// Runs a real or synthetic voice, mixed with interference, through the plugin's
// VST3 code path and writes the output, the input actually fed, a per-block
// trace and instability metrics, so a reported live-show distortion can be
// reproduced and listened to offline.
//
// The report: harmony-only, pitchless, noise-like distortion that came and went
// whatever the input gain, with drums, guitar and synth bass on stage. Changing
// the gain does not change the voice-to-background ratio, so the experiments are
// organised around that ratio (SNR) and around what happens between phrases,
// when only the background reaches the microphone.
//
// A console AudioProcessor reports wrapperType_Undefined, so
// usesInputSourceSelection() is false and channel 0 is read, exactly as in a
// VST3 host. The same mono signal is put on both channels, as Ableton Live does
// for a mono track input.
//
// Tooling only: no plugin, DSP or parameter behaviour is changed by this file.

#include "../Source/PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace
{
constexpr double syntheticSampleRate = 44100.0; // the live rig's setting
constexpr double trailingSilenceSeconds = 0.5;
constexpr double levelWindowSeconds = 0.050;
constexpr double activeRangeDb = 30.0;
constexpr int detectorHopSize = 512;          // SPEC "Pitch Detector"
constexpr float gateOnConfidence = 0.75f;     // SimpleChoirEngine.cpp, D4 gate
constexpr float gateOffConfidence = 0.55f;
constexpr float runawayLimit = 8.0f;
constexpr int exitFailure = 1;
constexpr int exitUsage = 2;

enum class InterfererType { none, white, pink, brown, tone, band, bg };

const char* interfererName (InterfererType type)
{
    switch (type)
    {
        case InterfererType::none:  return "none";
        case InterfererType::white: return "white";
        case InterfererType::pink:  return "pink";
        case InterfererType::brown: return "brown";
        case InterfererType::tone:  return "tone";
        case InterfererType::band:  return "band";
        case InterfererType::bg:    return "bg";
    }
    return "none";
}

struct Options
{
    juce::String voicePath; // empty = synthetic voice
    double startSeconds = 0.0;
    double lengthSeconds = -1.0; // < 0 = to the end of the file
    juce::String midiPath;       // empty = --chord
    double midiOffsetMs = 0.0;
    std::vector<int> chord { 62, 67, 71 };
    int blockSize = 128;
    juce::String outDir;

    int voices = 4;
    bool highQuality = true;
    float dryWet = 0.5f;
    int characterType = 0; // 0 Warm, 1 Bright, 2 Vowel, 3 Digital
    float character = 0.0f;
    float spread = 0.55f;
    float glide = 0.15f;
    float inputGainDb = 0.0f;
    float outputDb = -3.0f;
    bool leadTune = false;

    InterfererType interferer = InterfererType::none;
    float snrDb = 20.0f;
    std::vector<double> toneHz { 233.08, 349.23 };
    juce::String bgPath;
    std::optional<float> bleedDb;
    float bleedMs = 15.0f;

    bool matrix = false;
};

const char* const characterNames[] = { "warm", "bright", "vowel", "digital" };

void printUsage()
{
    std::printf (
        "usage: VoxChordReplay [options]\n"
        "\n"
        "input\n"
        "  --voice <wav>              voice recording (mono; ch0 of a multichannel file). Default: synthetic voice\n"
        "  --start <s> --length <s>   cut the voice recording\n"
        "  --midi <mid>               MIDI file (note on/off and controllers of all tracks). Default: --chord\n"
        "  --midi-offset-ms <ms>      delay the MIDI against the voice (negative = earlier)\n"
        "  --chord <n,n,...>          chord held from 0.10 s when there is no --midi (default 62,67,71)\n"
        "  --block <16-2048>          host block size (default 128)\n"
        "  --out <dir>                output folder (default build/replay/<voice name or synthetic>)\n"
        "\n"
        "plugin parameters (defaults are the plugin defaults)\n"
        "  --voices <1-8> --hq <0|1> --dry-wet <0-1> --character-type <warm|bright|vowel|digital>\n"
        "  --character <0-1> --spread <0-1> --glide <0-1> --input-gain-db <-24..24> --output-db <-24..6>\n"
        "  --lead-tune <0|1>\n"
        "\n"
        "interference\n"
        "  --interferer <none|white|pink|brown|tone|band|bg>   (default none)\n"
        "  --snr-db <dB>              voice active RMS over interferer RMS (default 20)\n"
        "  --tone-hz <f,f,...>        fundamentals for 'tone' (default 233.08,349.23)\n"
        "  --bg <wav>                 background recording for 'bg' (same sample rate as the voice)\n"
        "  --bleed-db <dB>            feed Stolon's own output back into its input (<= -3 dB)\n"
        "  --bleed-ms <ms>            feedback delay, at least one block (default 15)\n"
        "\n"
        "  --matrix                   run the standard set of conditions instead of a single run\n");
}

bool parseNumber (const juce::String& text, double& value)
{
    const auto utf8 = text.trim().toStdString();
    if (utf8.empty())
        return false;

    char* end = nullptr;
    const auto parsed = std::strtod (utf8.c_str(), &end);
    if (end == nullptr || *end != '\0' || ! std::isfinite (parsed))
        return false;

    value = parsed;
    return true;
}

bool parseRanged (const juce::String& text, double low, double high, double& value)
{
    return parseNumber (text, value) && value >= low && value <= high;
}

bool parseList (const juce::String& text, std::vector<double>& values)
{
    values.clear();
    for (const auto& token : juce::StringArray::fromTokens (text, ",", ""))
    {
        double value = 0.0;
        if (! parseNumber (token, value))
            return false;
        values.push_back (value);
    }
    return ! values.empty();
}

enum class ParseResult { ok, help, error };

ParseResult parseArguments (int argc, char* argv[], Options& options, juce::String& error)
{
    for (auto i = 1; i < argc; ++i)
    {
        const juce::String key (argv[i]);

        if (key == "--help" || key == "-h")
            return ParseResult::help;

        if (key == "--matrix")
        {
            options.matrix = true;
            continue;
        }

        if (! key.startsWith ("--"))
        {
            error = "unexpected argument: " + key;
            return ParseResult::error;
        }

        if (i + 1 >= argc)
        {
            error = "missing value for " + key;
            return ParseResult::error;
        }

        const juce::String value (argv[++i]);
        double number = 0.0;
        auto bad = [&error, &key, &value]
        {
            error = "invalid value for " + key + ": " + value;
            return ParseResult::error;
        };

        if (key == "--voice")                 options.voicePath = value;
        else if (key == "--start")            { if (! parseRanged (value, 0.0, 1.0e6, number)) return bad(); options.startSeconds = number; }
        else if (key == "--length")           { if (! parseRanged (value, 1.0e-3, 1.0e6, number)) return bad(); options.lengthSeconds = number; }
        else if (key == "--midi")             options.midiPath = value;
        else if (key == "--midi-offset-ms")   { if (! parseRanged (value, -1.0e6, 1.0e6, number)) return bad(); options.midiOffsetMs = number; }
        else if (key == "--chord")
        {
            std::vector<double> notes;
            if (! parseList (value, notes))
                return bad();
            options.chord.clear();
            for (const auto note : notes)
            {
                if (note < 0.0 || note > 127.0 || note != std::floor (note))
                    return bad();
                options.chord.push_back (static_cast<int> (note));
            }
        }
        else if (key == "--block")            { if (! parseRanged (value, 16.0, 2048.0, number) || number != std::floor (number)) return bad(); options.blockSize = static_cast<int> (number); }
        else if (key == "--out")              options.outDir = value;
        else if (key == "--voices")           { if (! parseRanged (value, 1.0, 8.0, number) || number != std::floor (number)) return bad(); options.voices = static_cast<int> (number); }
        else if (key == "--hq")               { if (value != "0" && value != "1") return bad(); options.highQuality = value == "1"; }
        else if (key == "--dry-wet")          { if (! parseRanged (value, 0.0, 1.0, number)) return bad(); options.dryWet = static_cast<float> (number); }
        else if (key == "--character-type")
        {
            auto found = -1;
            for (auto index = 0; index < 4; ++index)
                if (value.equalsIgnoreCase (characterNames[index]))
                    found = index;
            if (found < 0)
                return bad();
            options.characterType = found;
        }
        else if (key == "--character")        { if (! parseRanged (value, 0.0, 1.0, number)) return bad(); options.character = static_cast<float> (number); }
        else if (key == "--spread")           { if (! parseRanged (value, 0.0, 1.0, number)) return bad(); options.spread = static_cast<float> (number); }
        else if (key == "--glide")            { if (! parseRanged (value, 0.0, 1.0, number)) return bad(); options.glide = static_cast<float> (number); }
        else if (key == "--input-gain-db")    { if (! parseRanged (value, -24.0, 24.0, number)) return bad(); options.inputGainDb = static_cast<float> (number); }
        else if (key == "--output-db")        { if (! parseRanged (value, -24.0, 6.0, number)) return bad(); options.outputDb = static_cast<float> (number); }
        else if (key == "--lead-tune")        { if (value != "0" && value != "1") return bad(); options.leadTune = value == "1"; }
        else if (key == "--interferer")
        {
            const InterfererType types[] = { InterfererType::none, InterfererType::white, InterfererType::pink,
                                             InterfererType::brown, InterfererType::tone, InterfererType::band,
                                             InterfererType::bg };
            auto found = false;
            for (const auto type : types)
            {
                if (value == interfererName (type))
                {
                    options.interferer = type;
                    found = true;
                }
            }
            if (! found)
                return bad();
        }
        else if (key == "--snr-db")           { if (! parseRanged (value, -40.0, 80.0, number)) return bad(); options.snrDb = static_cast<float> (number); }
        else if (key == "--tone-hz")
        {
            std::vector<double> frequencies;
            if (! parseList (value, frequencies))
                return bad();
            for (const auto frequency : frequencies)
                if (frequency <= 0.0 || frequency >= 20000.0)
                    return bad();
            options.toneHz = frequencies;
        }
        else if (key == "--bg")               options.bgPath = value;
        else if (key == "--bleed-db")         { if (! parseRanged (value, -120.0, -3.0, number)) return bad(); options.bleedDb = static_cast<float> (number); }
        else if (key == "--bleed-ms")         { if (! parseRanged (value, 0.001, 1000.0, number)) return bad(); options.bleedMs = static_cast<float> (number); }
        else
        {
            error = "unknown option: " + key;
            return ParseResult::error;
        }
    }

    return ParseResult::ok;
}

juce::File resolvePath (const juce::String& path)
{
    return juce::File::getCurrentWorkingDirectory().getChildFile (path);
}

// ---------------------------------------------------------------------------
// Signals
// ---------------------------------------------------------------------------
struct Signal
{
    std::vector<float> samples;
    double sampleRate = 0.0;
    int fileChannels = 1;
};

bool loadWav (const juce::File& file, bool averageChannels, double startSeconds, double lengthSeconds,
              Signal& signal, juce::String& error)
{
    if (! file.existsAsFile())
    {
        error = "file not found: " + file.getFullPathName();
        return false;
    }

    auto stream = file.createInputStream();
    if (stream == nullptr)
    {
        error = "cannot open: " + file.getFullPathName();
        return false;
    }

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (stream.release(), true));
    if (reader == nullptr)
    {
        error = "not a readable WAV file: " + file.getFullPathName();
        return false;
    }

    const auto sampleRate = reader->sampleRate;
    const auto total = static_cast<juce::int64> (reader->lengthInSamples);
    const auto first = static_cast<juce::int64> (std::llround (startSeconds * sampleRate));

    if (sampleRate <= 0.0 || first >= total)
    {
        error = "nothing to read (check --start) in: " + file.getFullPathName();
        return false;
    }

    auto count = total - first;
    if (lengthSeconds > 0.0)
        count = std::min (count, static_cast<juce::int64> (std::llround (lengthSeconds * sampleRate)));

    if (count <= 0 || count > std::numeric_limits<int>::max() / 2)
    {
        error = "unsupported length in: " + file.getFullPathName();
        return false;
    }

    const auto channels = static_cast<int> (reader->numChannels);
    juce::AudioBuffer<float> buffer (channels, static_cast<int> (count));
    if (! reader->read (&buffer, 0, static_cast<int> (count), first, true, true))
    {
        error = "read failed: " + file.getFullPathName();
        return false;
    }

    signal.samples.assign (static_cast<size_t> (count), 0.0f);
    signal.sampleRate = sampleRate;
    signal.fileChannels = channels;

    for (auto i = 0; i < static_cast<int> (count); ++i)
    {
        if (averageChannels)
        {
            auto sum = 0.0f;
            for (auto channel = 0; channel < channels; ++channel)
                sum += buffer.getSample (channel, i);
            signal.samples[static_cast<size_t> (i)] = sum / static_cast<float> (channels);
        }
        else
        {
            signal.samples[static_cast<size_t> (i)] = buffer.getSample (0, i);
        }
    }

    return true;
}

// Seven sung notes with a one-second rest after the fourth, so there is a
// stretch where only the background reaches the "microphone".
Signal makeSyntheticVoice()
{
    const auto sampleRate = syntheticSampleRate;
    const auto twoPi = juce::MathConstants<double>::twoPi;
    const int notes[] = { 55, 57, 59, 62, 59, 57, 55 };

    Signal signal;
    signal.sampleRate = sampleRate;
    auto& s = signal.samples;

    auto appendSilence = [&s, sampleRate] (double seconds)
    {
        s.resize (s.size() + static_cast<size_t> (std::llround (seconds * sampleRate)), 0.0f);
    };

    appendSilence (0.20);

    const auto noteSamples = static_cast<int> (std::lround (0.60 * sampleRate));
    const auto fadeSamples = static_cast<int> (std::lround (0.010 * sampleRate));
    auto phase = 0.0;
    auto vibratoPhase = 0.0;

    for (auto index = 0; index < 7; ++index)
    {
        const auto baseHz = 440.0 * std::pow (2.0, (notes[index] - 69) / 12.0);

        for (auto n = 0; n < noteSamples; ++n)
        {
            // Same source as FieldDiagnosticsMain.cpp's VoiceSource.
            const auto vibrato = std::sin (vibratoPhase) * 0.012;
            phase += twoPi * baseHz * (1.0 + vibrato) / sampleRate;
            vibratoPhase += twoPi * 5.0 / sampleRate;

            auto value = 0.0;
            for (auto harmonic = 1; harmonic <= 8; ++harmonic)
                value += std::sin (phase * harmonic) / harmonic;

            auto envelope = 1.0;
            if (n < fadeSamples)
                envelope = n / static_cast<double> (fadeSamples);
            else if (n >= noteSamples - fadeSamples)
                envelope = (noteSamples - 1 - n) / static_cast<double> (fadeSamples);

            s.push_back (static_cast<float> (value * 0.18 * envelope));
        }

        appendSilence (index == 3 ? 1.00 : 0.15);
    }

    return signal;
}

struct ActiveLevel
{
    double rms = 0.0;
    double maxWindowDb = -200.0;
};

double meanSquareDb (double sumOfSquares, size_t count)
{
    const auto meanSquare = count > 0 ? sumOfSquares / static_cast<double> (count) : 0.0;
    return meanSquare > 1.0e-20 ? 10.0 * std::log10 (meanSquare) : -200.0;
}

// RMS over the 50 ms windows that lie within 30 dB of the loudest window.
ActiveLevel measureActiveLevel (const std::vector<float>& samples, double sampleRate)
{
    const auto window = static_cast<size_t> (std::max (1L, std::lround (levelWindowSeconds * sampleRate)));
    std::vector<std::pair<double, std::pair<double, size_t>>> windows; // dB, (sum of squares, count)

    for (size_t start = 0; start < samples.size(); start += window)
    {
        const auto end = std::min (samples.size(), start + window);
        auto sum = 0.0;
        for (auto i = start; i < end; ++i)
            sum += static_cast<double> (samples[i]) * samples[i];
        windows.push_back ({ meanSquareDb (sum, end - start), { sum, end - start } });
    }

    ActiveLevel level;
    for (const auto& w : windows)
        level.maxWindowDb = std::max (level.maxWindowDb, w.first);

    auto sum = 0.0;
    size_t count = 0;
    for (const auto& w : windows)
    {
        if (w.first >= level.maxWindowDb - activeRangeDb)
        {
            sum += w.second.first;
            count += w.second.second;
        }
    }

    level.rms = count > 0 ? std::sqrt (sum / static_cast<double> (count)) : 0.0;
    return level;
}

double wholeRms (const std::vector<float>& samples)
{
    auto sum = 0.0;
    for (const auto s : samples)
        sum += static_cast<double> (s) * s;
    return samples.empty() ? 0.0 : std::sqrt (sum / static_cast<double> (samples.size()));
}

// Drums, guitar and synth bass, as on the reported stage. Not meant to sound
// real: it carries what can mislead the detector (pitched low harmonics, a
// pitched guitar, transients, broadband cymbal noise).
std::vector<float> makeBand (size_t length, double sampleRate)
{
    std::mt19937 rng (12345);
    std::normal_distribution<float> noise (0.0f, 1.0f);

    const auto twoPi = juce::MathConstants<double>::twoPi;
    const auto kickPeriod = static_cast<juce::int64> (std::llround (1.0 * sampleRate)); // beats 1 and 3
    const auto snareOffset = static_cast<juce::int64> (std::llround (0.5 * sampleRate)); // beats 2 and 4
    const auto eighth = static_cast<juce::int64> (std::llround (0.25 * sampleRate));
    const auto bar = static_cast<juce::int64> (std::llround (2.0 * sampleRate));
    const double bassHz[] = { 41.20, 49.00, 55.00, 65.41 }; // E1 G1 A1 C2, one per bar
    const double guitarRatios[] = { 4.0, 6.0, 8.0 };        // root two octaves up, fifth, octave
    const auto lowpassA = std::exp (-twoPi * 800.0 / sampleRate);
    const auto nyquist = sampleRate * 0.5;

    auto kickPhase = 0.0;
    auto bassPhase = 0.0;
    auto bassState = 0.0;
    auto previousHatNoise = 0.0f;
    double guitarPhase[3][8] = {};

    std::vector<float> out (length, 0.0f);

    for (juce::int64 i = 0; i < static_cast<juce::int64> (length); ++i)
    {
        const auto snareNoise = noise (rng);
        const auto hatNoise = noise (rng);

        const auto kickPosition = i % kickPeriod;
        if (kickPosition == 0)
            kickPhase = 0.0;
        const auto tk = static_cast<double> (kickPosition) / sampleRate;
        kickPhase += twoPi * (50.0 + 70.0 * std::exp (-tk / 0.015)) / sampleRate;
        const auto kick = std::sin (kickPhase) * std::exp (-tk / 0.12);

        auto snare = 0.0;
        if (i >= snareOffset)
        {
            const auto ts = static_cast<double> ((i - snareOffset) % kickPeriod) / sampleRate;
            snare = snareNoise * std::exp (-ts / 0.06) * 0.5
                  + std::sin (twoPi * 180.0 * ts) * std::exp (-ts / 0.08) * 0.4;
        }

        const auto t8 = static_cast<double> (i % eighth) / sampleRate;
        const auto hat = static_cast<double> (hatNoise - previousHatNoise) * std::exp (-t8 / 0.02);
        previousHatNoise = hatNoise;

        const auto rootHz = bassHz[(i / bar) % 4];
        bassPhase += rootHz / sampleRate;
        bassPhase -= std::floor (bassPhase);
        bassState = (1.0 - lowpassA) * (2.0 * bassPhase - 1.0) + lowpassA * bassState;
        const auto bass = bassState * std::exp (-t8 / 0.15);

        auto guitar = 0.0;
        for (auto note = 0; note < 3; ++note)
        {
            for (auto harmonic = 1; harmonic <= 8; ++harmonic)
            {
                const auto frequency = rootHz * guitarRatios[note] * harmonic;
                if (frequency >= nyquist)
                    continue;
                auto& phase = guitarPhase[note][harmonic - 1];
                phase += twoPi * frequency / sampleRate;
                if (phase > twoPi)
                    phase -= twoPi;
                guitar += std::sin (phase) / harmonic;
            }
        }
        const auto tb = static_cast<double> (i % bar) / sampleRate;
        guitar *= std::exp (-tb / 1.0);

        out[static_cast<size_t> (i)] = static_cast<float> (kick * 1.0 + snare * 1.0 + hat * 0.25
                                                           + bass * 0.6 + guitar * 0.3);
    }

    return out;
}

// Returns the interferer at its raw level; the caller scales it to the SNR.
std::vector<float> makeInterferer (InterfererType type, size_t length, double sampleRate,
                                   const Options& options, const Signal* background)
{
    std::vector<float> out (length, 0.0f);
    std::mt19937 rng (12345);
    std::normal_distribution<float> noise (0.0f, 1.0f);

    switch (type)
    {
        case InterfererType::none:
            break;

        case InterfererType::white:
            for (auto& s : out)
                s = noise (rng);
            break;

        case InterfererType::pink:
        {
            // Paul Kellet's refined pink filter.
            double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
            for (auto& s : out)
            {
                const double w = noise (rng);
                b0 = 0.99886 * b0 + w * 0.0555179;
                b1 = 0.99332 * b1 + w * 0.0750759;
                b2 = 0.96900 * b2 + w * 0.1538520;
                b3 = 0.86650 * b3 + w * 0.3104856;
                b4 = 0.55000 * b4 + w * 0.5329522;
                b5 = -0.7616 * b5 - w * 0.0168980;
                s = static_cast<float> (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362);
                b6 = w * 0.115926;
            }
            break;
        }

        case InterfererType::brown:
        {
            auto y = 0.0;
            for (auto& s : out)
            {
                y = 0.995 * y + 0.1 * noise (rng);
                s = static_cast<float> (y);
            }
            break;
        }

        case InterfererType::tone:
        {
            const auto twoPi = juce::MathConstants<double>::twoPi;
            for (const auto fundamental : options.toneHz)
            {
                for (auto harmonic = 1; harmonic <= 8; ++harmonic)
                {
                    const auto frequency = fundamental * harmonic;
                    if (frequency >= sampleRate * 0.5)
                        continue;
                    for (size_t i = 0; i < length; ++i)
                        out[i] += static_cast<float> (std::sin (twoPi * frequency * static_cast<double> (i) / sampleRate) / harmonic);
                }
            }
            break;
        }

        case InterfererType::band:
            out = makeBand (length, sampleRate);
            break;

        case InterfererType::bg:
            if (background != nullptr && ! background->samples.empty())
                for (size_t i = 0; i < length; ++i)
                    out[i] = background->samples[i % background->samples.size()];
            break;
    }

    return out;
}

void scaleTo (std::vector<float>& samples, double currentRms, double targetRms)
{
    if (currentRms <= 1.0e-12)
        return;

    const auto gain = static_cast<float> (targetRms / currentRms);
    for (auto& s : samples)
        s *= gain;
}

// ---------------------------------------------------------------------------
// MIDI
// ---------------------------------------------------------------------------
struct TimedMidi
{
    juce::int64 position = 0;
    juce::MidiMessage message;
};

bool buildMidi (const Options& options, double sampleRate, juce::int64 length,
                std::vector<TimedMidi>& events, juce::String& description, juce::String& error)
{
    events.clear();

    if (options.midiPath.isEmpty())
    {
        const auto position = static_cast<juce::int64> (std::llround (0.10 * sampleRate));
        juce::String notes;
        for (const auto note : options.chord)
        {
            events.push_back ({ position, juce::MidiMessage::noteOn (1, note, 0.8f) });
            notes << (notes.isEmpty() ? "" : ",") << note;
        }
        description = "chord " + notes + " held from 0.10 s";
        return true;
    }

    const auto file = resolvePath (options.midiPath);
    juce::FileInputStream stream (file);
    if (! stream.openedOk())
    {
        error = "cannot open MIDI file: " + file.getFullPathName();
        return false;
    }

    juce::MidiFile midiFile;
    if (! midiFile.readFrom (stream))
    {
        error = "not a readable MIDI file: " + file.getFullPathName();
        return false;
    }
    midiFile.convertTimestampTicksToSeconds();

    std::vector<std::pair<double, juce::MidiMessage>> timed;
    for (auto track = 0; track < midiFile.getNumTracks(); ++track)
    {
        const auto* sequence = midiFile.getTrack (track);
        for (auto index = 0; index < sequence->getNumEvents(); ++index)
        {
            const auto& message = sequence->getEventPointer (index)->message;
            if (message.isNoteOnOrOff() || message.isController())
                timed.emplace_back (message.getTimeStamp(), message);
        }
    }

    std::stable_sort (timed.begin(), timed.end(),
                      [] (const auto& a, const auto& b) { return a.first < b.first; });

    // Notes still held at the cut point are re-struck at its start.
    std::map<int, juce::uint8> heldBeforeStart;
    std::vector<TimedMidi> inside;

    for (const auto& [seconds, message] : timed)
    {
        const auto position = static_cast<juce::int64> (
            std::llround ((seconds + options.midiOffsetMs / 1000.0 - options.startSeconds) * sampleRate));

        if (position < 0)
        {
            if (message.isNoteOnOrOff())
            {
                const auto key = (message.getChannel() - 1) * 128 + message.getNoteNumber();
                if (message.isNoteOn())
                    heldBeforeStart[key] = message.getVelocity();
                else
                    heldBeforeStart.erase (key);
            }
            continue;
        }

        if (position >= length)
            continue;

        inside.push_back ({ position, message });
    }

    for (const auto& [key, velocity] : heldBeforeStart)
        events.push_back ({ 0, juce::MidiMessage::noteOn (key / 128 + 1, key % 128, velocity) });

    events.insert (events.end(), inside.begin(), inside.end());

    description = "file " + file.getFileName() + " (" + juce::String (static_cast<int> (events.size()))
                + " events used, offset " + juce::String (options.midiOffsetMs, 1) + " ms)";
    return true;
}

// ---------------------------------------------------------------------------
// One run through the processor
// ---------------------------------------------------------------------------
struct RunConfig
{
    std::string name;
    InterfererType interferer = InterfererType::none;
    float snrDb = 20.0f;
    std::optional<float> bleedDb;
    float bleedMs = 15.0f;
};

std::string formatNumber (float value)
{
    if (value == std::floor (value))
        return std::to_string (static_cast<int> (value));
    char text[32];
    std::snprintf (text, sizeof (text), "%.1f", static_cast<double> (value));
    return text;
}

std::string makeRunName (const RunConfig& config)
{
    std::string name;
    if (config.interferer != InterfererType::none)
        name = std::string (interfererName (config.interferer)) + "_snr" + formatNumber (config.snrDb);

    if (config.bleedDb.has_value())
    {
        if (! name.empty())
            name += "+";
        name += "bleed_m" + formatNumber (std::abs (*config.bleedDb)) + "db_" + formatNumber (config.bleedMs) + "ms";
    }

    return name.empty() ? "clean" : name;
}

struct BlockRecord
{
    double timeSeconds = 0.0;
    float inRmsDb = -200.0f;
    bool voiceActive = false;
    voxchord::PitchState state;
    bool gate = false;
    float outPeak = 0.0f;
};

struct RunOutput
{
    std::vector<BlockRecord> blocks;
    std::vector<float> input;
    std::vector<float> outLeft;
    std::vector<float> outRight;
    int runawaySamples = 0;
};

void setParameter (VoxChordAudioProcessor& processor, const char* id, float value)
{
    auto* parameter = processor.getValueTreeState().getParameter (id);
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

std::unique_ptr<VoxChordAudioProcessor> makeProcessor (const Options& options, double sampleRate)
{
    using namespace voxchord;
    auto processor = std::make_unique<VoxChordAudioProcessor>();
    setParameter (*processor, ParameterIDs::voiceCount, static_cast<float> (options.voices));
    setParameter (*processor, ParameterIDs::psolaEnabled, options.highQuality ? 1.0f : 0.0f);
    setParameter (*processor, ParameterIDs::dryWet, options.dryWet);
    setParameter (*processor, ParameterIDs::characterMode, static_cast<float> (options.characterType));
    setParameter (*processor, ParameterIDs::character, options.character);
    setParameter (*processor, ParameterIDs::spread, options.spread);
    setParameter (*processor, ParameterIDs::glide, options.glide);
    setParameter (*processor, ParameterIDs::inputGainDb, options.inputGainDb);
    setParameter (*processor, ParameterIDs::outputLevel, options.outputDb);
    setParameter (*processor, ParameterIDs::leadTuneEnabled, options.leadTune ? 1.0f : 0.0f);
    processor->prepareToPlay (sampleRate, options.blockSize);
    return processor;
}

RunOutput runOnce (const Options& options, const RunConfig& config, const std::vector<float>& voice,
                   const std::vector<float>& interferer, const std::vector<bool>& blockActive,
                   const std::vector<TimedMidi>& midi, double sampleRate)
{
    const auto block = options.blockSize;
    const auto length = voice.size();
    auto processor = makeProcessor (options, sampleRate);

    RunOutput run;
    run.input.assign (length, 0.0f);
    run.outLeft.assign (length, 0.0f);
    run.outRight.assign (length, 0.0f);
    run.blocks.reserve (length / static_cast<size_t> (block));

    const auto bleedGain = config.bleedDb.has_value() ? std::pow (10.0f, *config.bleedDb / 20.0f) : 0.0f;
    const auto bleedDelay = static_cast<size_t> (std::llround (config.bleedMs * sampleRate / 1000.0));

    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midiBuffer;
    size_t nextMidi = 0;
    auto gate = false;

    for (size_t start = 0, blockIndex = 0; start < length; start += static_cast<size_t> (block), ++blockIndex)
    {
        auto sumIn = 0.0;

        for (auto i = 0; i < block; ++i)
        {
            const auto n = start + static_cast<size_t> (i);
            auto x = voice[n] + interferer[n];

            // Feedback of Stolon's own output. The delay is at least one block,
            // so n - delay always lies in an already processed block.
            if (config.bleedDb.has_value() && n >= bleedDelay)
            {
                const auto fed = 0.5f * (run.outLeft[n - bleedDelay] + run.outRight[n - bleedDelay]);
                x += bleedGain * fed;

                if (std::abs (x) > runawayLimit)
                {
                    x = juce::jlimit (-runawayLimit, runawayLimit, x);
                    ++run.runawaySamples;
                }
            }

            run.input[n] = x;
            sumIn += static_cast<double> (x) * x;
            buffer.setSample (0, i, x);
            buffer.setSample (1, i, x);
        }

        midiBuffer.clear();
        const auto blockEnd = static_cast<juce::int64> (start) + block;
        while (nextMidi < midi.size() && midi[nextMidi].position < blockEnd)
        {
            midiBuffer.addEvent (midi[nextMidi].message,
                                 static_cast<int> (midi[nextMidi].position - static_cast<juce::int64> (start)));
            ++nextMidi;
        }

        processor->processBlock (buffer, midiBuffer);

        auto outPeak = 0.0f;
        for (auto i = 0; i < block; ++i)
        {
            const auto n = start + static_cast<size_t> (i);
            run.outLeft[n] = buffer.getSample (0, i);
            run.outRight[n] = buffer.getSample (1, i);
            outPeak = std::max ({ outPeak, std::abs (run.outLeft[n]), std::abs (run.outRight[n]) });
        }

        // Approximation of the engine's D4 voiced gate (SimpleChoirEngine.cpp,
        // "D4 voiced/unvoiced hysteresis"). The engine evaluates it on every
        // render call; here it is re-derived from the pitch state once the
        // block has been processed. The plugin does not expose the real gate.
        BlockRecord record;
        record.state = processor->getPitchState();
        if (! gate && record.state.voiced && record.state.confidence > gateOnConfidence)
            gate = true;
        else if (gate && (! record.state.voiced || record.state.confidence < gateOffConfidence))
            gate = false;

        record.timeSeconds = static_cast<double> (start) / sampleRate;
        record.inRmsDb = static_cast<float> (meanSquareDb (sumIn, static_cast<size_t> (block)));
        record.voiceActive = blockActive[blockIndex];
        record.gate = gate;
        record.outPeak = outPeak;
        run.blocks.push_back (record);
    }

    return run;
}

// ---------------------------------------------------------------------------
// Metrics
// ---------------------------------------------------------------------------
struct Metrics
{
    double voicedPct = 0.0;
    double gateTogglesPerSec = 0.0;
    double rawJumpsPerSec = 0.0;
    double octaveFlipsPerSec = 0.0;
    double drivenJumpsPerSec = 0.0;
    double hcChangesPerSec = 0.0;
    std::optional<double> devMedianCents;
    std::optional<double> devOver50Pct;
    std::optional<double> devOver900Pct;
    std::optional<double> gapVoicedPct;
    std::optional<double> gapGatePct;
    unsigned clampHits = 0;
    float inPeak = 0.0f;
    float outPeak = 0.0f;
    juce::int64 outClipSamples = 0;
    int runawaySamples = 0;
};

double cents (float a, float b)
{
    return 1200.0 * std::log2 (static_cast<double> (a) / static_cast<double> (b));
}

Metrics computeMetrics (const RunOutput& run, const RunOutput* clean, int blockSize, double sampleRate)
{
    Metrics m;
    const auto& blocks = run.blocks;

    auto activeCount = 0;
    auto voicedCount = 0;
    auto gapCount = 0;
    auto gapVoiced = 0;
    auto gapGate = 0;
    auto gateToggles = 0;
    auto rawJumps = 0;
    auto octaveFlips = 0;
    auto drivenJumps = 0;
    auto hcChanges = 0;

    for (size_t i = 0; i < blocks.size(); ++i)
    {
        const auto& b = blocks[i];

        if (! b.voiceActive)
        {
            ++gapCount;
            gapVoiced += b.state.voiced ? 1 : 0;
            gapGate += b.gate ? 1 : 0;
            continue;
        }

        ++activeCount;
        voicedCount += b.state.voiced ? 1 : 0;

        if (i == 0 || ! blocks[i - 1].voiceActive)
            continue;

        const auto& p = blocks[i - 1];
        gateToggles += b.gate != p.gate ? 1 : 0;
        hcChanges += b.state.harmonicCorrectionMode != p.state.harmonicCorrectionMode ? 1 : 0;

        if (b.state.voiced && p.state.voiced && b.state.correctedPitchHz > 0.0f && p.state.correctedPitchHz > 0.0f)
        {
            const auto jump = std::abs (cents (b.state.correctedPitchHz, p.state.correctedPitchHz));
            rawJumps += jump > 100.0 ? 1 : 0;
            octaveFlips += jump > 900.0 ? 1 : 0;
        }

        if (b.state.correctionInputPitchHz > 0.0f && p.state.correctionInputPitchHz > 0.0f)
            drivenJumps += std::abs (cents (b.state.correctionInputPitchHz, p.state.correctionInputPitchHz)) > 50.0 ? 1 : 0;
    }

    const auto activeSeconds = activeCount * blockSize / sampleRate;
    const auto perSecond = [activeSeconds] (int count) { return activeSeconds > 0.0 ? count / activeSeconds : 0.0; };

    m.voicedPct = activeCount > 0 ? 100.0 * voicedCount / activeCount : 0.0;
    m.gateTogglesPerSec = perSecond (gateToggles);
    m.rawJumpsPerSec = perSecond (rawJumps);
    m.octaveFlipsPerSec = perSecond (octaveFlips);
    m.drivenJumpsPerSec = perSecond (drivenJumps);
    m.hcChangesPerSec = perSecond (hcChanges);

    if (gapCount > 0)
    {
        m.gapVoicedPct = 100.0 * gapVoiced / gapCount;
        m.gapGatePct = 100.0 * gapGate / gapCount;
    }

    if (clean != nullptr && clean->blocks.size() == blocks.size())
    {
        std::vector<double> deviations;
        for (size_t i = 0; i < blocks.size(); ++i)
        {
            const auto& b = blocks[i].state;
            const auto& c = clean->blocks[i].state;
            if (blocks[i].voiceActive && b.voiced && c.voiced && b.correctedPitchHz > 0.0f && c.correctedPitchHz > 0.0f)
                deviations.push_back (std::abs (cents (b.correctedPitchHz, c.correctedPitchHz)));
        }

        if (! deviations.empty())
        {
            const auto over50 = std::count_if (deviations.begin(), deviations.end(), [] (double d) { return d > 50.0; });
            const auto over900 = std::count_if (deviations.begin(), deviations.end(), [] (double d) { return d > 900.0; });
            std::sort (deviations.begin(), deviations.end());
            m.devMedianCents = deviations[deviations.size() / 2];
            m.devOver50Pct = 100.0 * static_cast<double> (over50) / static_cast<double> (deviations.size());
            m.devOver900Pct = 100.0 * static_cast<double> (over900) / static_cast<double> (deviations.size());
        }
    }

    if (! blocks.empty())
        m.clampHits = blocks.back().state.ratioClampHitCount;

    for (const auto s : run.input)
        m.inPeak = std::max (m.inPeak, std::abs (s));

    for (size_t i = 0; i < run.outLeft.size(); ++i)
    {
        const auto left = std::abs (run.outLeft[i]);
        const auto right = std::abs (run.outRight[i]);
        m.outPeak = std::max ({ m.outPeak, left, right });
        m.outClipSamples += (left >= 0.999f ? 1 : 0) + (right >= 0.999f ? 1 : 0);
    }

    m.runawaySamples = run.runawaySamples;
    return m;
}

// ---------------------------------------------------------------------------
// Output
// ---------------------------------------------------------------------------
bool writeTextFile (const juce::File& file, const std::string& text)
{
    file.deleteFile();
    juce::FileOutputStream stream (file);
    if (stream.failedToOpen())
        return false;
    return stream.write (text.data(), text.size());
}

bool writeWav (const juce::File& file, const std::vector<const float*>& channels, int numSamples, double sampleRate)
{
    file.deleteFile();
    auto fileStream = std::make_unique<juce::FileOutputStream> (file);
    if (fileStream->failedToOpen())
        return false;

    std::unique_ptr<juce::OutputStream> stream (std::move (fileStream));
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor (stream,
                                       juce::AudioFormatWriterOptions{}
                                           .withSampleRate (sampleRate)
                                           .withNumChannels (static_cast<int> (channels.size()))
                                           .withBitsPerSample (32)
                                           .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr)
        return false;

    return writer->writeFromFloatArrays (channels.data(), static_cast<int> (channels.size()), numSamples);
}

std::string traceCsv (const RunOutput& run)
{
    std::string text = "block,time_s,in_rms_db,voice_active,input_rms_db,raw_hz,corrected_hz,driven_hz,"
                       "confidence,voiced,hc_mode,gate,ratio_raw,ratio_clamped,clamp_hits,out_peak\n";
    text.reserve (text.size() + run.blocks.size() * 120);

    char line[512];
    for (size_t i = 0; i < run.blocks.size(); ++i)
    {
        const auto& b = run.blocks[i];
        const auto& s = b.state;
        std::snprintf (line, sizeof (line),
                       "%zu,%.4f,%.2f,%d,%.2f,%.2f,%.2f,%.2f,%.4f,%d,%d,%d,%.4f,%.4f,%u,%.4f\n",
                       i, b.timeSeconds, static_cast<double> (b.inRmsDb), b.voiceActive ? 1 : 0,
                       static_cast<double> (s.inputRmsDb), static_cast<double> (s.rawPitchHz),
                       static_cast<double> (s.correctedPitchHz), static_cast<double> (s.correctionInputPitchHz),
                       static_cast<double> (s.confidence), s.voiced ? 1 : 0, s.harmonicCorrectionMode,
                       b.gate ? 1 : 0, static_cast<double> (s.representativePitchRatioRaw),
                       static_cast<double> (s.representativePitchRatioClamped),
                       static_cast<unsigned> (s.ratioClampHitCount), static_cast<double> (b.outPeak));
        text += line;
    }

    return text;
}

std::string optionalText (const std::optional<double>& value, const char* format)
{
    if (! value.has_value())
        return "-";
    char text[32];
    std::snprintf (text, sizeof (text), format, *value);
    return text;
}

const char* const summaryHeader =
    "run,voicedPct,gateTogglesPerSec,rawJumpsPerSec,octaveFlipsPerSec,drivenJumpsPerSec,hcChangesPerSec,"
    "devMedianCents,devOver50Pct,devOver900Pct,gapVoicedPct,gapGatePct,clampHits,inPeak,outPeak,"
    "outClipSamples,runawaySamples\n";

std::string summaryCsvRow (const std::string& name, const Metrics& m)
{
    auto csvOptional = [] (const std::optional<double>& value)
    {
        if (! value.has_value())
            return std::string();
        char text[32];
        std::snprintf (text, sizeof (text), "%.3f", *value);
        return std::string (text);
    };

    char head[256];
    std::snprintf (head, sizeof (head), "%s,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,",
                   name.c_str(), m.voicedPct, m.gateTogglesPerSec, m.rawJumpsPerSec,
                   m.octaveFlipsPerSec, m.drivenJumpsPerSec, m.hcChangesPerSec);

    char tail[160];
    std::snprintf (tail, sizeof (tail), ",%u,%.4f,%.4f,%lld,%d\n",
                   m.clampHits, static_cast<double> (m.inPeak), static_cast<double> (m.outPeak),
                   static_cast<long long> (m.outClipSamples), m.runawaySamples);

    return std::string (head) + csvOptional (m.devMedianCents) + "," + csvOptional (m.devOver50Pct) + ","
         + csvOptional (m.devOver900Pct) + "," + csvOptional (m.gapVoicedPct) + ","
         + csvOptional (m.gapGatePct) + tail;
}

void printSummaryHeader()
{
    std::printf ("\n%-28s %7s %7s %7s %7s %7s %7s %7s %7s %7s %7s %7s %6s %7s %7s %7s %7s\n",
                 "run", "voiced%", "gate/s", "rawJ/s", "oct/s", "drvJ/s", "hc/s", "devMed",
                 "dev>50%", "dev>900", "gapVc%", "gapGt%", "clamp", "inPeak", "outPeak", "outClip", "runaway");
}

void printSummaryRow (const std::string& name, const Metrics& m)
{
    std::printf ("%-28s %7.1f %7.2f %7.2f %7.2f %7.2f %7.2f %7s %7s %7s %7s %7s %6u %7.3f %7.3f %7lld %7d\n",
                 name.c_str(), m.voicedPct, m.gateTogglesPerSec, m.rawJumpsPerSec, m.octaveFlipsPerSec,
                 m.drivenJumpsPerSec, m.hcChangesPerSec,
                 optionalText (m.devMedianCents, "%.1f").c_str(), optionalText (m.devOver50Pct, "%.1f").c_str(),
                 optionalText (m.devOver900Pct, "%.1f").c_str(), optionalText (m.gapVoicedPct, "%.1f").c_str(),
                 optionalText (m.gapGatePct, "%.1f").c_str(), m.clampHits,
                 static_cast<double> (m.inPeak), static_cast<double> (m.outPeak),
                 static_cast<long long> (m.outClipSamples), m.runawaySamples);
}

std::vector<RunConfig> matrixConfigs (bool withBackground)
{
    std::vector<RunConfig> configs;
    auto add = [&configs] (InterfererType type, float snr, std::optional<float> bleedDb = {}, float bleedMs = 15.0f)
    {
        RunConfig config;
        config.interferer = type;
        config.snrDb = snr;
        config.bleedDb = bleedDb;
        config.bleedMs = bleedMs;
        config.name = makeRunName (config);
        configs.push_back (config);
    };

    add (InterfererType::none, 0.0f);

    for (const auto type : { InterfererType::white, InterfererType::pink, InterfererType::brown, InterfererType::tone })
        for (const auto snr : { 20.0f, 12.0f, 6.0f })
            add (type, snr);

    for (const auto snr : { 20.0f, 12.0f, 6.0f, 0.0f })
        add (InterfererType::band, snr);

    for (const auto gain : { -30.0f, -20.0f, -12.0f, -6.0f })
        add (InterfererType::none, 0.0f, gain, 15.0f);

    for (const auto delay : { 8.0f, 30.0f })
        add (InterfererType::none, 0.0f, -12.0f, delay);

    if (withBackground)
        for (const auto snr : { 20.0f, 12.0f, 6.0f })
            add (InterfererType::bg, snr);

    return configs;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;

    Options options;
    juce::String error;

    switch (parseArguments (argc, argv, options, error))
    {
        case ParseResult::help:
            printUsage();
            return 0;
        case ParseResult::error:
            std::fprintf (stderr, "error: %s\n\n", error.toRawUTF8());
            printUsage();
            return exitUsage;
        case ParseResult::ok:
            break;
    }

    auto usageError = [] (const juce::String& message)
    {
        std::fprintf (stderr, "error: %s\n", message.toRawUTF8());
        return exitUsage;
    };

    // Voice ------------------------------------------------------------------
    Signal voice;
    juce::String voiceDescription;
    juce::String voiceName = "synthetic";

    if (options.voicePath.isNotEmpty())
    {
        const auto file = resolvePath (options.voicePath);
        if (! loadWav (file, false, options.startSeconds, options.lengthSeconds, voice, error))
            return usageError (error);

        voiceName = file.getFileNameWithoutExtension();
        voiceDescription = file.getFullPathName() + " (ch0 of " + juce::String (voice.fileChannels) + ")";
        if (options.startSeconds > 0.0 || options.lengthSeconds > 0.0)
            voiceDescription << ", from " << juce::String (options.startSeconds, 2) << " s";

        if (voice.fileChannels > 1)
            std::printf ("warning: %s has %d channels; only ch0 is used\n",
                         file.getFileName().toRawUTF8(), voice.fileChannels);
    }
    else
    {
        voice = makeSyntheticVoice();
        voiceDescription = "synthetic (7 notes, 1.0 s rest after the 4th)";
    }

    const auto sampleRate = voice.sampleRate;
    const auto block = options.blockSize;

    voice.samples.resize (voice.samples.size() + static_cast<size_t> (std::llround (trailingSilenceSeconds * sampleRate)), 0.0f);
    const auto remainder = voice.samples.size() % static_cast<size_t> (block);
    if (remainder != 0)
        voice.samples.resize (voice.samples.size() + static_cast<size_t> (block) - remainder, 0.0f);

    const auto length = voice.samples.size();
    const auto level = measureActiveLevel (voice.samples, sampleRate);
    if (level.maxWindowDb <= -199.0)
        return usageError ("the voice is silent");

    // Per-block voice activity from the clean voice.
    std::vector<bool> blockActive;
    for (size_t start = 0; start < length; start += static_cast<size_t> (block))
    {
        auto sum = 0.0;
        for (size_t i = start; i < start + static_cast<size_t> (block); ++i)
            sum += static_cast<double> (voice.samples[i]) * voice.samples[i];
        blockActive.push_back (meanSquareDb (sum, static_cast<size_t> (block)) >= level.maxWindowDb - activeRangeDb);
    }

    // Background -------------------------------------------------------------
    std::optional<Signal> background;
    if (options.bgPath.isNotEmpty())
    {
        Signal loaded;
        const auto file = resolvePath (options.bgPath);
        if (! loadWav (file, true, 0.0, -1.0, loaded, error))
            return usageError (error);
        if (loaded.sampleRate != sampleRate)
            return usageError ("--bg sample rate " + juce::String (loaded.sampleRate) + " Hz differs from the voice ("
                               + juce::String (sampleRate) + " Hz); resampling is not supported");
        background = std::move (loaded);
    }

    // Runs -------------------------------------------------------------------
    std::vector<RunConfig> configs;
    if (options.matrix)
    {
        if (options.interferer != InterfererType::none || options.bleedDb.has_value())
            std::printf ("note: --interferer / --bleed-db are ignored with --matrix\n");
        configs = matrixConfigs (background.has_value());
    }
    else
    {
        RunConfig config;
        config.interferer = options.interferer;
        config.snrDb = options.snrDb;
        config.bleedDb = options.bleedDb;
        config.bleedMs = options.bleedMs;
        config.name = makeRunName (config);

        if (config.interferer == InterfererType::bg && ! background.has_value())
            return usageError ("--interferer bg needs --bg <wav>");

        if (config.bleedDb.has_value()
            && std::llround (config.bleedMs * sampleRate / 1000.0) < block)
            return usageError ("--bleed-ms " + juce::String (config.bleedMs) + " is shorter than one block ("
                               + juce::String (block) + " samples); feedback cannot arrive before the block that produced it");

        RunConfig clean;
        clean.name = "clean";
        configs.push_back (clean);
        if (config.name != "clean")
            configs.push_back (config);
    }

    // MIDI -------------------------------------------------------------------
    std::vector<TimedMidi> midi;
    juce::String midiDescription;
    if (! buildMidi (options, sampleRate, static_cast<juce::int64> (length), midi, midiDescription, error))
        return usageError (error);

    // Output folder ----------------------------------------------------------
    const auto outDir = options.outDir.isNotEmpty()
                            ? resolvePath (options.outDir)
                            : juce::File::getCurrentWorkingDirectory().getChildFile ("build/replay").getChildFile (voiceName);
    if (! outDir.createDirectory())
    {
        std::fprintf (stderr, "error: cannot create %s\n", outDir.getFullPathName().toRawUTF8());
        return exitFailure;
    }

    std::printf ("Stolon replay harness - VST3 code path (ch0; the mono input is copied to L and R)\n");
    std::printf ("voice      : %s\n", voiceDescription.toRawUTF8());
    std::printf ("sampleRate : %.0f Hz, length %.2f s (%zu samples incl. %.1f s tail), block %d\n",
                 sampleRate, static_cast<double> (length) / sampleRate, length, trailingSilenceSeconds, block);
    std::printf ("midi       : %s\n", midiDescription.toRawUTF8());
    std::printf ("params     : voices %d, HQ %s, dryWet %.2f, character %s %.2f, spread %.2f, glide %.2f, "
                 "inputGain %.1f dB, output %.1f dB, leadTune %s\n",
                 options.voices, options.highQuality ? "on" : "off", static_cast<double> (options.dryWet),
                 characterNames[options.characterType], static_cast<double> (options.character),
                 static_cast<double> (options.spread), static_cast<double> (options.glide),
                 static_cast<double> (options.inputGainDb), static_cast<double> (options.outputDb),
                 options.leadTune ? "on" : "off");
    std::printf ("voice level: active RMS %.1f dBFS (50 ms windows within %.0f dB of the loudest)\n",
                 20.0 * std::log10 (std::max (level.rms, 1.0e-10)), activeRangeDb);
    std::printf ("gate       : D4 voiced gate re-derived in the harness from the pitch state after each block "
                 "(approximation of the engine's per-render gate)\n");
    if (background.has_value())
        std::printf ("background : %s\n", resolvePath (options.bgPath).getFullPathName().toRawUTF8());
    std::printf ("output     : %s\n", outDir.getFullPathName().toRawUTF8());

    if (block > detectorHopSize)
        std::printf ("warning: block %d is larger than the detector hop (%d); hop-to-hop changes can be missed\n",
                     block, detectorHopSize);

    std::string summary = summaryHeader;
    std::optional<RunOutput> cleanRun;
    std::vector<std::pair<std::string, Metrics>> rows;

    for (const auto& config : configs)
    {
        if (config.bleedDb.has_value() && std::llround (config.bleedMs * sampleRate / 1000.0) < block)
        {
            std::printf ("skipped %s: bleed delay shorter than one block (%d samples)\n", config.name.c_str(), block);
            continue;
        }

        auto interferer = makeInterferer (config.interferer, length, sampleRate, options,
                                          background.has_value() ? &*background : nullptr);

        if (config.interferer != InterfererType::none)
        {
            const auto current = config.interferer == InterfererType::bg ? measureActiveLevel (interferer, sampleRate).rms
                                                                         : wholeRms (interferer);
            scaleTo (interferer, current, level.rms / std::pow (10.0, config.snrDb / 20.0));
        }

        auto run = runOnce (options, config, voice.samples, interferer, blockActive, midi, sampleRate);
        const auto isClean = config.name == "clean";
        const auto metrics = computeMetrics (run, isClean || ! cleanRun.has_value() ? nullptr : &*cleanRun,
                                             block, sampleRate);

        const auto wavOk = writeWav (outDir.getChildFile (config.name + ".wav"),
                                     { run.outLeft.data(), run.outRight.data() }, static_cast<int> (length), sampleRate)
                        && writeWav (outDir.getChildFile (config.name + "_in.wav"),
                                     { run.input.data() }, static_cast<int> (length), sampleRate);
        const auto csvOk = writeTextFile (outDir.getChildFile (config.name + ".csv"), traceCsv (run));

        if (! wavOk || ! csvOk)
        {
            std::fprintf (stderr, "error: failed to write the files of %s in %s\n",
                          config.name.c_str(), outDir.getFullPathName().toRawUTF8());
            return exitFailure;
        }

        summary += summaryCsvRow (config.name, metrics);
        rows.emplace_back (config.name, metrics);

        if (isClean)
            cleanRun = std::move (run);
    }

    if (! writeTextFile (outDir.getChildFile ("summary.csv"), summary))
    {
        std::fprintf (stderr, "error: failed to write summary.csv\n");
        return exitFailure;
    }

    printSummaryHeader();
    for (const auto& [name, metrics] : rows)
        printSummaryRow (name, metrics);

    std::printf ("\nmetrics: voiced/jump/flip/hc/dev over voice-active blocks; gap* over blocks without voice\n");
    std::printf ("done\n");
    return 0;
}
