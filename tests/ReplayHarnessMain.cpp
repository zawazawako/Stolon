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
//
// CPU measurement (directions/2026-11-28-cpu-measurement.md): --timing records
// how long each processBlock call takes and whether the pitch detector ran YIN
// in that block; --pace realtime sleeps between blocks like an audio callback,
// so CPU clock scaling shows up; --cpu-matrix runs a set of conditions whose
// differences give the cost breakdown; --compare checks two output folders.
// Timing only observes: the audio and the per-block trace are unchanged.

#include "PluginProcessor.h"
#include "DSP/Detector/YinDifference.h"
#include "ReplayPlatform.h"
#include "SyntheticSignals.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <chrono>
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
constexpr int detectorHopSize = 512;          // SPEC "Pitch Detector", in analysis-rate samples
constexpr float detectorRmsGateDb = -45.0f;   // PitchDetector.h rmsGateDb: YIN is skipped below this

// The detector decimates from 88.2 kHz (PitchDetector.h maxAnalysisRateHz), so its
// hop in host samples is detectorHopSize x the decimation factor.
int detectorHopHostSamples (double sampleRate)
{
    auto factor = 1;
    while (sampleRate / factor >= 80000.0)
        factor *= 2;
    return detectorHopSize * factor;
}
constexpr double warmUpSeconds = 2.0;         // untimed run before each timed condition
constexpr double cpuMatrixDefaultSeconds = 20.0;
constexpr float runawayLimit = 8.0f;
constexpr int exitFailure = 1;
constexpr int exitUsage = 2;

// followBass: a perfectly periodic bass that follows the sung note
// (directions/2026-12-03-detector-dip-logging.md); built after the clean run.
enum class InterfererType { none, white, pink, brown, tone, band, bg, followBass };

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
        case InterfererType::followBass: return "follow-bass";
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

    // CPU measurement
    bool timing = false;
    bool realtimePace = false;
    double seconds = -1.0; // < 0 = not given (no looping, or the --cpu-matrix default)
    int repeat = 0;        // 0 = not given (1, or the --cpu-matrix default)
    bool cpuMatrix = false;
    bool chordGiven = false;
    bool compare = false;
    juce::String compareA, compareB;

    // YIN difference kernel (directions/2026-11-28-yin-kernels.md)
    std::optional<voxchord::YinKernel> yinKernel; // empty = the plugin default
    std::optional<voxchord::DetectorGateMode> gateMode;  // empty = the plugin default
    std::optional<bool> harmonicCorrection;            // empty = the plugin default
    std::optional<float> leadNoteHysteresisCents;      // empty = the plugin default (20 since 0.7.3)
    std::optional<voxchord::DetectorPeriodRule> periodRule; // empty = the plugin rule (continuity)
    std::optional<voxchord::DetectorWhitening> whitening;   // empty = off (the plugin never whitens)
    std::optional<voxchord::PsolaMarkRule> psolaMarks; // empty = the plugin default
    std::optional<double> psolaRight;                   // empty = the plugin default
    bool benchYin = false;
    juce::String pitchTrackPath; // oracle pitch, one Hz value per host block (empty = detector)

    // Detector frame diagnostics (directions/2026-12-03-detector-dip-logging.md)
    bool logFrames = false;
    juce::String probeTrackPath;   // oracle for the d' probes, one Hz value per host block
    std::optional<double> probeHz; // constant oracle
    bool probeFromClean = false;   // oracle = the clean run's raw pitch (runs with interference)
    juce::String voiceSynth;       // "<a|i|u>:<hz>", synthetic vowel instead of --voice
    int bassRatio = 2;             // follow-bass: note frequency / ratio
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
        "  (--hq sets psolaEnabled, which the plugin ignores since 0.6.13: the harmony always uses PSOLA;\n"
        "   the --cpu-matrix row c08_voice_4v_classic therefore measures the same engine as c03)\n"
        "\n"
        "interference\n"
        "  --interferer <none|white|pink|brown|tone|band|bg>   (default none)\n"
        "  --snr-db <dB>              voice active RMS over interferer RMS (default 20)\n"
        "  --tone-hz <f,f,...>        fundamentals for 'tone' (default 233.08,349.23)\n"
        "  --bg <wav>                 background recording for 'bg' (same sample rate as the voice)\n"
        "  --bleed-db <dB>            feed Stolon's own output back into its input (<= -3 dB)\n"
        "  --bleed-ms <ms>            feedback delay, at least one block (default 15)\n"
        "\n"
        "  --matrix                   run the standard set of conditions instead of a single run\n"
        "\n"
        "CPU measurement\n"
        "  --timing                   time every processBlock call; adds <name>_timing.csv, cpu_summary.csv\n"
        "                             and cpu_machine.txt (audio and the per-block trace are unchanged)\n"
        "  --pace <none|realtime>     realtime: sleep between blocks like an audio callback, at audio-thread\n"
        "                             priority (Windows only; implies --timing). Default none\n"
        "  --seconds <1-600>          loop the voice to this length\n"
        "  --repeat <1-20>            timed repetitions per condition, pooled (default 1)\n"
        "  --cpu-matrix               run the CPU set (13 conditions, timing only, no WAV); defaults\n"
        "                             --seconds 20, --repeat 3 (1 with --pace realtime). Chords are fixed\n"
        "  --compare <dirA> <dirB>    compare two output folders (trace CSVs and WAVs) and exit\n"
        "\n"
        "pitch detector\n"
        "  --yin-kernel <reference|simd|fft>   YIN difference-function kernel (default: the plugin's, fft)\n"
        "  --bench-yin                time the three kernels on one frame and exit\n"
        "  --gate <single|hysteresis>           periodic-state rule (default: the plugin's, hysteresis since 0.7.2)\n"
        "  --harmonic-correction <on|off>       harmonic correction (default: the plugin's, on)\n"
        "  --lead-note-hysteresis <cents>       Lead Tune keeps its semitone until the pitch is 50 + this\n"
        "                                       many cents away (0-50; default: the plugin's, 20 since 0.7.3)\n"
        "  --period-rule <first|ratio|continuity> period choice among the d' dips (default: continuity, the plugin's;\n"
        "                     first = the plugin's rule up to 0.7.0, also accepted as current).\n"
        "                             ratio: the first dip below 0.30 and within 20 x (deepest + 0.003)\n"
        "  --whitening <off|flat|cut> log whitened d' per frame (with --log-frames; default off).\n"
        "                             No decision reads it. cut: nu 0.33, q 0.10, 30 bands (Klapuri 2006)\n"
        "  --pitch-track <txt>        oracle pitch: drive the harmony from one line per host block,\n"
        "                             \"hz\" or \"hz,voiced\" (hz <= 0 keeps the detector's pitch; voiced\n"
        "                             1/0 forces the voiced split, -1 keeps it). The detector still\n"
        "                             runs, so raw/corrected in the trace are its own\n"
        "\n"
        "detector frame diagnostics (directions/2026-12-03-detector-dip-logging.md; never change the output)\n"
        "  --log-frames               write <run>_frames.csv: one row per analysis frame with the d' dips\n"
        "                             (local minima below 0.6, up to 24), the deepest dip, and d' at the\n"
        "                             oracle period x 1/3, 1/2, 2/3, 1, 3/2, 2, 3 when an oracle is given\n"
        "  --probe-track <txt>        oracle pitch for the probes, one line per host block (first field, Hz)\n"
        "  --probe-hz <f>             constant oracle pitch\n"
        "  --probe-from-clean         oracle = the clean run's raw pitch (confidence >= 0.75, 80-900 Hz),\n"
        "                             for the run with interference; the clean run gets no probes\n"
        "  --voice-synth <a|i|u>:<hz> synthetic vowel (the regression tests' generator), 44.1 kHz,\n"
        "                             --length seconds (default 2.0), instead of --voice\n"
        "  --interferer follow-bass   saw-like bass (harmonics 1-8, 1/k) on the sung note / --bass-ratio:\n"
        "                             with --probe-hz, probe-hz / ratio throughout; otherwise the clean\n"
        "                             run's raw pitch, quantized to the take's own tuning, held 50 ms\n"
        "  --bass-ratio <2|3>         follow-bass an octave (2, default) or a twelfth (3) below\n"
        "\n"
        "pitch shifter\n"
        "  --psola-marks <peak|correlation>     PSOLA analysis-mark rule (default: the plugin's, correlation)\n"
        "  --psola-right <0.25..1>              PSOLA window right half / left half (default: the plugin's, 0.5)\n");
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

        if (key == "--timing")
        {
            options.timing = true;
            continue;
        }

        if (key == "--cpu-matrix")
        {
            options.cpuMatrix = true;
            continue;
        }

        if (key == "--bench-yin")
        {
            options.benchYin = true;
            continue;
        }

        if (key == "--log-frames")
        {
            options.logFrames = true;
            continue;
        }

        if (key == "--probe-from-clean")
        {
            options.probeFromClean = true;
            continue;
        }

        if (key == "--compare")
        {
            if (i + 2 >= argc)
            {
                error = "--compare needs two folders";
                return ParseResult::error;
            }
            options.compare = true;
            options.compareA = argv[++i];
            options.compareB = argv[++i];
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
        else if (key == "--pitch-track")      options.pitchTrackPath = value;
        else if (key == "--midi-offset-ms")   { if (! parseRanged (value, -1.0e6, 1.0e6, number)) return bad(); options.midiOffsetMs = number; }
        else if (key == "--chord")
        {
            std::vector<double> notes;
            if (! parseList (value, notes))
                return bad();
            options.chord.clear();
            options.chordGiven = true;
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
                                             InterfererType::bg, InterfererType::followBass };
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
        else if (key == "--pace")
        {
            if (value != "none" && value != "realtime")
                return bad();
            options.realtimePace = value == "realtime";
        }
        else if (key == "--seconds")          { if (! parseRanged (value, 1.0, 600.0, number)) return bad(); options.seconds = number; }
        else if (key == "--repeat")           { if (! parseRanged (value, 1.0, 20.0, number) || number != std::floor (number)) return bad(); options.repeat = static_cast<int> (number); }
        else if (key == "--yin-kernel")
        {
            if (value == "reference")   options.yinKernel = voxchord::YinKernel::reference;
            else if (value == "simd")   options.yinKernel = voxchord::YinKernel::simd;
            else if (value == "fft")    options.yinKernel = voxchord::YinKernel::fft;
            else                        return bad();
        }
        else if (key == "--psola-right")      { if (! parseRanged (value, 0.25, 1.0, number)) return bad(); options.psolaRight = number; }
        else if (key == "--psola-marks")
        {
            if (value == "peak")              options.psolaMarks = voxchord::PsolaMarkRule::highestPeak;
            else if (value == "correlation")  options.psolaMarks = voxchord::PsolaMarkRule::correlation;
            else                              return bad();
        }
        else if (key == "--gate")
        {
            if (value == "single")          options.gateMode = voxchord::DetectorGateMode::single;
            else if (value == "hysteresis") options.gateMode = voxchord::DetectorGateMode::hysteresis;
            else                            return bad();
        }
        else if (key == "--harmonic-correction")
        {
            if (value == "on")       options.harmonicCorrection = true;
            else if (value == "off") options.harmonicCorrection = false;
            else                     return bad();
        }
        else if (key == "--lead-note-hysteresis") { if (! parseRanged (value, 0.0, 50.0, number)) return bad(); options.leadNoteHysteresisCents = static_cast<float> (number); }
        else if (key == "--period-rule")
        {
            // "current" is the old name of "first" (the plugin's rule up to 0.7.0), kept for older scripts.
            if (value == "first" || value == "current") options.periodRule = voxchord::DetectorPeriodRule::firstBelowThreshold;
            else if (value == "ratio") options.periodRule = voxchord::DetectorPeriodRule::ratio;
            else if (value == "continuity") options.periodRule = voxchord::DetectorPeriodRule::continuity;
            else                       return bad();
        }
        else if (key == "--whitening")
        {
            if (value == "off")       options.whitening = voxchord::DetectorWhitening::off;
            else if (value == "flat") options.whitening = voxchord::DetectorWhitening::flat;
            else if (value == "cut")  options.whitening = voxchord::DetectorWhitening::cut;
            else                      return bad();
        }
        else if (key == "--probe-track")      options.probeTrackPath = value;
        else if (key == "--probe-hz")         { if (! parseRanged (value, 20.0, 5000.0, number)) return bad(); options.probeHz = number; }
        else if (key == "--bass-ratio")
        {
            if (value != "2" && value != "3")
                return bad();
            options.bassRatio = value.getIntValue();
        }
        else if (key == "--voice-synth")
        {
            const auto vowelName = value.upToFirstOccurrenceOf (":", false, false).trim();
            const auto hzText = value.fromFirstOccurrenceOf (":", false, false);
            if ((vowelName != "a" && vowelName != "i" && vowelName != "u")
                || ! parseRanged (hzText, 40.0, 1000.0, number))
                return bad();
            options.voiceSynth = value.trim();
        }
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
        case InterfererType::followBass: // built from the clean run by makeFollowBass()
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
    int bassRatio = 2; // follow-bass only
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
    if (config.interferer == InterfererType::followBass)
        name = std::string (interfererName (config.interferer)) + "_r" + std::to_string (config.bassRatio)
             + "_snr" + formatNumber (config.snrDb);
    else if (config.interferer != InterfererType::none)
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

// One detector analysis frame (--log-frames), with the pitch state after its block.
struct FrameRecord
{
    size_t block = 0;
    double timeSeconds = 0.0; // start of the block in which the frame was analysed
    voxchord::DetectorFrameDiagnostics diagnostics;
    voxchord::PitchState state;
};

struct RunOutput
{
    std::vector<BlockRecord> blocks;
    std::vector<float> input;
    std::vector<float> outLeft;
    std::vector<float> outRight;
    int runawaySamples = 0;
    std::vector<FrameRecord> frames; // --log-frames only
    int framesMissed = 0;            // more than one frame in a block (block > hop)
};

// What the pitch detector did in a block. It analyses whenever the running
// sample count reaches a multiple of the hop, and skips YIN when that frame is
// below the RMS gate (PitchDetector::analyseFrame).
enum class BlockCategory { yin, gated, plain };

const char* categoryName (BlockCategory category)
{
    switch (category)
    {
        case BlockCategory::yin:   return "yin";
        case BlockCategory::gated: return "gated";
        case BlockCategory::plain: return "plain";
    }
    return "plain";
}

struct BlockTiming
{
    int repeat = 1;
    size_t block = 0;
    double timeSeconds = 0.0;
    BlockCategory category = BlockCategory::plain;
    double us = 0.0;
};

struct TimingContext
{
    bool realtime = false;                  // sleep to the block deadline after each block
    int repeat = 1;
    std::vector<BlockTiming>* sink = nullptr; // nullptr = pace only (warm-up)
};

// The test settings every processor gets before prepareToPlay(). main() fills them from the
// command line; --probe-from-clean changes the probe track between configurations.
voxchord::EngineTestSettings engineTestSettings;

void setDipProbeTrack (const float* hz, int count, int hopSamples)
{
    engineTestSettings.dipProbeHz = hz;
    engineTestSettings.dipProbeCount = hz != nullptr ? count : 0;
    engineTestSettings.dipProbeHopSamples = hopSamples;
}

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
    processor->setEngineTestSettings (engineTestSettings);
    processor->prepareToPlay (sampleRate, options.blockSize);
    return processor;
}

RunOutput runOnce (const Options& options, const RunConfig& config, const std::vector<float>& voice,
                   const std::vector<float>& interferer, const std::vector<bool>& blockActive,
                   const std::vector<TimedMidi>& midi, double sampleRate,
                   const TimingContext* timing = nullptr,
                   size_t maxSamples = std::numeric_limits<size_t>::max())
{
    using Clock = std::chrono::steady_clock;

    const auto block = options.blockSize;
    auto length = voice.size();
    if (maxSamples < length)
        length = std::max (static_cast<size_t> (block), (maxSamples / static_cast<size_t> (block)) * static_cast<size_t> (block));
    auto processor = makeProcessor (options, sampleRate);
    const auto blockPeriod = std::chrono::duration_cast<Clock::duration> (
        std::chrono::duration<double> (static_cast<double> (block) / sampleRate));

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
        const auto blockStart = timing != nullptr ? Clock::now() : Clock::time_point {};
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

        // Only the plugin call is timed; the harness's own work is not.
        const auto callStart = timing != nullptr ? Clock::now() : Clock::time_point {};
        processor->processBlock (buffer, midiBuffer);
        const auto callEnd = timing != nullptr ? Clock::now() : Clock::time_point {};

        auto outPeak = 0.0f;
        for (auto i = 0; i < block; ++i)
        {
            const auto n = start + static_cast<size_t> (i);
            run.outLeft[n] = buffer.getSample (0, i);
            run.outRight[n] = buffer.getSample (1, i);
            outPeak = std::max ({ outPeak, std::abs (run.outLeft[n]), std::abs (run.outRight[n]) });
        }

        // The PSOLA gate follows the detector's voiced state directly since 0.6.7
        // (directions/2026-11-29-tracker-two-axes.md).
        BlockRecord record;
        record.state = processor->getPitchState();
        gate = record.state.voiced;

        if (options.logFrames)
        {
            const auto diagnostics = processor->getDetectorFrameDiagnostics();
            const auto lastIndex = run.frames.empty() ? 0u : run.frames.back().diagnostics.frameIndex;

            if (diagnostics.frameIndex != lastIndex)
            {
                if (diagnostics.frameIndex > lastIndex + 1)
                    run.framesMissed += static_cast<int> (diagnostics.frameIndex - lastIndex - 1);

                FrameRecord frame;
                frame.block = blockIndex;
                frame.timeSeconds = static_cast<double> (start) / sampleRate;
                frame.diagnostics = diagnostics;
                frame.state = record.state;
                run.frames.push_back (frame);
            }
        }

        record.timeSeconds = static_cast<double> (start) / sampleRate;
        record.inRmsDb = static_cast<float> (meanSquareDb (sumIn, static_cast<size_t> (block)));
        record.voiceActive = blockActive[blockIndex];
        record.gate = gate;
        record.outPeak = outPeak;

        if (timing != nullptr)
        {
            if (timing->sink != nullptr)
            {
                const auto hop = static_cast<size_t> (detectorHopHostSamples (sampleRate));
                const auto analysed = (start + static_cast<size_t> (block)) / hop > start / hop;

                BlockTiming entry;
                entry.repeat = timing->repeat;
                entry.block = blockIndex;
                entry.timeSeconds = record.timeSeconds;
                entry.category = ! analysed ? BlockCategory::plain
                               : record.state.diagnostics.inputRmsDb >= detectorRmsGateDb ? BlockCategory::yin
                                                                              : BlockCategory::gated;
                entry.us = std::chrono::duration<double, std::micro> (callEnd - callStart).count();
                timing->sink->push_back (entry);
            }

            if (timing->realtime)
                replay::sleepUntil (blockStart + blockPeriod);
        }

        run.blocks.push_back (record);
    }

    return run;
}

// ---------------------------------------------------------------------------
// Voice-following bass (directions/2026-12-03-detector-dip-logging.md, item 3.4)
// ---------------------------------------------------------------------------
constexpr int followBassHarmonics = 8;          // as makeBass in the regression tests
constexpr double followBassHoldSeconds = 0.050; // a new note must last this long before the bass moves
constexpr float oracleMinConfidence = 0.75f;    // PitchDetector.h confidenceThreshold
constexpr float oracleMinHz = 80.0f;            // detector range
constexpr float oracleMaxHz = 900.0f;

bool isValidOracleBlock (const voxchord::PitchState& state)
{
    return state.diagnostics.confidence >= oracleMinConfidence && state.diagnostics.rawPitchHz >= oracleMinHz && state.diagnostics.rawPitchHz <= oracleMaxHz;
}

struct FollowBassInfo
{
    double tuningCents = 0.0;    // the take's median deviation from 440 Hz equal temperament
    int noteChanges = 0;
    double startSeconds = -1.0;  // first sounding sample; < 0 = never sounded
};

// A perfectly periodic saw-like bass (harmonics 1..8, amplitude 1/k, phase continuous,
// no envelope) at the sung note / ratio. With constantHz it is constantHz / ratio from
// sample 0, which reproduces the regression tests' voice-over-bass signal. Otherwise
// the note comes from the clean run: each valid block's raw pitch is quantized to the
// nearest semitone of the take's own tuning, and the bass moves to a new note only after
// that note has lasted followBassHoldSeconds of consecutive valid blocks. Rests and
// invalid blocks keep the last note. Raw level: the caller scales it to the SNR.
std::vector<float> makeFollowBass (size_t length, double sampleRate, int block, int ratio,
                                   std::optional<double> constantHz, const RunOutput* clean, FollowBassInfo& info)
{
    std::vector<float> out (length, 0.0f);
    std::vector<double> blockHz ((length + static_cast<size_t> (block) - 1) / static_cast<size_t> (block), 0.0);

    if (constantHz.has_value())
    {
        std::fill (blockHz.begin(), blockHz.end(), *constantHz / ratio);
    }
    else if (clean != nullptr)
    {
        std::vector<double> deviations;
        for (const auto& b : clean->blocks)
        {
            if (! isValidOracleBlock (b.state))
                continue;
            const auto cents = 1200.0 * std::log2 (static_cast<double> (b.state.diagnostics.rawPitchHz) / 440.0);
            deviations.push_back (cents - 100.0 * std::round (cents / 100.0));
        }

        if (! deviations.empty())
        {
            std::nth_element (deviations.begin(), deviations.begin() + static_cast<std::ptrdiff_t> (deviations.size() / 2), deviations.end());
            info.tuningCents = deviations[deviations.size() / 2];
        }

        const auto referenceHz = 440.0 * std::pow (2.0, info.tuningCents / 1200.0);
        const auto holdBlocks = static_cast<int> (std::ceil (followBassHoldSeconds * sampleRate / block));
        auto currentNote = std::numeric_limits<int>::min();
        auto candidateNote = std::numeric_limits<int>::min();
        auto candidateBlocks = 0;

        for (size_t b = 0; b < blockHz.size() && b < clean->blocks.size(); ++b)
        {
            const auto& state = clean->blocks[b].state;

            if (isValidOracleBlock (state))
            {
                const auto note = static_cast<int> (std::lround (12.0 * std::log2 (static_cast<double> (state.diagnostics.rawPitchHz) / referenceHz)));

                if (currentNote == std::numeric_limits<int>::min())
                {
                    currentNote = note;
                }
                else if (note == currentNote)
                {
                    candidateBlocks = 0;
                }
                else
                {
                    candidateBlocks = note == candidateNote ? candidateBlocks + 1 : 1;
                    candidateNote = note;

                    if (candidateBlocks >= holdBlocks)
                    {
                        currentNote = note;
                        candidateBlocks = 0;
                        ++info.noteChanges;
                    }
                }
            }
            else
            {
                candidateBlocks = 0;
            }

            if (currentNote != std::numeric_limits<int>::min())
                blockHz[b] = referenceHz * std::pow (2.0, currentNote / 12.0) / ratio;
        }
    }

    auto phase = 0.0; // cycles
    const auto twoPi = juce::MathConstants<double>::twoPi;

    for (size_t n = 0; n < length; ++n)
    {
        const auto hz = blockHz[n / static_cast<size_t> (block)];
        if (hz <= 0.0)
            continue;

        if (info.startSeconds < 0.0)
            info.startSeconds = static_cast<double> (n) / sampleRate;

        auto sample = 0.0;
        for (auto k = 1; k <= followBassHarmonics; ++k)
            sample += std::sin (twoPi * k * phase) / k;
        out[n] = static_cast<float> (sample);

        phase += hz / sampleRate;
        phase -= std::floor (phase);
    }

    return out;
}

// ---------------------------------------------------------------------------
// Timing statistics
// ---------------------------------------------------------------------------
struct Distribution
{
    size_t count = 0;
    double mean = 0.0, p50 = 0.0, p95 = 0.0, p99 = 0.0, max = 0.0, sum = 0.0;
};

Distribution describe (std::vector<double> values)
{
    Distribution d;
    d.count = values.size();
    if (values.empty())
        return d;

    std::sort (values.begin(), values.end());
    for (const auto v : values)
        d.sum += v;

    // Nearest rank: index = ceil(p / 100 * n) - 1.
    auto rank = [&values] (double percent)
    {
        const auto n = static_cast<double> (values.size());
        const auto index = static_cast<long long> (std::ceil (percent / 100.0 * n)) - 1;
        return values[static_cast<size_t> (std::clamp<long long> (index, 0, static_cast<long long> (values.size()) - 1))];
    };

    d.mean = d.sum / static_cast<double> (values.size());
    d.p50 = rank (50.0);
    d.p95 = rank (95.0);
    d.p99 = rank (99.0);
    d.max = values.back();
    return d;
}

struct TimingSummary
{
    std::string name;
    double sampleRate = 0.0;
    int block = 0;
    double budgetUs = 0.0;
    int repeats = 0;
    Distribution all, yin, gated, plain;
    size_t overBudget = 0, overHalfBudget = 0;
};

TimingSummary summariseTiming (const std::string& name, const std::vector<BlockTiming>& timings,
                               double sampleRate, int block, int repeats)
{
    TimingSummary s;
    s.name = name;
    s.sampleRate = sampleRate;
    s.block = block;
    s.budgetUs = static_cast<double> (block) / sampleRate * 1.0e6;
    s.repeats = repeats;

    std::vector<double> all, yin, gated, plain;
    for (const auto& t : timings)
    {
        all.push_back (t.us);
        (t.category == BlockCategory::yin ? yin : t.category == BlockCategory::gated ? gated : plain).push_back (t.us);
        s.overBudget += t.us > s.budgetUs ? 1 : 0;
        s.overHalfBudget += t.us > 0.5 * s.budgetUs ? 1 : 0;
    }

    s.all = describe (std::move (all));
    s.yin = describe (std::move (yin));
    s.gated = describe (std::move (gated));
    s.plain = describe (std::move (plain));
    return s;
}

const char* const cpuSummaryHeader =
    "name,sample_rate,block,budget_us,repeats,blocks,"
    "mean_us,p50_us,p95_us,p99_us,max_us,load_pct,over_budget,over_half_budget,"
    "yin_blocks,yin_mean_us,yin_p99_us,yin_max_us,"
    "gated_blocks,gated_mean_us,"
    "plain_blocks,plain_mean_us,plain_p99_us,plain_max_us\n";

std::string formatUs (double value)
{
    char text[32];
    std::snprintf (text, sizeof (text), "%.2f", value);
    return text;
}

std::string cpuSummaryRow (const TimingSummary& s)
{
    auto stat = [] (const Distribution& d, double value) { return d.count == 0 ? std::string() : formatUs (value); };
    const auto loadPct = s.all.count == 0 ? 0.0 : 100.0 * s.all.sum / (static_cast<double> (s.all.count) * s.budgetUs);

    std::string row = s.name + "," + std::to_string (static_cast<int> (s.sampleRate)) + "," + std::to_string (s.block) + ","
                    + formatUs (s.budgetUs) + "," + std::to_string (s.repeats) + "," + std::to_string (s.all.count) + ","
                    + stat (s.all, s.all.mean) + "," + stat (s.all, s.all.p50) + "," + stat (s.all, s.all.p95) + ","
                    + stat (s.all, s.all.p99) + "," + stat (s.all, s.all.max) + "," + formatUs (loadPct) + ","
                    + std::to_string (s.overBudget) + "," + std::to_string (s.overHalfBudget) + ","
                    + std::to_string (s.yin.count) + "," + stat (s.yin, s.yin.mean) + "," + stat (s.yin, s.yin.p99) + ","
                    + stat (s.yin, s.yin.max) + ","
                    + std::to_string (s.gated.count) + "," + stat (s.gated, s.gated.mean) + ","
                    + std::to_string (s.plain.count) + "," + stat (s.plain, s.plain.mean) + ","
                    + stat (s.plain, s.plain.p99) + "," + stat (s.plain, s.plain.max) + "\n";
    return row;
}

void printTimingHeader (double budgetUs)
{
    std::printf ("\nbudget at the base block: %.1f us\n", budgetUs);
    std::printf ("%-26s %5s %9s %9s %9s %7s %8s %9s %9s %9s\n",
                 "name", "block", "mean_us", "p99_us", "max_us", "load%", "overBdgt", "yin_mean", "yin_max", "plain_mean");
}

void printTimingRow (const TimingSummary& s)
{
    auto stat = [] (const Distribution& d, double value) { return d.count == 0 ? std::string ("-") : formatUs (value); };
    const auto loadPct = s.all.count == 0 ? 0.0 : 100.0 * s.all.sum / (static_cast<double> (s.all.count) * s.budgetUs);
    std::printf ("%-26s %5d %9s %9s %9s %7.1f %8zu %9s %9s %9s\n",
                 s.name.c_str(), s.block, stat (s.all, s.all.mean).c_str(), stat (s.all, s.all.p99).c_str(),
                 stat (s.all, s.all.max).c_str(), loadPct, s.overBudget,
                 stat (s.yin, s.yin.mean).c_str(), stat (s.yin, s.yin.max).c_str(), stat (s.plain, s.plain.mean).c_str());
}

std::string timingCsv (const std::vector<BlockTiming>& timings)
{
    std::string text = "repeat,block,time_s,category,block_us\n";
    text.reserve (text.size() + timings.size() * 40);
    char line[128];
    for (const auto& t : timings)
    {
        std::snprintf (line, sizeof (line), "%d,%zu,%.4f,%s,%.2f\n",
                       t.repeat, t.block, t.timeSeconds, categoryName (t.category), t.us);
        text += line;
    }
    return text;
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
    unsigned psolaMarks = 0;
    unsigned psolaMarkFallbacks = 0;
    unsigned psolaMarkSlips = 0;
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
        hcChanges += b.state.diagnostics.harmonicCorrectionMode != p.state.diagnostics.harmonicCorrectionMode ? 1 : 0;

        if (b.state.voiced && p.state.voiced && b.state.diagnostics.correctedPitchHz > 0.0f && p.state.diagnostics.correctedPitchHz > 0.0f)
        {
            const auto jump = std::abs (cents (b.state.diagnostics.correctedPitchHz, p.state.diagnostics.correctedPitchHz));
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
            if (blocks[i].voiceActive && b.voiced && c.voiced && b.diagnostics.correctedPitchHz > 0.0f && c.diagnostics.correctedPitchHz > 0.0f)
                deviations.push_back (std::abs (cents (b.diagnostics.correctedPitchHz, c.diagnostics.correctedPitchHz)));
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
    {
        m.clampHits = blocks.back().state.diagnostics.ratioClampHitCount;
        m.psolaMarks = blocks.back().state.diagnostics.psolaMarkCount;
        m.psolaMarkFallbacks = blocks.back().state.diagnostics.psolaMarkFallbackCount;
        m.psolaMarkSlips = blocks.back().state.diagnostics.psolaMarkSlipCount;
    }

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
                       "confidence,voiced,hc_mode,gate,ratio_raw,ratio_clamped,clamp_hits,out_peak,"
                       "periodic,track_state,selected_dip,d_half,d_double,d_triple,d_prev,"
                       "psola_marks,psola_fallbacks,psola_slips,lead_hz\n";
    text.reserve (text.size() + run.blocks.size() * 120);

    char line[512];
    for (size_t i = 0; i < run.blocks.size(); ++i)
    {
        const auto& b = run.blocks[i];
        const auto& s = b.state;
        const auto& sd = s.diagnostics;
        std::snprintf (line, sizeof (line),
                       "%zu,%.4f,%.2f,%d,%.2f,%.2f,%.2f,%.2f,%.4f,%d,%d,%d,%.4f,%.4f,%u,%.4f,%d,%d,%.4f,%.4f,%.4f,%.4f,%.4f,%u,%u,%u,%.2f\n",
                       i, b.timeSeconds, static_cast<double> (b.inRmsDb), b.voiceActive ? 1 : 0,
                       static_cast<double> (sd.inputRmsDb), static_cast<double> (sd.rawPitchHz),
                       static_cast<double> (sd.correctedPitchHz), static_cast<double> (s.correctionInputPitchHz),
                       static_cast<double> (sd.confidence), s.voiced ? 1 : 0, sd.harmonicCorrectionMode,
                       b.gate ? 1 : 0, static_cast<double> (sd.representativePitchRatioRaw),
                       static_cast<double> (sd.representativePitchRatioClamped),
                       static_cast<unsigned> (sd.ratioClampHitCount), static_cast<double> (b.outPeak),
                       sd.periodic ? 1 : 0, static_cast<int> (s.trackState), static_cast<double> (sd.selectedDipValue),
                       static_cast<double> (sd.dPrimeAtHalf), static_cast<double> (sd.dPrimeAtDouble),
                       static_cast<double> (sd.dPrimeAtTriple), static_cast<double> (sd.dPrimeAtPrevious),
                       static_cast<unsigned> (sd.psolaMarkCount), static_cast<unsigned> (sd.psolaMarkFallbackCount),
                       static_cast<unsigned> (sd.psolaMarkSlipCount),
                       static_cast<double> (sd.leadPitchHz));
        text += line;
    }

    return text;
}

// One row per detector analysis frame (--log-frames).
std::string framesCsv (const RunOutput& run)
{
    using Diagnostics = voxchord::DetectorFrameDiagnostics;
    std::string text = "frame,block,time_s,analysis_rate,rms_db,gated,fallback,selected_lag,selected_val,raw_hz,"
                       "confidence,periodic,voiced,hc_mode,corrected_hz,deepest_lag,deepest_val,oracle_hz,"
                       "p_third,p_half,p_two_thirds,p_one,p_three_halves,p_double,p_triple,n_dips";
    for (auto i = 1; i <= Diagnostics::maxDips; ++i)
        text += ",dip" + std::to_string (i) + "_lag,dip" + std::to_string (i) + "_val";

    // Whitened d' columns only when whitening is on, so an off run stays byte-identical
    // (directions/2026-12-04-w0-whitening-record.md).
    const auto withWhitening = engineTestSettings.detector.whitening != voxchord::DetectorWhitening::off;
    if (withWhitening)
    {
        text += ",wp_third,wp_half,wp_two_thirds,wp_one,wp_three_halves,wp_double,wp_triple";
        for (auto i = 1; i <= Diagnostics::maxDips; ++i)
            text += ",dip" + std::to_string (i) + "_w";
    }
    text += "\n";
    text.reserve (text.size() + run.frames.size() * (withWhitening ? 900 : 600));

    char line[512];
    for (const auto& frame : run.frames)
    {
        const auto& d = frame.diagnostics;
        const auto& s = frame.state;
        const auto& sd = s.diagnostics;
        std::snprintf (line, sizeof (line),
                       "%u,%zu,%.4f,%.0f,%.2f,%d,%d,%.3f,%.5f,%.2f,%.4f,%d,%d,%d,%.2f,%d,%.5f,%.2f,"
                       "%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%d",
                       d.frameIndex, frame.block, frame.timeSeconds, static_cast<double> (d.analysisRateHz),
                       static_cast<double> (d.rmsDb), d.rmsGated ? 1 : 0, d.fallbackUsed ? 1 : 0,
                       static_cast<double> (d.selectedLag), static_cast<double> (d.selectedValue),
                       static_cast<double> (sd.rawPitchHz), static_cast<double> (sd.confidence), sd.periodic ? 1 : 0,
                       s.voiced ? 1 : 0, sd.harmonicCorrectionMode, static_cast<double> (sd.correctedPitchHz),
                       d.deepestLag, static_cast<double> (d.deepestValue), static_cast<double> (d.probeHz),
                       static_cast<double> (d.probe[0]), static_cast<double> (d.probe[1]), static_cast<double> (d.probe[2]),
                       static_cast<double> (d.probe[3]), static_cast<double> (d.probe[4]), static_cast<double> (d.probe[5]),
                       static_cast<double> (d.probe[6]), d.dipCount);
        text += line;

        const auto kept = std::min (d.dipCount, Diagnostics::maxDips);
        for (auto i = 0; i < Diagnostics::maxDips; ++i)
        {
            if (i < kept)
            {
                std::snprintf (line, sizeof (line), ",%.3f,%.5f", static_cast<double> (d.dipLag[static_cast<size_t> (i)]),
                               static_cast<double> (d.dipValue[static_cast<size_t> (i)]));
                text += line;
            }
            else
            {
                text += ",,";
            }
        }

        if (withWhitening)
        {
            for (const auto value : d.whitenedProbe)
            {
                std::snprintf (line, sizeof (line), ",%.5f", static_cast<double> (value));
                text += line;
            }

            for (auto i = 0; i < Diagnostics::maxDips; ++i)
            {
                if (i < kept)
                {
                    std::snprintf (line, sizeof (line), ",%.5f", static_cast<double> (d.dipWhitened[static_cast<size_t> (i)]));
                    text += line;
                }
                else
                {
                    text += ",";
                }
            }
        }
        text += "\n";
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
    "outClipSamples,runawaySamples,psolaMarks,psolaFallbackPct,psolaSlipPct\n";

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

    const auto markPct = [&m] (unsigned count)
    {
        return m.psolaMarks > 0 ? 100.0 * static_cast<double> (count) / static_cast<double> (m.psolaMarks) : 0.0;
    };

    char tail[200];
    std::snprintf (tail, sizeof (tail), ",%u,%.4f,%.4f,%lld,%d,%u,%.3f,%.3f\n",
                   m.clampHits, static_cast<double> (m.inPeak), static_cast<double> (m.outPeak),
                   static_cast<long long> (m.outClipSamples), m.runawaySamples,
                   m.psolaMarks, markPct (m.psolaMarkFallbacks), markPct (m.psolaMarkSlips));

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

// ---------------------------------------------------------------------------
// CPU measurement: machine record, pacing guard
// ---------------------------------------------------------------------------
std::string joinCommandLine (int argc, char* argv[])
{
    std::string text;
    for (auto i = 0; i < argc; ++i)
        text += (i == 0 ? "" : " ") + std::string (argv[i]);
    return text;
}

// The active period rule (a test setting); the constants are the
// detector's (directions/2026-12-03-loop1-ratio-rule-listening.md).
std::string periodRuleDescription()
{
    const auto rule = engineTestSettings.detector.periodRule;
    if (rule == voxchord::DetectorPeriodRule::ratio)
        return std::string (voxchord::getDetectorPeriodRuleName (rule)) + " (R 20, eps 0.003, cap 0.30)";
    if (rule == voxchord::DetectorPeriodRule::continuity) // directions/2026-12-04-k1-continuity-listening.md
        return std::string (voxchord::getDetectorPeriodRuleName (rule))
             + " (stay 0.45, leave 4, track 80 cents, R 20, eps 0.003, cap 0.30)";
    return std::string (voxchord::getDetectorPeriodRuleName (rule));
}

// The whitened-d' logging setting (directions/2026-12-04-w0-whitening-record.md).
std::string whiteningDescription()
{
    const auto mode = engineTestSettings.detector.whitening;
    return mode == voxchord::DetectorWhitening::cut
               ? std::string (voxchord::getDetectorWhiteningName (mode)) + " (nu 0.33, q 0.10, 30 bands)"
               : std::string (voxchord::getDetectorWhiteningName (mode));
}

std::string machineText (const Options& options, double sampleRate, double seconds,
                         const std::string& paceDescription, const std::string& commandLine)
{
    const auto power = replay::queryPowerInfo();
   #if JUCE_DEBUG
    const char* buildType = "Debug";
   #else
    const char* buildType = "Release";
   #endif

    char settings[256];
    std::snprintf (settings, sizeof (settings), "sample_rate  : %.0f  block: %d  seconds: %s  repeat: %d\n",
                   sampleRate, options.blockSize,
                   seconds > 0.0 ? juce::String (seconds, 1).toRawUTF8() : "voice length", options.repeat);

    std::string text;
    text += "date         : " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S").toStdString() + "\n";
    text += "cpu          : " + juce::SystemStats::getCpuModel().toStdString() + "\n";
    text += "cores        : " + std::to_string (juce::SystemStats::getNumPhysicalCpus()) + " physical / "
          + std::to_string (juce::SystemStats::getNumCpus()) + " logical\n";
    text += "cpu_mhz      : " + std::to_string (juce::SystemStats::getCpuSpeedInMegahertz()) + "\n";
    text += "os           : " + juce::SystemStats::getOperatingSystemName().toStdString() + "\n";
    text += "power_source : " + power.source + "\n";
    text += "power_plan   : " + power.plan + "\n";
    text += std::string ("build        : ") + buildType + "\n";
    text += "pace         : " + (options.realtimePace ? "realtime (" + paceDescription + ")" : std::string ("offline")) + "\n";
    text += std::string ("yin_kernel   : ") + voxchord::getYinKernelName (engineTestSettings.detector.yinKernel) + "\n";
    text += std::string ("detector     : gate ") + voxchord::getDetectorGateModeName (engineTestSettings.detector.gateMode)
          + ", harmonic correction " + (engineTestSettings.detector.harmonicCorrection ? "on" : "off")
          + ", period rule " + periodRuleDescription() + ", whitening " + whiteningDescription() + "\n";
    text += std::string ("psola_marks  : ") + voxchord::getPsolaMarkRuleName (engineTestSettings.psolaMarkRule) + "\n";
    text += settings;
    text += "command      : " + commandLine + "\n";
    return text;
}

void announceMachine (const std::string& text)
{
    std::printf ("%s", text.c_str());
   #if JUCE_DEBUG
    std::printf ("warning: Debug build: timings are not representative\n");
   #endif
}

// Ends realtime pacing on every exit path, including errors.
struct PacingGuard
{
    bool active = false;
    std::string description;

    bool begin()
    {
        active = replay::beginRealtimePacing (description);
        return active;
    }

    ~PacingGuard()
    {
        if (active)
            replay::endRealtimePacing();
    }
};

std::vector<bool> computeBlockActive (const std::vector<float>& samples, int block, double maxWindowDb)
{
    std::vector<bool> active;
    for (size_t start = 0; start < samples.size(); start += static_cast<size_t> (block))
    {
        auto sum = 0.0;
        for (size_t i = start; i < start + static_cast<size_t> (block); ++i)
            sum += static_cast<double> (samples[i]) * samples[i];
        active.push_back (meanSquareDb (sum, static_cast<size_t> (block)) >= maxWindowDb - activeRangeDb);
    }
    return active;
}

void padToBlock (std::vector<float>& samples, int block)
{
    const auto remainder = samples.size() % static_cast<size_t> (block);
    if (remainder != 0)
        samples.resize (samples.size() + static_cast<size_t> (block) - remainder, 0.0f);
}

void loopTo (std::vector<float>& samples, size_t target)
{
    if (samples.empty() || samples.size() >= target)
    {
        if (samples.size() > target)
            samples.resize (target);
        return;
    }

    const auto original = samples;
    samples.reserve (target);
    while (samples.size() < target)
    {
        const auto take = std::min (original.size(), target - samples.size());
        samples.insert (samples.end(), original.begin(), original.begin() + static_cast<std::ptrdiff_t> (take));
    }
}

// ---------------------------------------------------------------------------
// CPU matrix
// ---------------------------------------------------------------------------
struct CpuConfig
{
    enum class Input { silence, voice, voiceBand, bandOnly };

    std::string name;
    Input input = Input::voice;
    std::vector<int> notes;
    int voices = -1;        // -1 = keep the base setting
    int characterType = -1;
    float character = -1.0f;
    int highQuality = -1;
    int leadTune = -1;
    int block = -1;
};

std::vector<CpuConfig> cpuMatrixConfigs()
{
    using Input = CpuConfig::Input;
    const std::vector<int> chord4 { 60, 64, 67, 71 };
    const std::vector<int> chord8 { 55, 60, 62, 64, 67, 69, 71, 74 };

    std::vector<CpuConfig> configs;
    auto add = [&configs] (const char* name, Input input, const std::vector<int>& notes)
    {
        CpuConfig config;
        config.name = name;
        config.input = input;
        config.notes = notes;
        configs.push_back (config);
        return configs.size() - 1;
    };

    add ("c01_silence", Input::silence, {});
    add ("c02_voice_nonotes", Input::voice, {});
    add ("c03_voice_4v", Input::voice, chord4);
    { const auto i = add ("c04_voice_4v_warm100", Input::voice, chord4); configs[i].characterType = 0; configs[i].character = 1.0f; }
    { const auto i = add ("c05_voice_4v_vowel100", Input::voice, chord4); configs[i].characterType = 2; configs[i].character = 1.0f; }
    { const auto i = add ("c06_voice_4v_digital100", Input::voice, chord4); configs[i].characterType = 3; configs[i].character = 1.0f; }
    { const auto i = add ("c07_voice_8v", Input::voice, chord8); configs[i].voices = 8; }
    { const auto i = add ("c08_voice_4v_classic", Input::voice, chord4); configs[i].highQuality = 0; }
    { const auto i = add ("c09_voice_4v_leadtune", Input::voice, chord4); configs[i].leadTune = 1; }
    add ("c10_band6_4v", Input::voiceBand, chord4);
    add ("c11_bandonly_4v", Input::bandOnly, chord4);
    { const auto i = add ("c12_voice_4v_b256", Input::voice, chord4); configs[i].block = 256; }
    { const auto i = add ("c13_voice_4v_b512", Input::voice, chord4); configs[i].block = 512; }
    return configs;
}

int runCpuMatrix (const Options& options, const std::vector<float>& baseVoice, double sampleRate,
                  const juce::String& voiceName, const juce::String& voiceDescription, const std::string& commandLine)
{
    constexpr float bandSnrDb = 6.0f;

    const auto level = measureActiveLevel (baseVoice, sampleRate);
    if (level.maxWindowDb <= -199.0)
    {
        std::fprintf (stderr, "error: the voice is silent\n");
        return exitUsage;
    }

    const auto outDir = options.outDir.isNotEmpty()
                            ? resolvePath (options.outDir)
                            : juce::File::getCurrentWorkingDirectory().getChildFile ("build/replay/cpu")
                                  .getChildFile (voiceName + (options.realtimePace ? "-realtime" : "-offline"));
    if (! outDir.createDirectory())
    {
        std::fprintf (stderr, "error: cannot create %s\n", outDir.getFullPathName().toRawUTF8());
        return exitFailure;
    }

    PacingGuard pacing;
    if (options.realtimePace)
        pacing.begin();

    const auto machine = machineText (options, sampleRate, options.seconds, pacing.description, commandLine);
    std::printf ("Stolon replay harness - CPU matrix (VST3 code path)\n");
    announceMachine (machine);
    std::printf ("voice        : %s, %.1f s per run\n", voiceDescription.toRawUTF8(),
                 static_cast<double> (baseVoice.size()) / sampleRate);
    std::printf ("output       : %s\n", outDir.getFullPathName().toRawUTF8());

    if (! writeTextFile (outDir.getChildFile ("cpu_machine.txt"), machine))
    {
        std::fprintf (stderr, "error: failed to write cpu_machine.txt\n");
        return exitFailure;
    }

    std::string summary = cpuSummaryHeader;
    printTimingHeader (static_cast<double> (options.blockSize) / sampleRate * 1.0e6);

    for (const auto& cpu : cpuMatrixConfigs())
    {
        auto o = options;
        o.chord = cpu.notes;
        if (cpu.voices > 0)         o.voices = cpu.voices;
        if (cpu.characterType >= 0) o.characterType = cpu.characterType;
        if (cpu.character >= 0.0f)  o.character = cpu.character;
        if (cpu.highQuality >= 0)   o.highQuality = cpu.highQuality == 1;
        if (cpu.leadTune >= 0)      o.leadTune = cpu.leadTune == 1;
        if (cpu.block > 0)          o.blockSize = cpu.block;

        const auto silentVoice = cpu.input == CpuConfig::Input::silence || cpu.input == CpuConfig::Input::bandOnly;
        auto voice = baseVoice;
        padToBlock (voice, o.blockSize);
        const auto length = voice.size();
        const auto blockActive = computeBlockActive (voice, o.blockSize, level.maxWindowDb);

        std::vector<float> interferer (length, 0.0f);
        if (cpu.input == CpuConfig::Input::voiceBand || cpu.input == CpuConfig::Input::bandOnly)
        {
            // Same scaling for c10 and c11: the band sits 6 dB below the voice's active level.
            interferer = makeInterferer (InterfererType::band, length, sampleRate, o, nullptr);
            scaleTo (interferer, wholeRms (interferer), level.rms / std::pow (10.0, bandSnrDb / 20.0));
        }

        if (silentVoice)
            std::fill (voice.begin(), voice.end(), 0.0f);

        std::vector<TimedMidi> midi;
        juce::String midiDescription, error;
        if (! buildMidi (o, sampleRate, static_cast<juce::int64> (length), midi, midiDescription, error))
        {
            std::fprintf (stderr, "error: %s\n", error.toRawUTF8());
            return exitFailure;
        }

        RunConfig run;
        run.name = cpu.name;

        const TimingContext warmUp { options.realtimePace, 1, nullptr };
        runOnce (o, run, voice, interferer, blockActive, midi, sampleRate, &warmUp,
                 static_cast<size_t> (std::llround (warmUpSeconds * sampleRate)));

        std::vector<BlockTiming> timings;
        for (auto repeat = 1; repeat <= options.repeat; ++repeat)
        {
            const TimingContext context { options.realtimePace, repeat, &timings };
            runOnce (o, run, voice, interferer, blockActive, midi, sampleRate, &context);
        }

        const auto result = summariseTiming (cpu.name, timings, sampleRate, o.blockSize, options.repeat);
        if (! writeTextFile (outDir.getChildFile (cpu.name + "_timing.csv"), timingCsv (timings)))
        {
            std::fprintf (stderr, "error: failed to write %s_timing.csv\n", cpu.name.c_str());
            return exitFailure;
        }

        summary += cpuSummaryRow (result);
        printTimingRow (result);
        std::fflush (stdout);
    }

    if (! writeTextFile (outDir.getChildFile ("cpu_summary.csv"), summary))
    {
        std::fprintf (stderr, "error: failed to write cpu_summary.csv\n");
        return exitFailure;
    }

    std::printf ("\ncategories: yin = the detector ran YIN in the block; gated = it analysed a frame below %.0f dBFS;\n"
                 "plain = no analysis. Budget = block / sample rate. Only the processBlock call is timed.\n",
                 static_cast<double> (detectorRmsGateDb));
    std::printf ("done\n");
    return 0;
}

// ---------------------------------------------------------------------------
// YIN kernel benchmark
// ---------------------------------------------------------------------------
int runYinBench()
{
    using namespace voxchord;
    using Clock = std::chrono::steady_clock;
    constexpr int frameLength = 2048;
    constexpr int maxTau = 553; // 44.1 kHz: ceil(44100 / 80) + 1
    constexpr int warmUpCalls = 200;
    constexpr int timedCalls = 2000;

    // Same frame as the processor-regression kernel test ("tone220").
    std::vector<float> frame (frameLength);
    for (size_t n = 0; n < frame.size(); ++n)
    {
        auto value = 0.0;
        for (auto h = 1; h <= 8; ++h)
            value += (0.3 / h) * std::sin (juce::MathConstants<double>::twoPi * 220.0 * h * static_cast<double> (n) / 44100.0);
        frame[n] = static_cast<float> (value);
    }

    YinDifferenceFft fft;
    fft.prepare (frameLength);
    std::vector<float> difference (frameLength, 0.0f);
    volatile float sink = 0.0f;

    auto runKernel = [&] (YinKernel kernel)
    {
        switch (kernel)
        {
            case YinKernel::reference: computeYinDifferenceReference (frame.data(), frameLength, maxTau, difference.data()); break;
            case YinKernel::simd:      computeYinDifferenceSimd (frame.data(), frameLength, maxTau, difference.data()); break;
            case YinKernel::fft:       fft.compute (frame.data(), frameLength, maxTau, difference.data()); break;
        }
        sink = sink + difference[static_cast<size_t> (maxTau)];
    };

   #if JUCE_DEBUG
    std::printf ("warning: Debug build: timings are not representative\n");
   #endif
    std::printf ("YIN difference kernels: frame %d, maxTau %d (44.1 kHz), %d timed calls after %d warm-up\n",
                 frameLength, maxTau, timedCalls, warmUpCalls);
    std::printf ("cpu: %s\n\n", juce::SystemStats::getCpuModel().toRawUTF8());
    std::printf ("%-10s %10s %10s %10s %12s\n", "kernel", "median_us", "p99_us", "mean_us", "vs reference");

    auto referenceMean = 0.0;
    for (const auto kernel : { YinKernel::reference, YinKernel::simd, YinKernel::fft })
    {
        for (auto i = 0; i < warmUpCalls; ++i)
            runKernel (kernel);

        std::vector<double> times;
        times.reserve (timedCalls);
        for (auto i = 0; i < timedCalls; ++i)
        {
            const auto start = Clock::now();
            runKernel (kernel);
            times.push_back (std::chrono::duration<double, std::micro> (Clock::now() - start).count());
        }

        const auto d = describe (std::move (times));
        if (kernel == YinKernel::reference)
            referenceMean = d.mean;

        std::printf ("%-10s %10.2f %10.2f %10.2f %11.1fx\n", getYinKernelName (kernel), d.p50, d.p99, d.mean,
                     d.mean > 0.0 ? referenceMean / d.mean : 0.0);
    }

    std::printf ("\n(checksum %g)\n", static_cast<double> (sink));
    return 0;
}

// ---------------------------------------------------------------------------
// Compare mode
// ---------------------------------------------------------------------------
struct CsvTable
{
    juce::StringArray header;
    std::vector<juce::StringArray> rows;

    int column (const char* name) const { return header.indexOf (name); }
};

bool readCsv (const juce::File& file, CsvTable& table)
{
    juce::StringArray lines;
    file.readLines (lines);
    if (lines.isEmpty())
        return false;

    table.header = juce::StringArray::fromTokens (lines[0], ",", "");
    for (auto i = 1; i < lines.size(); ++i)
        if (lines[i].trim().isNotEmpty())
            table.rows.push_back (juce::StringArray::fromTokens (lines[i], ",", ""));
    return true;
}

bool readWavBuffer (const juce::File& file, juce::AudioBuffer<float>& buffer)
{
    auto stream = file.createInputStream();
    if (stream == nullptr)
        return false;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (stream.release(), true));
    if (reader == nullptr || reader->lengthInSamples > std::numeric_limits<int>::max() / 2)
        return false;

    const auto length = static_cast<int> (reader->lengthInSamples);
    buffer.setSize (static_cast<int> (reader->numChannels), length);
    return reader->read (&buffer, 0, length, 0, true, true);
}

struct CompareRow
{
    std::string name;
    size_t rows = 0;
    bool rowsMismatch = false;
    bool csvIdentical = false;
    std::optional<size_t> voicedMismatch, gateMismatch, hcMismatch, rawOver1c;
    std::optional<double> rawMaxCents, drivenMaxCents;
    std::string inputIdentical = "-";
    std::string wavIdentical = "-";
    std::string wavMaxAbs = "-";
    std::string wavDiffDb = "-";
};

std::optional<size_t> countMismatch (const CsvTable& a, const CsvTable& b, const char* column, size_t rows)
{
    const auto ca = a.column (column);
    const auto cb = b.column (column);
    if (ca < 0 || cb < 0)
        return {};

    size_t count = 0;
    for (size_t r = 0; r < rows; ++r)
        count += a.rows[r][ca].getIntValue() != b.rows[r][cb].getIntValue() ? 1 : 0;
    return count;
}

// Largest pitch difference in cents over rows where both sides report a pitch;
// optionally counts rows above one cent.
std::optional<double> maxCentsDifference (const CsvTable& a, const CsvTable& b, const char* column, size_t rows,
                                          size_t* rowsOverOneCent)
{
    const auto ca = a.column (column);
    const auto cb = b.column (column);
    if (ca < 0 || cb < 0)
        return {};

    auto maximum = 0.0;
    size_t over = 0;
    for (size_t r = 0; r < rows; ++r)
    {
        const auto x = a.rows[r][ca].getDoubleValue();
        const auto y = b.rows[r][cb].getDoubleValue();
        if (x <= 0.0 || y <= 0.0)
            continue;
        const auto difference = std::abs (1200.0 * std::log2 (y / x));
        maximum = std::max (maximum, difference);
        over += difference > 1.0 ? 1 : 0;
    }

    if (rowsOverOneCent != nullptr)
        *rowsOverOneCent = over;
    return maximum;
}

CompareRow compareRun (const juce::File& dirA, const juce::File& dirB, const juce::String& name)
{
    CompareRow row;
    row.name = name.toStdString();

    const auto csvA = dirA.getChildFile (name + ".csv");
    const auto csvB = dirB.getChildFile (name + ".csv");
    row.csvIdentical = csvA.hasIdenticalContentTo (csvB);

    CsvTable a, b;
    if (readCsv (csvA, a) && readCsv (csvB, b))
    {
        row.rows = std::min (a.rows.size(), b.rows.size());
        row.rowsMismatch = a.rows.size() != b.rows.size();

        // Guard against short rows before indexing columns.
        const auto width = std::min (a.header.size(), b.header.size());
        for (size_t r = 0; r < row.rows; ++r)
            if (a.rows[r].size() < width || b.rows[r].size() < width)
                row.rows = r;

        row.voicedMismatch = countMismatch (a, b, "voiced", row.rows);
        row.gateMismatch = countMismatch (a, b, "gate", row.rows);
        row.hcMismatch = countMismatch (a, b, "hc_mode", row.rows);
        size_t over = 0;
        row.rawMaxCents = maxCentsDifference (a, b, "raw_hz", row.rows, &over);
        if (row.rawMaxCents.has_value())
            row.rawOver1c = over;
        row.drivenMaxCents = maxCentsDifference (a, b, "driven_hz", row.rows, nullptr);
    }

    const auto inA = dirA.getChildFile (name + "_in.wav");
    const auto inB = dirB.getChildFile (name + "_in.wav");
    if (inA.existsAsFile() && inB.existsAsFile())
        row.inputIdentical = inA.hasIdenticalContentTo (inB) ? "yes" : "INPUT DIFFERS";

    const auto wavA = dirA.getChildFile (name + ".wav");
    const auto wavB = dirB.getChildFile (name + ".wav");
    if (wavA.existsAsFile() && wavB.existsAsFile())
    {
        if (wavA.hasIdenticalContentTo (wavB))
        {
            row.wavIdentical = "yes";
            row.wavMaxAbs = "0";
            row.wavDiffDb = "identical";
        }
        else
        {
            row.wavIdentical = "no";
            juce::AudioBuffer<float> x, y;
            if (! readWavBuffer (wavA, x) || ! readWavBuffer (wavB, y))
            {
                row.wavDiffDb = "unreadable";
            }
            else if (x.getNumChannels() != y.getNumChannels() || x.getNumSamples() != y.getNumSamples())
            {
                row.wavDiffDb = "shape differs";
            }
            else
            {
                auto maxAbs = 0.0;
                auto diffEnergy = 0.0;
                auto refEnergy = 0.0;
                for (auto channel = 0; channel < x.getNumChannels(); ++channel)
                {
                    for (auto i = 0; i < x.getNumSamples(); ++i)
                    {
                        const double p = x.getSample (channel, i);
                        const double q = y.getSample (channel, i);
                        maxAbs = std::max (maxAbs, std::abs (q - p));
                        diffEnergy += (q - p) * (q - p);
                        refEnergy += p * p;
                    }
                }

                char text[32];
                std::snprintf (text, sizeof (text), "%.3g", maxAbs);
                row.wavMaxAbs = text;
                if (diffEnergy <= 0.0)
                    row.wavDiffDb = "identical";
                else if (refEnergy <= 0.0)
                    row.wavDiffDb = "reference silent";
                else
                {
                    std::snprintf (text, sizeof (text), "%.1f", 10.0 * std::log10 (diffEnergy / refEnergy));
                    row.wavDiffDb = text;
                }
            }
        }
    }

    return row;
}

int runCompare (const Options& options)
{
    const auto dirA = resolvePath (options.compareA);
    const auto dirB = resolvePath (options.compareB);

    for (const auto& dir : { dirA, dirB })
    {
        if (! dir.isDirectory())
        {
            std::fprintf (stderr, "error: folder not found: %s\n", dir.getFullPathName().toRawUTF8());
            return exitFailure;
        }
    }

    auto files = dirA.findChildFiles (juce::File::findFiles, false, "*.csv");
    std::sort (files.begin(), files.end(),
               [] (const juce::File& x, const juce::File& y) { return x.getFileName() < y.getFileName(); });

    auto optionalCount = [] (const std::optional<size_t>& value)
    {
        return value.has_value() ? std::to_string (*value) : std::string ("-");
    };
    auto optionalCents = [] (const std::optional<double>& value)
    {
        if (! value.has_value())
            return std::string ("-");
        char text[32];
        std::snprintf (text, sizeof (text), "%.4f", *value);
        return std::string (text);
    };

    std::printf ("compare A: %s\n        B: %s\n", dirA.getFullPathName().toRawUTF8(), dirB.getFullPathName().toRawUTF8());
    std::printf ("\n%-28s %6s %4s %5s %6s %6s %6s %10s %6s %10s %13s %5s %10s %10s\n",
                 "name", "rows", "rowN", "csvId", "voicMm", "gateMm", "hcMm", "rawMaxC", "raw>1c", "drvMaxC",
                 "inputId", "wavId", "wavMaxAbs", "wavDiffDb");

    std::string csv = "name,rows,rows_mismatch,csv_identical,voiced_mismatch,gate_mismatch,hc_mismatch,raw_max_dcents,"
                      "raw_over1c_rows,driven_max_dcents,input_identical,wav_identical,wav_max_abs_diff,wav_diff_db\n";
    auto compared = 0;
    juce::StringArray missing;

    for (const auto& file : files)
    {
        const auto fileName = file.getFileName();
        if (fileName == "summary.csv" || fileName == "cpu_summary.csv"
            || fileName.startsWith ("compare_") || fileName.endsWith ("_timing.csv")
            || fileName.endsWith ("_frames.csv"))
            continue;

        if (! dirB.getChildFile (fileName).existsAsFile())
        {
            missing.add (fileName);
            continue;
        }

        const auto row = compareRun (dirA, dirB, file.getFileNameWithoutExtension());
        ++compared;

        std::printf ("%-28s %6zu %4s %5s %6s %6s %6s %10s %6s %10s %13s %5s %10s %10s\n",
                     row.name.c_str(), row.rows, row.rowsMismatch ? "DIFF" : "ok", row.csvIdentical ? "yes" : "no",
                     optionalCount (row.voicedMismatch).c_str(), optionalCount (row.gateMismatch).c_str(),
                     optionalCount (row.hcMismatch).c_str(), optionalCents (row.rawMaxCents).c_str(),
                     optionalCount (row.rawOver1c).c_str(), optionalCents (row.drivenMaxCents).c_str(),
                     row.inputIdentical.c_str(), row.wavIdentical.c_str(), row.wavMaxAbs.c_str(), row.wavDiffDb.c_str());

        csv += row.name + "," + std::to_string (row.rows) + "," + (row.rowsMismatch ? "1" : "0") + ","
             + (row.csvIdentical ? "1" : "0") + "," + optionalCount (row.voicedMismatch) + ","
             + optionalCount (row.gateMismatch) + "," + optionalCount (row.hcMismatch) + ","
             + optionalCents (row.rawMaxCents) + "," + optionalCount (row.rawOver1c) + ","
             + optionalCents (row.drivenMaxCents) + "," + row.inputIdentical + "," + row.wavIdentical + ","
             + row.wavMaxAbs + "," + row.wavDiffDb + "\n";
    }

    for (const auto& name : missing)
        std::printf ("not in B: %s\n", name.toRawUTF8());

    const auto summaryA = dirA.getChildFile ("summary.csv");
    const auto summaryB = dirB.getChildFile ("summary.csv");
    if (summaryA.existsAsFile() && summaryB.existsAsFile())
        std::printf ("summary.csv identical: %s\n", summaryA.hasIdenticalContentTo (summaryB) ? "yes" : "no");

    if (compared == 0)
    {
        std::fprintf (stderr, "error: nothing to compare\n");
        return exitFailure;
    }

    const auto report = dirB.getChildFile ("compare_vs_" + dirA.getFileName() + ".csv");
    if (! writeTextFile (report, csv))
    {
        std::fprintf (stderr, "error: failed to write %s\n", report.getFullPathName().toRawUTF8());
        return exitFailure;
    }

    std::printf ("compared %d run(s); report: %s\n", compared, report.getFullPathName().toRawUTF8());
    return 0;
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

    // Mode checks ------------------------------------------------------------
    // Test settings; every processor reads them in prepareToPlay().
    if (options.yinKernel.has_value())
        engineTestSettings.detector.yinKernel = *options.yinKernel;
    if (options.gateMode.has_value())
        engineTestSettings.detector.gateMode = *options.gateMode;
    if (options.harmonicCorrection.has_value())
        engineTestSettings.detector.harmonicCorrection = *options.harmonicCorrection;
    if (options.leadNoteHysteresisCents.has_value())
        engineTestSettings.leadNoteHysteresisCents = juce::jlimit (0.0f, 50.0f, *options.leadNoteHysteresisCents);

    if (options.periodRule.has_value())
        engineTestSettings.detector.periodRule = *options.periodRule;
    if (options.whitening.has_value())
        engineTestSettings.detector.whitening = *options.whitening;
    if (options.psolaMarks.has_value())
        engineTestSettings.psolaMarkRule = *options.psolaMarks;
    if (options.psolaRight.has_value())
        engineTestSettings.psolaRightHalfWidthFactor = *options.psolaRight;

    // Oracle pitch track; kept alive until main() returns.
    static std::vector<float> pitchTrack;
    static std::vector<signed char> voicedTrack;

    if (options.pitchTrackPath.isNotEmpty())
    {
        const juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (options.pitchTrackPath));

        if (! file.existsAsFile())
            return usageError ("--pitch-track file not found: " + file.getFullPathName());

        juce::StringArray lines;
        file.readLines (lines);

        auto hasVoicing = false;

        for (const auto& line : lines)
        {
            if (line.trim().isEmpty())
                continue;

            const auto fields = juce::StringArray::fromTokens (line, ",", "");
            pitchTrack.push_back (fields[0].trim().getFloatValue());
            const auto voiced = fields.size() > 1 ? fields[1].trim().getIntValue() : -1;
            voicedTrack.push_back (static_cast<signed char> (juce::jlimit (-1, 1, voiced)));
            hasVoicing = hasVoicing || voiced >= 0;
        }

        engineTestSettings.pitchOverrideHz = pitchTrack.data();
        engineTestSettings.pitchOverrideVoiced = hasVoicing ? voicedTrack.data() : nullptr;
        engineTestSettings.pitchOverrideCount = static_cast<int> (pitchTrack.size());
        engineTestSettings.pitchOverrideHopSamples = options.blockSize;
        std::printf ("oracle pitch track: %d values%s, one per %d-sample block\n",
                     static_cast<int> (pitchTrack.size()), hasVoicing ? " with voicing" : "", options.blockSize);
    }

    // Detector frame diagnostics (directions/2026-12-03-detector-dip-logging.md).
    {
        const auto probeSources = (options.probeTrackPath.isNotEmpty() ? 1 : 0) + (options.probeHz.has_value() ? 1 : 0)
                                + (options.probeFromClean ? 1 : 0);
        if (probeSources > 1)
            return usageError ("use only one of --probe-track, --probe-hz and --probe-from-clean");
        if (probeSources > 0 && ! options.logFrames)
            return usageError ("--probe-track / --probe-hz / --probe-from-clean need --log-frames");
        if (options.voiceSynth.isNotEmpty() && options.voicePath.isNotEmpty())
            return usageError ("--voice-synth and --voice cannot be used together");
        if (options.logFrames && (options.matrix || options.cpuMatrix))
            return usageError ("--log-frames cannot be combined with --matrix or --cpu-matrix");
    }

    // Probe table; kept alive until main() returns. The clean run's probes come from
    // --probe-track or --probe-hz; --probe-from-clean rebuilds it for the run with interference.
    static std::vector<float> probeTrack;

    if (options.logFrames)
    {
        engineTestSettings.detector.frameLogging = true;

        if (options.probeTrackPath.isNotEmpty())
        {
            const auto file = resolvePath (options.probeTrackPath);
            if (! file.existsAsFile())
                return usageError ("--probe-track file not found: " + file.getFullPathName());

            juce::StringArray lines;
            file.readLines (lines);
            for (const auto& line : lines)
                if (line.trim().isNotEmpty())
                    probeTrack.push_back (juce::StringArray::fromTokens (line, ",", "")[0].trim().getFloatValue());

            setDipProbeTrack (probeTrack.data(), static_cast<int> (probeTrack.size()), options.blockSize);
            std::printf ("probe track: %d values, one per %d-sample block\n",
                         static_cast<int> (probeTrack.size()), options.blockSize);
        }
    }

    if (options.benchYin)
        return runYinBench();

    if (options.compare)
    {
        if (options.matrix || options.cpuMatrix)
            return usageError ("--compare cannot be combined with --matrix or --cpu-matrix");
        return runCompare (options);
    }

    if (options.matrix && options.cpuMatrix)
        return usageError ("--matrix and --cpu-matrix cannot be used together");

    if (options.cpuMatrix && (options.midiPath.isNotEmpty() || options.chordGiven))
        return usageError ("--cpu-matrix uses fixed chords; --midi and --chord are not allowed");

    if (options.realtimePace)
    {
        if (! replay::isRealtimePacingSupported())
            return usageError ("--pace realtime is only supported on Windows");
        options.timing = true;
    }

    if (options.cpuMatrix)
    {
        options.timing = true;
        if (options.seconds < 0.0)
            options.seconds = cpuMatrixDefaultSeconds;
        if (options.repeat == 0)
            options.repeat = options.realtimePace ? 1 : 3;
    }

    if (options.repeat == 0)
        options.repeat = 1;

    const auto commandLine = joinCommandLine (argc, argv);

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
    else if (options.voiceSynth.isNotEmpty())
    {
        using namespace voxchord::testsignals;
        const auto vowelName = options.voiceSynth.upToFirstOccurrenceOf (":", false, false).trim();
        const auto f0 = options.voiceSynth.fromFirstOccurrenceOf (":", false, false).trim().getDoubleValue();
        const auto& vowel = vowelName == "i" ? vowelI : vowelName == "u" ? vowelU : vowelA;
        const auto seconds = options.lengthSeconds > 0.0 ? options.lengthSeconds : 2.0;
        const auto samples = static_cast<int> (std::llround (seconds * syntheticSampleRate));

        voice.samples = makeVowel (f0, vowel, samples, syntheticSampleRate, 0.1);
        voice.sampleRate = syntheticSampleRate;
        voiceName = "synth_" + vowelName + "_" + juce::String (f0, 2).replaceCharacter ('.', 'p');
        voiceDescription = "synthetic vowel " + vowelName + " at " + juce::String (f0, 2) + " Hz, "
                         + juce::String (seconds, 2) + " s (regression-test generator)";
    }
    else
    {
        voice = makeSyntheticVoice();
        voiceDescription = "synthetic (7 notes, 1.0 s rest after the 4th)";
    }

    const auto sampleRate = voice.sampleRate;
    const auto block = options.blockSize;

    if (options.logFrames && options.probeHz.has_value())
    {
        // Enough entries for the whole run, including the trailing silence.
        const auto baseSamples = std::max (voice.samples.size(),
                                           options.seconds > 0.0 ? static_cast<size_t> (std::llround (options.seconds * sampleRate)) : size_t { 0 });
        const auto blocks = (baseSamples + static_cast<size_t> (std::llround (trailingSilenceSeconds * sampleRate)))
                              / static_cast<size_t> (block) + 2;
        probeTrack.assign (blocks, static_cast<float> (*options.probeHz));
        setDipProbeTrack (probeTrack.data(), static_cast<int> (probeTrack.size()), block);
        std::printf ("probe: constant %.2f Hz\n", *options.probeHz);
    }

    if (options.seconds > 0.0)
    {
        loopTo (voice.samples, static_cast<size_t> (std::llround (options.seconds * sampleRate)));
        voiceDescription << ", looped to " << juce::String (options.seconds, 1) << " s";
    }

    voice.samples.resize (voice.samples.size() + static_cast<size_t> (std::llround (trailingSilenceSeconds * sampleRate)), 0.0f);

    if (options.cpuMatrix)
        return runCpuMatrix (options, voice.samples, sampleRate, voiceName, voiceDescription, commandLine);

    padToBlock (voice.samples, block);

    const auto length = voice.samples.size();
    const auto level = measureActiveLevel (voice.samples, sampleRate);
    if (level.maxWindowDb <= -199.0)
        return usageError ("the voice is silent");

    // Per-block voice activity from the clean voice.
    const auto blockActive = computeBlockActive (voice.samples, block, level.maxWindowDb);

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
        config.bassRatio = options.bassRatio;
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
                 "inputGain %.1f dB, output %.1f dB, leadTune %s (note hysteresis %.0f c)\n",
                 options.voices, options.highQuality ? "on" : "off", static_cast<double> (options.dryWet),
                 characterNames[options.characterType], static_cast<double> (options.character),
                 static_cast<double> (options.spread), static_cast<double> (options.glide),
                 static_cast<double> (options.inputGainDb), static_cast<double> (options.outputDb),
                 options.leadTune ? "on" : "off", static_cast<double> (engineTestSettings.leadNoteHysteresisCents));
    std::printf ("yinKernel  : %s%s\n", voxchord::getYinKernelName (engineTestSettings.detector.yinKernel),
                 options.yinKernel.has_value() ? "" : " (plugin default)");
    std::printf ("detector   : gate %s, harmonic correction %s, period rule %s, whitening %s\n",
                 voxchord::getDetectorGateModeName (engineTestSettings.detector.gateMode),
                 engineTestSettings.detector.harmonicCorrection ? "on" : "off",
                 periodRuleDescription().c_str(), whiteningDescription().c_str());
    std::printf ("psolaMarks : %s%s\n", voxchord::getPsolaMarkRuleName (engineTestSettings.psolaMarkRule),
                 options.psolaMarks.has_value() ? "" : " (plugin default)");
    if (options.psolaRight.has_value())
        std::printf ("psolaRight : %.3f (right half / left half)\n", *options.psolaRight);
    std::printf ("voice level: active RMS %.1f dBFS (50 ms windows within %.0f dB of the loudest)\n",
                 20.0 * std::log10 (std::max (level.rms, 1.0e-10)), activeRangeDb);
    std::printf ("gate       : D4 voiced gate re-derived in the harness from the pitch state after each block "
                 "(approximation of the engine's per-render gate)\n");
    if (background.has_value())
        std::printf ("background : %s\n", resolvePath (options.bgPath).getFullPathName().toRawUTF8());
    std::printf ("output     : %s\n", outDir.getFullPathName().toRawUTF8());

    if (block > detectorHopSize)
        std::printf ("warning: block %d is larger than the detector hop (%d); hop-to-hop changes can be missed%s\n",
                     block, detectorHopSize, options.logFrames ? ", and --log-frames drops frames" : "");

    PacingGuard pacing;
    if (options.realtimePace)
        pacing.begin();

    if (options.timing)
    {
        const auto machine = machineText (options, sampleRate, options.seconds, pacing.description, commandLine);
        announceMachine (machine);
        if (! writeTextFile (outDir.getChildFile ("cpu_machine.txt"), machine))
        {
            std::fprintf (stderr, "error: failed to write cpu_machine.txt\n");
            return exitFailure;
        }
    }

    std::string summary = summaryHeader;
    std::string cpuSummary = cpuSummaryHeader;
    std::vector<TimingSummary> timingRows;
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

        if (config.interferer == InterfererType::followBass)
        {
            FollowBassInfo info;
            interferer = makeFollowBass (length, sampleRate, block, config.bassRatio, options.probeHz,
                                         cleanRun.has_value() ? &*cleanRun : nullptr, info);
            std::printf ("follow-bass: ratio %d, %s, tuning %+.1f cents, %d note changes, starts at %.3f s\n",
                         config.bassRatio, options.probeHz.has_value() ? "constant (--probe-hz)" : "from the clean run",
                         info.tuningCents, info.noteChanges, info.startSeconds);
        }

        // --probe-from-clean: the run with interference probes around the clean run's pitch.
        if (options.probeFromClean)
        {
            const auto isCleanConfig = config.name == "clean";

            if (isCleanConfig || ! cleanRun.has_value())
            {
                setDipProbeTrack (nullptr, 0, block);
            }
            else
            {
                probeTrack.assign (cleanRun->blocks.size(), 0.0f);
                for (size_t b = 0; b < cleanRun->blocks.size(); ++b)
                    if (isValidOracleBlock (cleanRun->blocks[b].state))
                        probeTrack[b] = cleanRun->blocks[b].state.diagnostics.rawPitchHz;
                setDipProbeTrack (probeTrack.data(), static_cast<int> (probeTrack.size()), block);
            }
        }

        if (config.interferer != InterfererType::none)
        {
            const auto current = config.interferer == InterfererType::bg ? measureActiveLevel (interferer, sampleRate).rms
                                                                         : wholeRms (interferer);
            scaleTo (interferer, current, level.rms / std::pow (10.0, config.snrDb / 20.0));
        }

        // Timing never touches the processor that produces the outputs: the
        // warm-up and the extra repetitions use their own instances.
        std::vector<BlockTiming> timings;
        if (options.timing)
        {
            const TimingContext warmUp { options.realtimePace, 1, nullptr };
            runOnce (options, config, voice.samples, interferer, blockActive, midi, sampleRate, &warmUp,
                     static_cast<size_t> (std::llround (warmUpSeconds * sampleRate)));
        }

        const TimingContext firstTimed { options.realtimePace, 1, &timings };
        auto run = runOnce (options, config, voice.samples, interferer, blockActive, midi, sampleRate,
                            options.timing ? &firstTimed : nullptr);

        if (options.timing)
        {
            for (auto repeat = 2; repeat <= options.repeat; ++repeat)
            {
                const TimingContext context { options.realtimePace, repeat, &timings };
                runOnce (options, config, voice.samples, interferer, blockActive, midi, sampleRate, &context);
            }

            if (! writeTextFile (outDir.getChildFile (config.name + "_timing.csv"), timingCsv (timings)))
            {
                std::fprintf (stderr, "error: failed to write %s_timing.csv\n", config.name.c_str());
                return exitFailure;
            }

            timingRows.push_back (summariseTiming (config.name, timings, sampleRate, block, options.repeat));
            cpuSummary += cpuSummaryRow (timingRows.back());
        }

        const auto isClean = config.name == "clean";
        const auto metrics = computeMetrics (run, isClean || ! cleanRun.has_value() ? nullptr : &*cleanRun,
                                             block, sampleRate);

        const auto wavOk = writeWav (outDir.getChildFile (config.name + ".wav"),
                                     { run.outLeft.data(), run.outRight.data() }, static_cast<int> (length), sampleRate)
                        && writeWav (outDir.getChildFile (config.name + "_in.wav"),
                                     { run.input.data() }, static_cast<int> (length), sampleRate);
        auto csvOk = writeTextFile (outDir.getChildFile (config.name + ".csv"), traceCsv (run));

        if (options.logFrames)
        {
            csvOk = csvOk && writeTextFile (outDir.getChildFile (config.name + "_frames.csv"), framesCsv (run));
            std::printf ("frames     : %s %zu analysis frames%s\n", config.name.c_str(), run.frames.size(),
                         run.framesMissed > 0 ? (" (" + std::to_string (run.framesMissed) + " missed: block > hop)").c_str() : "");
        }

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

    if (options.timing)
    {
        if (! writeTextFile (outDir.getChildFile ("cpu_summary.csv"), cpuSummary))
        {
            std::fprintf (stderr, "error: failed to write cpu_summary.csv\n");
            return exitFailure;
        }

        printTimingHeader (static_cast<double> (block) / sampleRate * 1.0e6);
        for (const auto& row : timingRows)
            printTimingRow (row);
    }

    std::printf ("done\n");
    return 0;
}
