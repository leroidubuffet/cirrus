// Tests for cirrus::core::LoudnessMeter.
//
// Three kinds of check:
//  - Golden: the meter matches the Python reference (reference/cirrus_ref/loudness.py)
//    on a shared 20 s programme at 44.1, 48 and 96 kHz.
//  - Tones: cases modelled on EBU Tech 3341 and 3342 with their tolerances. The
//    official EBU test files are run by the M0 gate (#16).
//  - Behaviour: block-size independence, reset, channel weights, bad arguments.

#include "Golden.h"
#include "TestSignals.h"

#include <cirrus/core/LoudnessMeter.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using cirrus::core::LoudnessMeter;
using Catch::Approx;

namespace
{
using Stereo = std::array<std::vector<float>, 2>;

struct Series
{
    std::vector<double> momentary, shortTerm, psr;
};

/** Feeds audio one 10 ms hop at a time and records the per-hop readings. */
Series runByHop (LoudnessMeter& meter, const Stereo& audio)
{
    Series s;
    const int hop = meter.hopLength();
    const int frames = (int) audio[0].size();
    for (int start = 0; start + hop <= frames; start += hop)
    {
        const float* ptrs[2] { audio[0].data() + start, audio[1].data() + start };
        meter.process (ptrs, hop);
        s.momentary.push_back (meter.momentary());
        s.shortTerm.push_back (meter.shortTerm());
        s.psr.push_back (meter.psr());
    }
    return s;
}

void runAll (LoudnessMeter& meter, const Stereo& audio)
{
    const float* ptrs[2] { audio[0].data(), audio[1].data() };
    meter.process (ptrs, (int) audio[0].size());
}

/** Equal infinities match; otherwise within tolerance. */
bool close (double a, double b, double tol)
{
    if (std::isinf (a) || std::isinf (b))
        return a == b;
    return std::abs (a - b) <= tol;
}

void checkSeries (const std::vector<double>& actual, const std::string& golden, double tol)
{
    const auto expected = cirrus::test::loadGolden (golden, 1).channels[0];
    REQUIRE (actual.size() == expected.size());
    int mismatches = 0;
    double worst = 0.0;  // over finite pairs; a mismatched infinity counts as a mismatch
    for (std::size_t i = 0; i < actual.size(); ++i)
    {
        if (! close (actual[i], expected[i], tol))
            ++mismatches;
        if (std::isfinite (actual[i]) && std::isfinite (expected[i]))
            worst = std::max (worst, std::abs (actual[i] - expected[i]));
    }
    cirrus::test::goldenDelta (golden, mismatches == 0 ? worst : INFINITY, tol);
    INFO (golden << ": worst difference " << worst);
    CHECK (mismatches == 0);
}

/** Stereo 1 kHz sine made of (level dBFS peak, seconds) segments, continuous in phase. */
Stereo tone (std::initializer_list<std::pair<double, double>> segments, int fs = 48000, double freq = 1000.0)
{
    std::vector<float> x;
    long long n = 0;
    for (auto [level, seconds] : segments)
    {
        const double gain = std::pow (10.0, level / 20.0);
        const auto count = (long long) std::llround (seconds * fs);
        for (long long i = 0; i < count; ++i, ++n)
            x.push_back ((float) (gain * std::sin (2.0 * std::numbers::pi * freq * double (n) / fs)));
    }
    return { x, x };
}

LoudnessMeter prepared (int fs, int channels = 2)
{
    LoudnessMeter m;
    m.prepare (fs, channels);
    return m;
}
} // namespace

TEST_CASE ("K-weighting matches the BS.1770-5 coefficients at 48 kHz", "[loudness]")
{
    const auto kw = cirrus::core::kWeightingCoefficients (48000.0);
    CHECK (kw[0].b0 == Approx (1.53512485958697).margin (1e-12));
    CHECK (kw[0].b1 == Approx (-2.69169618940638).margin (1e-12));
    CHECK (kw[0].b2 == Approx (1.19839281085285).margin (1e-12));
    CHECK (kw[0].a1 == Approx (-1.69065929318241).margin (1e-12));
    CHECK (kw[0].a2 == Approx (0.73248077421585).margin (1e-12));
    CHECK (kw[1].b0 == 1.0);
    CHECK (kw[1].b1 == -2.0);
    CHECK (kw[1].b2 == 1.0);
    CHECK (kw[1].a1 == Approx (-1.99004745483398).margin (1e-12));
    CHECK (kw[1].a2 == Approx (0.99007225036621).margin (1e-12));
}

TEST_CASE ("Test noise is bit-identical to the Python generator", "[loudness][golden]")
{
    const auto expected = cirrus::test::loadGolden ("signals/lcg_seed1_head", 1).channels[0];
    const auto actual = cirrus::test::lcgNoise ((int) expected.size(), 1);
    CHECK (actual == expected);
}

TEST_CASE ("Meter matches the Python reference", "[loudness][golden]")
{
    const int fs = GENERATE (44100, 48000, 96000);
    const auto base = "loudness/program_" + std::to_string (fs);
    INFO ("sample rate " << fs);

    auto meter = prepared (fs);
    const auto series = runByHop (meter, cirrus::test::program (fs));

    checkSeries (series.momentary, base + "_momentary", 1e-3);
    checkSeries (series.shortTerm, base + "_short_term", 1e-3);
    checkSeries (series.psr, base + "_psr", 1e-3);

    const auto summary = cirrus::test::loadGolden (base + "_summary", 1).channels[0];
    REQUIRE (summary.size() == 5);
    // Integrated and LRA come from 0.01 LU histograms; peaks are computed exactly.
    CHECK (meter.integrated() == Approx (summary[0]).margin (0.02));
    CHECK (meter.loudnessRange() == Approx (summary[1]).margin (0.02));
    CHECK (meter.truePeak() == Approx (summary[2]).margin (1e-4));
    CHECK (meter.samplePeak() == Approx (summary[3]).margin (1e-4));
    CHECK (meter.plr() == Approx (summary[4]).margin (0.02));
}

TEST_CASE ("Readings do not depend on the block size", "[loudness]")
{
    const auto audio = cirrus::test::program (48000);

    auto byHop = prepared (48000);
    runAll (byHop, audio);

    auto ragged = prepared (48000);
    std::mt19937 rng (99);
    std::uniform_int_distribution<int> size (1, 2048);
    const int frames = (int) audio[0].size();
    for (int start = 0; start < frames;)
    {
        const int n = std::min (size (rng), frames - start);
        const float* ptrs[2] { audio[0].data() + start, audio[1].data() + start };
        ragged.process (ptrs, n);
        start += n;
    }

    CHECK (ragged.hopsCompleted() == byHop.hopsCompleted());
    CHECK (ragged.momentary() == Approx (byHop.momentary()).margin (1e-9));
    CHECK (ragged.shortTerm() == Approx (byHop.shortTerm()).margin (1e-9));
    CHECK (ragged.integrated() == Approx (byHop.integrated()).margin (1e-9));
    CHECK (ragged.loudnessRange() == Approx (byHop.loudnessRange()).margin (1e-9));
    CHECK (ragged.truePeak() == byHop.truePeak());
    CHECK (ragged.psr() == Approx (byHop.psr()).margin (1e-9));
}

TEST_CASE ("Steady tones read their level", "[loudness][tones]")
{
    const double level = GENERATE (-23.0, -33.0);
    auto meter = prepared (48000);
    runAll (meter, tone ({ { level, 20.0 } }));
    CHECK (meter.momentary() == Approx (level).margin (0.1));
    CHECK (meter.shortTerm() == Approx (level).margin (0.1));
    CHECK (meter.integrated() == Approx (level).margin (0.1));
}

TEST_CASE ("Gating ignores quiet passages", "[loudness][tones]")
{
    auto a = prepared (48000);
    runAll (a, tone ({ { -36, 10 }, { -23, 60 }, { -36, 10 } }));
    CHECK (a.integrated() == Approx (-23.0).margin (0.1));

    auto b = prepared (48000);
    runAll (b, tone ({ { -72, 10 }, { -36, 10 }, { -23, 60 }, { -36, 10 }, { -72, 10 } }));
    CHECK (b.integrated() == Approx (-23.0).margin (0.1));
}

TEST_CASE ("Loudness range", "[loudness][tones]")
{
    const auto check = [] (std::initializer_list<std::pair<double, double>> segments, double expected)
    {
        auto meter = prepared (48000);
        runAll (meter, tone (segments));
        CHECK (meter.loudnessRange() == Approx (expected).margin (1.0));
    };
    check ({ { -20, 20 }, { -30, 20 } }, 10.0);
    check ({ { -20, 20 }, { -15, 20 } }, 5.0);
    check ({ { -40, 20 }, { -20, 20 } }, 20.0);
    check ({ { -50, 20 }, { -35, 20 }, { -20, 20 }, { -35, 20 }, { -50, 20 } }, 15.0);
}

TEST_CASE ("True peak finds peaks between samples", "[loudness][tones]")
{
    // A sine at fs/4 with 45 degree phase peaks halfway between samples:
    // samples sit at -9.03 dBFS while the true peak is -6.02 dBTP.
    const int fs = GENERATE (44100, 48000, 96000, 192000);
    INFO ("sample rate " << fs);
    std::vector<float> x ((std::size_t) fs);
    const int fade = (int) std::lround (0.01 * fs);  // avoids Gibbs ringing at the onset
    for (int n = 0; n < fs; ++n)
    {
        double v = 0.5 * std::sin (std::numbers::pi / 2.0 * n + std::numbers::pi / 4.0);
        if (n < fade)
            v *= 0.5 - 0.5 * std::cos (std::numbers::pi * n / fade);
        x[(std::size_t) n] = (float) v;
    }

    auto meter = prepared (fs);
    runAll (meter, { x, x });
    CHECK (meter.samplePeak() == Approx (-9.03).margin (0.01));
    const double expected = cirrus::core::truePeakOversampling (fs) > 1 ? -6.02 : meter.samplePeak();
    CHECK (meter.truePeak() == Approx (expected).margin (0.02));
    CHECK (meter.truePeak() >= meter.samplePeak());
}

TEST_CASE ("PSR of a steady sine is close to zero", "[loudness][tones]")
{
    auto meter = prepared (48000);
    runAll (meter, tone ({ { -20, 5 } }));
    CHECK (meter.psr() == Approx (0.0).margin (0.1));
    CHECK (meter.plr() == Approx (meter.truePeak() - meter.integrated()));
}

TEST_CASE ("Channel weights scale power", "[loudness]")
{
    const auto audio = tone ({ { -23, 5 } });
    auto plain = prepared (48000);
    runAll (plain, audio);
    auto weighted = prepared (48000);
    weighted.setChannelWeight (0, 1.41);
    weighted.setChannelWeight (1, 1.41);
    runAll (weighted, audio);
    // Histogram bins quantise the integrated value by up to 0.01 LU.
    CHECK (weighted.integrated() - plain.integrated() == Approx (10.0 * std::log10 (1.41)).margin (0.011));
    CHECK (weighted.momentary() - plain.momentary() == Approx (10.0 * std::log10 (1.41)).margin (1e-9));
}

TEST_CASE ("Readings start empty and reset clears them", "[loudness]")
{
    auto meter = prepared (48000);
    CHECK (std::isinf (meter.momentary()));
    CHECK (std::isinf (meter.integrated()));
    CHECK (meter.loudnessRange() == 0.0);
    CHECK (std::isinf (meter.truePeak()));

    runAll (meter, tone ({ { -20, 0.35 } }));  // shorter than one 400 ms block
    CHECK (std::isinf (meter.momentary()));
    CHECK (std::isinf (meter.integrated()));

    runAll (meter, tone ({ { -20, 4 } }));
    CHECK (std::isfinite (meter.integrated()));
    meter.reset();
    CHECK (meter.hopsCompleted() == 0);
    CHECK (std::isinf (meter.integrated()));
    CHECK (std::isinf (meter.truePeak()));
}

TEST_CASE ("Bad arguments are rejected in prepare", "[loudness]")
{
    LoudnessMeter m;
    CHECK_THROWS_AS (m.prepare (22060.0, 2), std::invalid_argument);
    CHECK_THROWS_AS (m.prepare (48000.0, 0), std::invalid_argument);
    CHECK_THROWS_AS (m.prepare (48000.0, LoudnessMeter::maxChannels + 1), std::invalid_argument);
    CHECK_NOTHROW (m.prepare (48000.0, 6));
}

TEST_CASE ("True-peak kernel passes samples through on phase 0", "[loudness][truepeak]")
{
    const int factor = cirrus::core::truePeakOversampling (48000.0);
    const auto h = cirrus::core::truePeakKernel (factor);
    const auto method = cirrus::core::truePeakMethod (48000.0);
    REQUIRE ((int) h.size() == method.kernelLength);

    // Phase 0 taps are a unit impulse at the centre, so the meter can read samples directly.
    const int centre = ((int) h.size() - 1) / 2;
    for (int n = 0; n < (int) h.size(); n += factor)
        CHECK (h[(std::size_t) n] == Approx (n == centre ? 1.0 : 0.0).margin (1e-12));

    // Every other phase has unity gain at DC, within 0.001 dB (the window costs about 0.0002 dB).
    for (int p = 1; p < factor; ++p)
    {
        double sum = 0.0;
        for (int n = p; n < (int) h.size(); n += factor)
            sum += h[(std::size_t) n];
        CHECK (sum == Approx (1.0).margin (1e-4));
    }
}

TEST_CASE ("Published true-peak method follows the ideal 4x limit", "[loudness][truepeak]")
{
    const auto m48 = cirrus::core::truePeakMethod (48000.0);
    CHECK (m48.oversampling == 4);
    CHECK (m48.tapsPerPhase == 48);
    CHECK (m48.bandHz == 20000.0);
    CHECK (m48.maxUnderReadDb == Approx (0.484).margin (0.001));

    const auto m44 = cirrus::core::truePeakMethod (44100.0);
    CHECK (m44.bandHz == Approx (19845.0));
    CHECK (m44.maxUnderReadDb == Approx (0.564).margin (0.001));
}

TEST_CASE ("The true-peak method is described for people", "[loudness][truepeak]")
{
    // Issue #50: the UI info panel and the delivery report show these words.
    const auto at48 = cirrus::core::describe (cirrus::core::truePeakMethod (48000.0));
    for (const char* part : { "BS.1770-5", "oversampled 4x", "Kaiser-windowed sinc", "193 taps (48 per phase)",
                              "3 points", "up to 20.0 kHz", "0.48 dB low", "0.01 dB high", "docs/true-peak.md" })
    {
        INFO (part);
        CHECK (at48.find (part) != std::string::npos);
    }
    const auto at44 = cirrus::core::describe (cirrus::core::truePeakMethod (44100.0));
    CHECK (at44.find ("up to 19.8 kHz can read up to 0.56 dB low") != std::string::npos);
}
