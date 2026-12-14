#include "Commands.h"

#include "Json.h"
#include "TestSignals.h"
#include "WavFile.h"

#include <cirrus/core/Chain.h>
#include <cirrus/core/Clipper.h>
#include <cirrus/core/Dither.h>
#include <cirrus/core/Limiter.h>
#include <cirrus/core/LoudnessMeter.h>
#include <cirrus/core/OversampledBlock.h>
#include <cirrus/core/TruePeakLimiter.h>
#include <cirrus/core/Version.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <numbers>
#include <sstream>
#include <stdexcept>

namespace cirrus::cli
{
namespace
{
    constexpr double negInf = -std::numeric_limits<double>::infinity();

    /** Options that take a value; anything else starting with -- is a flag. */
    const std::vector<std::string> valueOptions {
        "block-size", "weights", "tolerance-db", "rate", "seconds", "freq", "level", "channels", "seed",
        "expect", "tolerance", "ebu-dir", "json-out", "markdown-out", "format",
        "codec", "bitrate", "ceiling", "decoded", "delta", "target", "margin", "trials", "start"
    };

    double toDb (double amplitude) { return amplitude > 0.0 ? 20.0 * std::log10 (amplitude) : negInf; }

    void print (const std::string& label, double value, const char* unit)
    {
        if (std::isfinite (value))
            std::printf ("%-20s %9.2f %s\n", label.c_str(), value, unit);
        else
            std::printf ("%-20s %9s %s\n", label.c_str(), "-inf", unit);
    }

    // ---- Modules -------------------------------------------------------------------------

    /** Compares readings with a golden values file (reference/cirrus_ref/golden.py).
        Every key in the file must be present and within tolerance; null must read as -inf. */
    int checkReadings (const std::vector<std::pair<std::string, double>>& readings,
                       const std::string& goldenPath, double tolerance)
    {
        std::ifstream in (goldenPath);
        if (! in)
            throw std::runtime_error ("cannot read " + goldenPath);
        std::stringstream text;
        text << in.rdbuf();
        const auto expected = parseFlatNumbers (text.str());

        int failures = 0;
        for (const auto& [key, want] : expected)
        {
            const auto it = std::find_if (readings.begin(), readings.end(), [&] (auto& r) { return r.first == key; });
            if (it == readings.end())
            {
                std::printf ("FAIL %-20s not measured\n", key.c_str());
                ++failures;
                continue;
            }
            const double got = it->second;
            const bool ok = want.has_value() ? std::abs (got - *want) <= tolerance : std::isinf (got) && got < 0;
            if (! ok)
                ++failures;
            std::printf ("%s %-20s got %12.6f  expected %12.6f\n", ok ? "ok  " : "FAIL", key.c_str(), got,
                         want.value_or (negInf));
        }
        std::printf ("%s: %zu readings checked against %s, tolerance %g\n", failures == 0 ? "PASS" : "FAIL",
                     expected.size(), goldenPath.c_str(), tolerance);
        return failures == 0 ? exitOk : exitMismatch;
    }

    /** A core module that render can run: process one block in place, report latency. */
    struct Module
    {
        std::string description;
        std::function<int (const Audio&, int blockSize)> prepare;  // returns latency in samples
        std::function<void (float* const*, int numChannels, int numSamples)> process;
    };

    std::map<std::string, Module> makeModules()
    {
        auto chain = std::make_shared<core::Chain>();
        // The shared oversampled block with nothing inside: measures the conversion alone.
        const auto oversample = [] (core::OversamplingMode mode, const char* description)
        {
            auto block = std::make_shared<core::OversampledBlock>();
            return Module { description,
                            [block, mode] (const Audio& a, int blockSize)
                            {
                                block->prepare (a.sampleRate, blockSize, a.numChannels(), mode);
                                return block->latencySamples();
                            },
                            [block] (float* const* ch, int, int s) { block->process (ch, s, [] (float* const*, int, int) {}); } };
        };
        // The clipper at -1 dBFS inside the linear-phase block, as the delivery chain will run it.
        const auto clip = [] (double knee, const char* description)
        {
            auto block = std::make_shared<core::OversampledBlock>();
            auto clipper = std::make_shared<core::Clipper>();
            return Module { description,
                            [block, clipper, knee] (const Audio& a, int blockSize)
                            {
                                block->prepare (a.sampleRate, blockSize, a.numChannels(), core::OversamplingMode::linearPhase,
                                                core::Clipper::latencyOversampled);
                                clipper->prepare (a.numChannels());
                                clipper->setSettings ({ -1.0, knee, 0.0 });
                                return block->latencySamples();
                            },
                            [block, clipper] (float* const* ch, int, int s)
                            { block->process (ch, s, [&] (float* const* os, int c, int n) { clipper->process (os, c, n); }); } };
        };
        auto limiter = std::make_shared<core::Limiter>();
        auto truePeakLimiter = std::make_shared<core::TruePeakLimiter>();
        return {
            { "limit-tp", Module { "Delivery limiter: -1 dBTP ceiling (8x detection, safety stage), 5 ms lookahead, 40 ms release, adaptive",
                                   [truePeakLimiter] (const Audio& a, int blockSize)
                                   {
                                       truePeakLimiter->prepare (a.sampleRate, blockSize, a.numChannels());
                                       truePeakLimiter->setSettings ({});
                                       return truePeakLimiter->latencySamples();
                                   },
                                   [truePeakLimiter] (float* const* ch, int c, int s) { truePeakLimiter->process (ch, c, s); } } },
            { "limit", Module { "Sample-peak limiter: ceiling -1 dBFS, 5 ms lookahead, 40 ms release, adaptive",
                                [limiter] (const Audio& a, int)
                                {
                                    limiter->prepare (a.sampleRate, a.numChannels());
                                    limiter->setSettings ({});
                                    return limiter->latencySamples();
                                },
                                [limiter] (float* const* ch, int c, int s) { limiter->process (ch, c, s); } } },
            { "clip-hard", clip (0.0, "Hard clipper at -1 dBFS with ADAA, inside the linear-phase oversampled block") },
            { "clip-soft", clip (0.5, "Soft clipper (knee 0.5) at -1 dBFS with ADAA, inside the linear-phase oversampled block") },
            { "oversample-linear", oversample (core::OversamplingMode::linearPhase,
                                               "Oversampled block, linear phase, nothing inside (conversion only)") },
            { "oversample-iir", oversample (core::OversamplingMode::lowLatency,
                                            "Oversampled block, low latency IIR, nothing inside (conversion only)") },
            { "chain",
              { "The delivery chain with its defaults: true-peak limiter at -1 dBTP (clipper off, float output)",
                [chain] (const Audio& a, int blockSize)
                {
                    chain->prepare ({ a.sampleRate, blockSize, a.numChannels() });
                    return chain->latencySamples();
                },
                [chain] (float* const* ch, int n, int s) { chain->process (ch, n, s); } } },
        };
    }

    /** Runs a module over the whole file in blocks and removes its latency, so output aligns with input. */
    Audio runModule (Module& module, const Audio& in, int blockSize)
    {
        const int latency = module.prepare (in, blockSize);
        const int numChannels = in.numChannels();
        const int total = in.numFrames() + latency;

        Audio work = in;
        for (auto& c : work.channels)
            c.resize ((std::size_t) total, 0.0f);  // flush the latency out with silence

        std::vector<float*> ptrs ((std::size_t) numChannels);
        for (int start = 0; start < total; start += blockSize)
        {
            const int n = std::min (blockSize, total - start);
            for (int c = 0; c < numChannels; ++c)
                ptrs[(std::size_t) c] = work.channels[(std::size_t) c].data() + start;
            module.process (ptrs.data(), numChannels, n);
        }

        for (auto& c : work.channels)
            c.erase (c.begin(), c.begin() + latency);
        return work;
    }
} // namespace

// ---- Argument parsing ----------------------------------------------------------------------

Args parseArgs (const std::vector<std::string>& argv)
{
    Args args;
    for (std::size_t i = 0; i < argv.size(); ++i)
    {
        const auto& a = argv[i];
        if (a.rfind ("--", 0) == 0 && a.size() > 2)
        {
            const auto name = a.substr (2);
            const bool takesValue = std::find (valueOptions.begin(), valueOptions.end(), name) != valueOptions.end();
            if (takesValue)
            {
                if (i + 1 >= argv.size())
                    throw std::invalid_argument ("--" + name + " needs a value");
                args.options[name] = argv[++i];
            }
            else
                args.options[name] = "";
        }
        else
            args.positional.push_back (a);
    }
    return args;
}

std::string Args::get (const std::string& name, const std::string& fallback) const
{
    const auto it = options.find (name);
    return it == options.end() ? fallback : it->second;
}

double Args::number (const std::string& name, double fallback) const
{
    const auto it = options.find (name);
    if (it == options.end())
        return fallback;
    std::size_t used = 0;
    const double v = std::stod (it->second, &used);
    if (used != it->second.size())
        throw std::invalid_argument ("--" + name + " expects a number, got " + it->second);
    return v;
}

// ---- Commands ------------------------------------------------------------------------------

int modules (const Args&)
{
    for (const auto& [name, m] : makeModules())
        std::printf ("%-12s %s\n", name.c_str(), m.description.c_str());
    return exitOk;
}

int version (const Args& args)
{
    using namespace core;
    const char* channelText = channelName (channel());
    if (args.flag ("json"))
    {
        std::printf ("{\n  \"version\": \"%s\",\n  \"label\": \"%s\",\n  \"channel\": \"%s\",\n  \"features\": [",
                     versionString(), versionLabel(), channelText);
        const char* separator = "";
        for (const auto& f : featureFlags)
        {
            std::printf ("%s\n    { \"id\": \"%.*s\", \"ready_for\": \"%s\", \"enabled\": %s }", separator,
                         (int) f.id.size(), f.id.data(), channelName (f.readyFor), featureEnabled (f.id) ? "true" : "false");
            separator = ",";
        }
        std::printf ("%s]\n}\n", featureFlags.empty() ? "" : "\n  ");
        return exitOk;
    }
    std::printf ("Cirrus %s (%s channel)\n", versionLabel(), channelText);
    if (featureFlags.empty())
        std::printf ("No feature flags.\n");
    for (const auto& f : featureFlags)
        std::printf ("%-24.*s %-3s  ready for %-6s  %.*s\n", (int) f.id.size(), f.id.data(),
                     featureEnabled (f.id) ? "on" : "off", channelName (f.readyFor), (int) f.description.size(),
                     f.description.data());
    return exitOk;
}

int render (const Args& args)
{
    if (args.positional.size() != 3)
        throw std::invalid_argument ("usage: render <module> <in.wav> <out.wav> [--block-size N] "
                                     "[--format float32|pcm24|pcm16] [--noise-shaping]");

    auto all = makeModules();
    const auto it = all.find (args.positional[0]);
    if (it == all.end())
        throw std::invalid_argument ("unknown module '" + args.positional[0] + "'; run: cirrus-cli modules");

    const int blockSize = (int) args.number ("block-size", 512);
    if (blockSize < 1)
        throw std::invalid_argument ("--block-size must be at least 1");

    const auto formatName = args.get ("format", "float32");
    core::OutputFormat format;
    if (formatName == "float32")
        format = core::OutputFormat::float32;
    else if (formatName == "pcm24")
        format = core::OutputFormat::pcm24;
    else if (formatName == "pcm16")
        format = core::OutputFormat::pcm16;
    else
        throw std::invalid_argument ("--format must be float32, pcm24 or pcm16");

    const auto in = readWav (args.positional[1]);
    auto out = runModule (it->second, in, blockSize);

    // Word-length reduction, dithered, whenever the output is integer PCM (issue #21).
    const int bits = core::wordLength (format);
    if (bits > 0)
    {
        core::Dither dither;
        dither.prepare (out.sampleRate, out.numChannels());
        dither.setSettings ({ format, args.flag ("noise-shaping") });
        std::vector<float*> ptrs;
        for (auto& c : out.channels)
            ptrs.push_back (c.data());
        dither.process (ptrs.data(), out.numChannels(), out.numFrames());
    }
    writeWav (args.positional[2], out, bits > 0 ? bits : 32);
    return exitOk;
}

int measure (const Args& args)
{
    if (args.positional.size() != 1)
        throw std::invalid_argument (
            "usage: measure <in.wav> [--json] [--weights w1,w2,...] [--expect golden.json [--tolerance X]]");

    const auto audio = readWav (args.positional[0]);
    core::LoudnessMeter meter;
    meter.prepare (audio.sampleRate, audio.numChannels());

    if (args.flag ("weights"))
    {
        std::stringstream ss (args.get ("weights", ""));
        std::string item;
        for (int c = 0; std::getline (ss, item, ','); ++c)
            meter.setChannelWeight (c, std::stod (item));
    }

    std::vector<const float*> ptrs;
    for (const auto& c : audio.channels)
        ptrs.push_back (c.data());
    meter.process (ptrs.data(), audio.numFrames());

    const std::vector<std::pair<std::string, double>> readings {
        { "momentary_lufs", meter.momentary() },
        { "short_term_lufs", meter.shortTerm() },
        { "integrated_lufs", meter.integrated() },
        { "loudness_range_lu", meter.loudnessRange() },
        { "true_peak_dbtp", meter.truePeak() },
        { "sample_peak_dbfs", meter.samplePeak() },
        { "plr_db", meter.plr() },
        { "psr_db", meter.psr() },
    };

    if (args.flag ("expect"))
        return checkReadings (readings, args.get ("expect", ""), args.number ("tolerance", 0.02));

    if (args.flag ("json"))
    {
        std::cout << JsonObject {}
                         .string ("file", args.positional[0])
                         .number ("sample_rate", audio.sampleRate)
                         .integer ("channels", audio.numChannels())
                         .integer ("frames", audio.numFrames())
                         .number ("momentary_lufs", meter.momentary())
                         .number ("short_term_lufs", meter.shortTerm())
                         .number ("integrated_lufs", meter.integrated())
                         .number ("loudness_range_lu", meter.loudnessRange())
                         .number ("true_peak_dbtp", meter.truePeak())
                         .number ("sample_peak_dbfs", meter.samplePeak())
                         .number ("plr_db", meter.plr())
                         .number ("psr_db", meter.psr())
                         .str();
        return exitOk;
    }

    std::printf ("%s: %d ch, %.0f Hz, %.2f s\n", args.positional[0].c_str(), audio.numChannels(),
                 audio.sampleRate, audio.numFrames() / audio.sampleRate);
    print ("Integrated", meter.integrated(), "LUFS");
    print ("Loudness range", meter.loudnessRange(), "LU");
    print ("True peak", meter.truePeak(), "dBTP");
    print ("Sample peak", meter.samplePeak(), "dBFS");
    print ("PLR", meter.plr(), "dB");
    print ("Momentary (last)", meter.momentary(), "LUFS");
    print ("Short-term (last)", meter.shortTerm(), "LUFS");
    print ("PSR (last)", meter.psr(), "dB");
    return exitOk;
}

int compare (const Args& args)
{
    if (args.positional.size() != 2)
        throw std::invalid_argument ("usage: compare <actual.wav> <expected.wav> [--tolerance-db X] [--json]");

    const auto actual = readWav (args.positional[0]);
    const auto expected = readWav (args.positional[1]);

    // Tolerance as the largest allowed sample difference in dBFS; the default requires identical samples.
    const double toleranceDb = args.number ("tolerance-db", negInf);
    const double tolerance = std::isfinite (toleranceDb) ? std::pow (10.0, toleranceDb / 20.0) : 0.0;

    std::string shapeProblem;
    if (actual.sampleRate != expected.sampleRate)
        shapeProblem = "sample rates differ";
    else if (actual.numChannels() != expected.numChannels())
        shapeProblem = "channel counts differ";
    else if (actual.numFrames() != expected.numFrames())
        shapeProblem = "lengths differ";

    double maxDiff = 0.0, sumSq = 0.0;
    int worstChannel = -1, worstFrame = -1;
    if (shapeProblem.empty())
        for (int c = 0; c < actual.numChannels(); ++c)
            for (int i = 0; i < actual.numFrames(); ++i)
            {
                const double d = std::abs ((double) actual.channels[(std::size_t) c][(std::size_t) i]
                                           - (double) expected.channels[(std::size_t) c][(std::size_t) i]);
                // NaN must fail: treat it as an infinite difference.
                const double diff = std::isnan (d) ? std::numeric_limits<double>::infinity() : d;
                sumSq += diff * diff;
                if (diff > maxDiff)
                {
                    maxDiff = diff;
                    worstChannel = c;
                    worstFrame = i;
                }
            }

    const double samples = double (actual.numChannels()) * actual.numFrames();
    const double rmsDiff = samples > 0 ? std::sqrt (sumSq / samples) : 0.0;
    const bool pass = shapeProblem.empty() && maxDiff <= tolerance;

    if (args.flag ("json"))
    {
        JsonObject j;
        j.string ("actual", args.positional[0]).string ("expected", args.positional[1]).boolean ("pass", pass);
        if (! shapeProblem.empty())
            j.string ("problem", shapeProblem);
        j.number ("tolerance_dbfs", toleranceDb)
            .number ("max_diff_dbfs", toDb (maxDiff))
            .number ("rms_diff_dbfs", toDb (rmsDiff))
            .integer ("worst_channel", worstChannel)
            .integer ("worst_frame", worstFrame);
        std::cout << j.str();
    }
    else if (! shapeProblem.empty())
        std::printf ("FAIL: %s (%d ch, %d frames, %.0f Hz vs %d ch, %d frames, %.0f Hz)\n", shapeProblem.c_str(),
                     actual.numChannels(), actual.numFrames(), actual.sampleRate,
                     expected.numChannels(), expected.numFrames(), expected.sampleRate);
    else
    {
        std::printf ("%s: max difference %s, RMS difference %s, tolerance %s\n", pass ? "PASS" : "FAIL",
                     maxDiff > 0 ? (std::to_string (toDb (maxDiff)) + " dBFS").c_str() : "none",
                     rmsDiff > 0 ? (std::to_string (toDb (rmsDiff)) + " dBFS").c_str() : "none",
                     tolerance > 0 ? (std::to_string (toleranceDb) + " dBFS").c_str() : "exact");
        if (maxDiff > 0)
            std::printf ("worst at channel %d, frame %d\n", worstChannel, worstFrame);
    }
    return pass ? exitOk : exitMismatch;
}

int generate (const Args& args)
{
    if (args.positional.size() != 2)
        throw std::invalid_argument ("usage: generate <program|sine|noise|silence> <out.wav> [options]");

    const auto& signal = args.positional[0];
    const int rate = (int) args.number ("rate", 48000);
    const double seconds = args.number ("seconds", 10.0);
    const int channels = (int) args.number ("channels", 2);
    if (rate <= 0 || seconds < 0.0 || channels < 1)
        throw std::invalid_argument ("--rate, --seconds and --channels must be positive");
    const int frames = (int) std::llround (seconds * rate);

    Audio a;
    a.sampleRate = rate;
    if (signal == "program")
    {
        // The 20 s programme the meter goldens are computed from (reference/cirrus_ref/signals.py).
        auto p = cirrus::test::program (rate);
        a.channels = { std::move (p[0]), std::move (p[1]) };
    }
    else if (signal == "sine")
    {
        const double freq = args.number ("freq", 1000.0);
        const double gain = std::pow (10.0, args.number ("level", -20.0) / 20.0);
        std::vector<float> x ((std::size_t) frames);
        for (int n = 0; n < frames; ++n)
            x[(std::size_t) n] = (float) (gain * std::sin (2.0 * std::numbers::pi * freq * n / rate));
        a.channels.assign ((std::size_t) channels, x);
    }
    else if (signal == "noise")
    {
        // Uniform LCG noise, scaled to a peak level; each channel gets its own seed.
        const auto seed = (std::uint32_t) args.number ("seed", 1);
        const auto gain = (float) std::pow (10.0, args.number ("level", -20.0) / 20.0);
        for (int c = 0; c < channels; ++c)
        {
            auto x = cirrus::test::lcgNoise (frames, seed + (std::uint32_t) c);
            for (auto& v : x)
                v *= gain;
            a.channels.push_back (std::move (x));
        }
    }
    else if (signal == "silence")
        a.channels.assign ((std::size_t) channels, std::vector<float> ((std::size_t) frames, 0.0f));
    else
        throw std::invalid_argument ("unknown signal '" + signal + "'");

    writeWav (args.positional[1], a);
    return exitOk;
}
} // namespace cirrus::cli
