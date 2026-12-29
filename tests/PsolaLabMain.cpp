// PSOLA lab: runs PsolaShifter alone on synthetic vowels and measures the output for each
// window right-half factor (axis A of directions/2026-12-14-hr-experiment-handoff.md).
//
// The shifter gets the exact input f0 every block, so detection errors do not enter.
// Metrics are taken on the last second of each run, after the AGC (250 ms) has settled:
//   rmsDb  output RMS relative to the input RMS (the AGC aims at 0 dB)
//   hnrDb  autocorrelation HNR at the output period, rho / (1 - rho)
//   amPct  standard deviation / mean of the RMS of consecutive output periods
//   lfDb   energy below half the output f0, relative to the total (Hann window, 1 Hz bins)
//   gapPct share of 1 ms windows more than 20 dB below the loud end of the second
//   envDb  RMS deviation (dB) of the output harmonics from the input's spectral envelope, up to 4 kHz and
//          within 30 dB of its peak
//          (formant preservation; steady vowels only)
//   nsPerSample  time inside processBlock per input sample (one voice)
//
// With --wav <dir> it skips the metrics and writes listening files instead: the input and the
// -7 / -12 semitone outputs of vowel a (steady and with vibrato) at 147 and 220 Hz, per factor,
// plus the same vowels synthesized directly at 73.5 and 110 Hz as the exact octave-down reference.
//
// usage: VoxChordPsolaLab [--csv <file>] [--factors 0.5,0.75,1.0] [--wav <dir>]

#include "DSP/Shifter/PsolaShifter.h"
#include "SyntheticSignals.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace
{
using voxchord::PsolaShifter;
namespace ts = voxchord::testsignals;

constexpr double sampleRate = 44100.0;
constexpr int blockSize = 128;
constexpr int runLength = static_cast<int> (2.6 * sampleRate);
constexpr int analysisLength = static_cast<int> (1.0 * sampleRate);
constexpr int analysisStart = runLength - analysisLength - static_cast<int> (0.05 * sampleRate);
constexpr double pi = 3.14159265358979323846;

struct Input
{
    std::string name;
    double f0;
    bool vibrato;
    std::vector<float> samples;
    std::vector<double> f0Track; // per sample
};

// Vowel with 5 Hz vibrato of +-depthCents. Harmonic amplitudes follow the formants at the nominal f0
Input makeVibratoVowel (const std::string& name, double f0, const ts::Vowel& vowel, double depthCents)
{
    Input input { name, f0, true, {}, std::vector<double> (static_cast<size_t> (runLength)) };
    std::vector<double> gains;

    for (int k = 1; k * f0 < 5000.0; ++k)
    {
        const auto f = k * f0;
        auto gain = 1.0 / k;
        for (const auto& formant : vowel)
        {
            const auto x = f / formant.hz;
            gain /= std::sqrt ((1.0 - x * x) * (1.0 - x * x)
                               + std::pow (f * formant.bandwidthHz / (formant.hz * formant.hz), 2.0));
        }
        gains.push_back (gain);
    }

    std::vector<double> signal (static_cast<size_t> (runLength), 0.0);
    auto phase = 0.0;

    for (int i = 0; i < runLength; ++i)
    {
        const auto t = i / sampleRate;
        const auto instantF0 = f0 * std::exp2 (depthCents * std::sin (2.0 * pi * 5.0 * t) / 1200.0);
        input.f0Track[static_cast<size_t> (i)] = instantF0;
        phase += 2.0 * pi * instantF0 / sampleRate;

        auto value = 0.0;
        for (size_t k = 0; k < gains.size(); ++k)
            value += gains[k] * std::sin (static_cast<double> (k + 1) * phase);
        signal[static_cast<size_t> (i)] = value;
    }

    input.samples = ts::normalisedRms (std::move (signal), 0.1);
    return input;
}

Input makeSteadyVowel (const std::string& name, double f0, const ts::Vowel& vowel)
{
    Input input { name, f0, false, ts::makeVowel (f0, vowel, runLength, sampleRate, 0.1),
                  std::vector<double> (static_cast<size_t> (runLength), f0) };
    return input;
}

double rms (const float* x, int n)
{
    auto energy = 0.0;
    for (int i = 0; i < n; ++i)
        energy += static_cast<double> (x[i]) * x[i];
    return std::sqrt (energy / std::max (n, 1));
}

// Largest normalized autocorrelation for lags within +-tolerance of the period
double hnrDb (const float* x, int n, double period, double tolerance)
{
    const auto low = std::max (1, static_cast<int> (std::floor (period * (1.0 - tolerance))));
    const auto high = static_cast<int> (std::ceil (period * (1.0 + tolerance)));
    auto best = -1.0;

    for (int lag = low; lag <= high; ++lag)
    {
        auto cross = 0.0, e0 = 0.0, e1 = 0.0;
        for (int i = 0; i + lag < n; ++i)
        {
            cross += static_cast<double> (x[i]) * x[i + lag];
            e0 += static_cast<double> (x[i]) * x[i];
            e1 += static_cast<double> (x[i + lag]) * x[i + lag];
        }
        if (e0 > 0.0 && e1 > 0.0)
            best = std::max (best, cross / std::sqrt (e0 * e1));
    }

    best = std::clamp (best, 1.0e-6, 1.0 - 1.0e-6);
    return 10.0 * std::log10 (best / (1.0 - best));
}

double amPercent (const float* x, int n, double period)
{
    const auto length = std::max (2, static_cast<int> (std::lround (period)));
    std::vector<double> values;

    for (int start = 0; start + length <= n; start += length)
        values.push_back (rms (x + start, length));

    if (values.size() < 2)
        return 0.0;

    auto mean = 0.0;
    for (const auto v : values)
        mean += v;
    mean /= static_cast<double> (values.size());

    auto variance = 0.0;
    for (const auto v : values)
        variance += (v - mean) * (v - mean);
    variance /= static_cast<double> (values.size());

    return mean > 0.0 ? 100.0 * std::sqrt (variance) / mean : 0.0;
}

// Energy from 5 Hz up to cutoffHz relative to the whole windowed segment (1 Hz bins when n = sampleRate)
double lowFrequencyDb (const float* x, int n, double cutoffHz)
{
    std::vector<double> windowed (static_cast<size_t> (n));
    auto total = 0.0;

    for (int i = 0; i < n; ++i)
    {
        const auto w = 0.5 - 0.5 * std::cos (2.0 * pi * i / (n - 1));
        windowed[static_cast<size_t> (i)] = w * x[i];
        total += windowed[static_cast<size_t> (i)] * windowed[static_cast<size_t> (i)];
    }

    const auto binHz = sampleRate / n;
    auto low = 0.0;

    for (int k = static_cast<int> (std::ceil (5.0 / binHz)); k * binHz < cutoffHz; ++k)
    {
        // Goertzel for bin k
        const auto coefficient = 2.0 * std::cos (2.0 * pi * k / n);
        auto s1 = 0.0, s2 = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const auto s = windowed[static_cast<size_t> (i)] + coefficient * s1 - s2;
            s2 = s1;
            s1 = s;
        }
        const auto power = s1 * s1 + s2 * s2 - coefficient * s1 * s2;
        low += 2.0 * power / n; // one-sided, Parseval for the N-point DFT
    }

    return 10.0 * std::log10 (std::max (low, 1.0e-20) / std::max (total, 1.0e-20));
}

double gapPercent (const float* x, int n)
{
    const auto length = static_cast<int> (0.001 * sampleRate);
    std::vector<double> values;

    for (int start = 0; start + length <= n; start += length)
        values.push_back (rms (x + start, length));

    if (values.empty())
        return 0.0;

    auto sorted = values;
    std::sort (sorted.begin(), sorted.end());
    const auto loud = sorted[static_cast<size_t> (0.95 * static_cast<double> (sorted.size() - 1))];
    const auto threshold = loud * 0.1; // -20 dB

    const auto quiet = std::count_if (values.begin(), values.end(), [threshold] (double v) { return v < threshold; });
    return 100.0 * static_cast<double> (quiet) / static_cast<double> (values.size());
}

// Hann-windowed amplitude (dB) of the component at hz
double toneDb (const float* x, int n, double hz)
{
    const auto coefficient = 2.0 * std::cos (2.0 * pi * hz / sampleRate);
    auto s1 = 0.0, s2 = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const auto w = 0.5 - 0.5 * std::cos (2.0 * pi * i / (n - 1));
        const auto s = w * x[i] + coefficient * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    const auto power = s1 * s1 + s2 * s2 - coefficient * s1 * s2;
    return 10.0 * std::log10 (std::max (power, 1.0e-30));
}

// How far the output harmonics stray from the input's spectral envelope (formants and tilt), in dB.
// The envelope is the input harmonic levels, interpolated linearly over frequency.
// The level difference is removed (mean over harmonics), the rest is the RMS deviation. Up to 4 kHz,
// harmonics within 30 dB of the envelope peak
double envelopeDeviationDb (const float* in, const float* out, int n, double f0In, double f0Out)
{
    std::vector<double> envHz, envDb;
    for (int k = 1; k * f0In < 4500.0; ++k)
    {
        envHz.push_back (k * f0In);
        envDb.push_back (toneDb (in, n, k * f0In));
    }

    auto envelopeAt = [&] (double hz)
    {
        if (hz <= envHz.front()) return envDb.front();
        if (hz >= envHz.back()) return envDb.back();
        const auto k = static_cast<size_t> (std::upper_bound (envHz.begin(), envHz.end(), hz) - envHz.begin());
        const auto t = (hz - envHz[k - 1]) / (envHz[k] - envHz[k - 1]);
        return envDb[k - 1] + t * (envDb[k] - envDb[k - 1]);
    };

    // Only harmonics where the envelope is within 30 dB of its peak, so that very weak partials do not dominate
    const auto peakDb = *std::max_element (envDb.begin(), envDb.end());
    std::vector<double> differences;
    for (int m = 1; m * f0Out < 4000.0; ++m)
        if (envelopeAt (m * f0Out) >= peakDb - 30.0)
            differences.push_back (toneDb (out, n, m * f0Out) - envelopeAt (m * f0Out));

    if (differences.empty())
        return 0.0;

    auto mean = 0.0;
    for (const auto d : differences) mean += d;
    mean /= static_cast<double> (differences.size());

    auto sum = 0.0;
    for (const auto d : differences) sum += (d - mean) * (d - mean);
    return std::sqrt (sum / static_cast<double> (differences.size()));
}

int latencyFor (double factor)
{
    // Same formula as PsolaShifter::prepare
    const auto maxPeriod = sampleRate / static_cast<double> (90.0f);
    const auto left = static_cast<int> (std::ceil (maxPeriod));
    return left + static_cast<int> (std::ceil (factor * left)) + static_cast<int> (std::ceil (maxPeriod * 0.5)) + 64;
}

struct Result
{
    double rmsDb, hnrDb, amPct, lfDb, gapPct, envDb, nsPerSample; // envDb is NaN for the vibrato input
};

std::vector<float> render (const Input& input, double ratio, double factor, std::chrono::nanoseconds& elapsed)
{
    PsolaShifter shifter;
    shifter.prepare (sampleRate, voxchord::PsolaMarkRule::correlation, factor);
    shifter.setVoiced (true);
    shifter.setPitchRatio (static_cast<float> (ratio));

    std::vector<float> output (static_cast<size_t> (runLength), 0.0f);

    for (int start = 0; start < runLength; start += blockSize)
    {
        const auto count = std::min (blockSize, runLength - start);
        shifter.setInputPitchHz (static_cast<float> (input.f0Track[static_cast<size_t> (start)]));

        const auto t0 = std::chrono::steady_clock::now();
        shifter.processBlock (input.samples.data() + start, output.data() + start, count);
        elapsed += std::chrono::steady_clock::now() - t0;
    }

    return output;
}

Result runCase (const Input& input, double ratio, double factor)
{
    std::chrono::nanoseconds elapsed { 0 };
    const auto output = render (input, ratio, factor, elapsed);
    const auto* segment = output.data() + analysisStart;
    const auto outputF0 = input.f0 * ratio;
    const auto outputPeriod = sampleRate / outputF0;

    Result result {};
    result.rmsDb = 20.0 * std::log10 (std::max (rms (segment, analysisLength), 1.0e-12)
                                      / rms (input.samples.data() + analysisStart, analysisLength));
    result.hnrDb = hnrDb (segment, analysisLength, outputPeriod, 0.04);
    result.amPct = amPercent (segment, analysisLength, outputPeriod);
    result.lfDb = lowFrequencyDb (segment, analysisLength, 0.5 * outputF0);
    result.gapPct = gapPercent (segment, analysisLength);
    result.envDb = input.vibrato ? std::nan ("")
                                 : envelopeDeviationDb (input.samples.data() + analysisStart, segment, analysisLength, input.f0, outputF0);
    result.nsPerSample = static_cast<double> (elapsed.count()) / runLength;
    return result;
}

// Mono 32-bit float WAV
bool writeWav (const std::string& path, const std::vector<float>& samples)
{
    std::ofstream file (path, std::ios::binary);
    if (! file)
        return false;

    const auto put32 = [&file] (uint32_t v) { file.write (reinterpret_cast<const char*> (&v), 4); };
    const auto put16 = [&file] (uint16_t v) { file.write (reinterpret_cast<const char*> (&v), 2); };
    const auto dataBytes = static_cast<uint32_t> (samples.size() * sizeof (float));

    file.write ("RIFF", 4); put32 (36 + dataBytes); file.write ("WAVE", 4);
    file.write ("fmt ", 4); put32 (16); put16 (3); put16 (1);
    put32 (static_cast<uint32_t> (sampleRate)); put32 (static_cast<uint32_t> (sampleRate) * 4); put16 (4); put16 (32);
    file.write ("data", 4); put32 (dataBytes);
    file.write (reinterpret_cast<const char*> (samples.data()), dataBytes);
    return static_cast<bool> (file);
}

int writeListeningFiles (const std::string& dir, const std::vector<double>& factors)
{
    std::vector<Input> inputs;
    // 73.5 and 110 Hz are only written as the input: what an exact octave down of 147 / 220 Hz would be,
    // with the same formants (a reference, not shifted)
    for (const auto f0 : { 73.5, 110.0, 147.0, 220.0 })
    {
        inputs.push_back (makeSteadyVowel ("a", f0, ts::vowelA));
        inputs.push_back (makeVibratoVowel ("a_vib", f0, ts::vowelA, 30.0));
    }

    char name[256];
    for (const auto& input : inputs)
    {
        std::snprintf (name, sizeof (name), "%s/%s_%.0f_in.wav", dir.c_str(), input.name.c_str(), input.f0);
        if (! writeWav (name, input.samples))
        {
            std::fprintf (stderr, "cannot write %s\n", name);
            return 1;
        }

        if (input.f0 < 147.0)
            continue;

        for (const auto st : { -7, -12 })
            for (const auto factor : factors)
            {
                std::chrono::nanoseconds elapsed { 0 };
                std::snprintf (name, sizeof (name), "%s/%s_%.0f_m%d_f%.2f.wav", dir.c_str(), input.name.c_str(), input.f0, -st, factor);
                if (! writeWav (name, render (input, std::exp2 (st / 12.0), factor, elapsed)))
                {
                    std::fprintf (stderr, "cannot write %s\n", name);
                    return 1;
                }
                std::printf ("%s\n", name);
            }
    }
    return 0;
}

std::vector<double> parseList (const std::string& text)
{
    std::vector<double> values;
    size_t start = 0;
    while (start <= text.size())
    {
        const auto end = text.find (',', start);
        values.push_back (std::stod (text.substr (start, end - start)));
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    return values;
}
} // namespace

int main (int argc, char** argv)
{
    std::string csvPath, wavDir;
    std::vector<double> factors { 0.5, 0.75, 1.0 };

    for (int i = 1; i + 1 < argc; i += 2)
    {
        const std::string key = argv[i];
        if (key == "--csv")
            csvPath = argv[i + 1];
        else if (key == "--factors")
            factors = parseList (argv[i + 1]);
        else if (key == "--wav")
            wavDir = argv[i + 1];
        else
        {
            std::fprintf (stderr, "usage: VoxChordPsolaLab [--csv <file>] [--factors 0.5,0.75,1.0] [--wav <dir>]\n");
            return 2;
        }
    }

    if (! wavDir.empty())
        return writeListeningFiles (wavDir, factors);

    const std::vector<int> semitones { -14, -12, -10, -8, -7, -5, -3, 0, 5, 12 };
    const std::vector<double> f0s { 110.0, 147.0, 220.0, 294.0 };

    std::vector<Input> inputs;
    for (const auto f0 : f0s)
    {
        inputs.push_back (makeSteadyVowel ("a", f0, ts::vowelA));
        inputs.push_back (makeSteadyVowel ("u", f0, ts::vowelU));
        inputs.push_back (makeVibratoVowel ("a_vib", f0, ts::vowelA, 30.0));
    }

    std::ofstream csv;
    if (! csvPath.empty())
        csv.open (csvPath);
    if (csv.is_open())
        csv << "factor,latencySamples,input,f0,semitones,ratio,duty,rmsDb,hnrDb,amPct,lfDb,gapPct,envDb,nsPerSample\n";

    std::printf ("Stolon PSOLA lab - PsolaShifter alone, exact f0, %.0f Hz, block %d\n", sampleRate, blockSize);
    std::printf ("inputs: vowels a, u (steady) and a with 5 Hz +-30 c vibrato at f0 110/147/220/294 Hz; metrics on the last second\n\n");

    // factor -> semitones -> sums
    struct Sum { double rmsDb = 0, hnrDb = 0, amPct = 0, lfDb = 0, gapPct = 0, envDb = 0, ns = 0; int n = 0, envN = 0; };
    std::map<double, std::map<int, Sum>> sums;

    for (const auto factor : factors)
    {
        for (const auto st : semitones)
        {
            const auto ratio = std::exp2 (st / 12.0);
            const auto duty = (1.0 + factor) * ratio;

            for (const auto& input : inputs)
            {
                const auto r = runCase (input, ratio, factor);
                auto& s = sums[factor][st];
                s.rmsDb += r.rmsDb; s.hnrDb += r.hnrDb; s.amPct += r.amPct; s.lfDb += r.lfDb; s.gapPct += r.gapPct; s.ns += r.nsPerSample; ++s.n;
                if (! std::isnan (r.envDb)) { s.envDb += r.envDb; ++s.envN; }

                if (csv.is_open())
                {
                    char line[256];
                    std::snprintf (line, sizeof (line), "%.3f,%d,%s,%.0f,%d,%.4f,%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.1f\n",
                                  factor, latencyFor (factor), input.name.c_str(), input.f0, st, ratio, duty,
                                  r.rmsDb, r.hnrDb, r.amPct, r.lfDb, r.gapPct, r.envDb, r.nsPerSample);
                    csv << line;
                }
            }
        }
    }

    for (const auto factor : factors)
    {
        const auto latency = latencyFor (factor);
        std::printf ("factor %.2f  latency %d samples (%.1f ms)  gap-free down to ratio %.3f (%.1f st)\n",
                     factor, latency, 1000.0 * latency / sampleRate, 1.0 / (1.0 + factor), 12.0 * std::log2 (1.0 / (1.0 + factor)));
        std::printf ("   st   duty   rmsDb   hnrDb   amPct    lfDb  gapPct   envDb  ns/smp\n");

        for (const auto st : semitones)
        {
            const auto& s = sums[factor][st];
            const auto n = static_cast<double> (s.n);
            std::printf ("  %+3d  %5.2f  %+6.2f  %6.1f  %6.1f  %6.1f  %6.1f  %6.2f  %6.0f\n",
                         st, (1.0 + factor) * std::exp2 (st / 12.0),
                         s.rmsDb / n, s.hnrDb / n, s.amPct / n, s.lfDb / n, s.gapPct / n,
                         s.envN > 0 ? s.envDb / s.envN : 0.0, s.ns / n);
        }
        std::printf ("\n");
    }

    std::printf ("means over the 12 inputs (3 vowels x 4 f0) per row; envDb over the 8 steady vowels only\n");
    return 0;
}
