// Tests for cirrus::core::Compressor (issue #34).

#include "Golden.h"
#include "TestSignals.h"

#include <cirrus/core/Compressor.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>
#include <numbers>
#include <random>
#include <vector>

using cirrus::core::Compressor;
using cirrus::core::CompressorSettings;

namespace
{
using Planar = std::vector<std::vector<float>>;

Planar compressorInput (int rate)  // must match golden._compressor_input
{
    const auto program = cirrus::test::program (rate);
    Planar x (2);
    for (int ch = 0; ch < 2; ++ch)
        x[(std::size_t) ch].assign (program[(std::size_t) ch].begin() + rate, program[(std::size_t) ch].begin() + 3 * rate);
    return x;
}

/** Runs x through c in blocks, and returns the reduction reported after each block. */
std::vector<double> run (Compressor& c, Planar& x, int blockSize)
{
    std::vector<double> reductions;
    const int n = (int) x[0].size();
    std::vector<float*> ptrs (x.size());
    for (int start = 0; start < n; start += blockSize)
    {
        for (std::size_t ch = 0; ch < x.size(); ++ch)
            ptrs[ch] = x[ch].data() + start;
        c.process (ptrs.data(), (int) x.size(), std::min (blockSize, n - start));
        reductions.push_back (c.gainReductionDb());
    }
    return reductions;
}

CompressorSettings settings (double threshold, double ratio, double knee = 6.0, double attack = 30.0, double release = 200.0,
                             double adaptive = 1.0, double rms = 5.0)
{
    CompressorSettings s;
    s.rmsMs = rms;
    s.thresholdDb = threshold;
    s.ratio = ratio;
    s.kneeDb = knee;
    s.attackMs = attack;
    s.releaseMs = release;
    s.adaptive = adaptive;
    return s;
}

/** Milliseconds from the end of a hot passage of the given length until the reduction is under 1 dB. */
double recoveryMs (int hotSamples, double adaptive)
{
    Compressor c;
    c.prepare (48000.0, 1);
    c.setSettings (settings (-24.0, 4.0, 6.0, 5.0, 100.0, adaptive, 0.0));
    Planar x { std::vector<float> (48000 * 8, 0.01f) };
    std::fill (x[0].begin() + 48000, x[0].begin() + 48000 + hotSamples, 0.5f);
    const auto reductions = run (c, x, 48);  // one reading per millisecond
    const int end = (48000 + hotSamples) / 48;
    for (int i = end; i < (int) reductions.size(); ++i)
        if (reductions[(std::size_t) i] > -1.0)
            return i - end;
    return 1e9;
}
} // namespace

TEST_CASE ("Compressor matches the Python reference", "[compressor][golden]")
{
    struct Case
    {
        const char* name;
        int rate;
        CompressorSettings settings;
    };
    CompressorSettings hard = settings (-30.0, 8.0, 0.0, 1.0, 50.0, 0.0, 0.0);
    hard.makeupDb = 6.0;
    CompressorSettings parallel = settings (-24.0, 4.0, 12.0, 10.0, 300.0, 0.5, 20.0);
    parallel.makeupDb = 3.0;
    parallel.mix = 0.5;
    parallel.sidechainHz = 100.0;
    const Case cases[] {
        { "compressor/default_48000", 48000, CompressorSettings {} },
        { "compressor/hard_44100", 44100, hard },
        { "compressor/parallel_96000", 96000, parallel },
    };
    for (const auto& c : cases)
    {
        INFO (c.name);
        Compressor comp;
        comp.prepare (c.rate, 2);
        comp.setSettings (c.settings);
        comp.reset();
        auto x = compressorInput (c.rate);
        run (comp, x, 441);
        const auto expected = cirrus::test::loadGolden (c.name, 2);
        CHECK (cirrus::test::goldenDelta (c.name, cirrus::test::maxAbsDifference (x, expected.channels), 1e-6) < 1e-6);
    }
}

TEST_CASE ("Compressor null settings return the input bit for bit", "[compressor]")
{
    CompressorSettings unity = settings (-60.0, 1.0);
    CompressorSettings above = settings (0.0, 4.0, 0.0);
    CompressorSettings dry = settings (-60.0, 20.0);
    dry.mix = 0.0;
    CompressorSettings filteredUnity = settings (-40.0, 1.0);
    filteredUnity.sidechainHz = 120.0;
    for (const auto& s : { unity, above, dry, filteredUnity })
    {
        Compressor c;
        c.prepare (48000.0, 2);
        c.setSettings (s);
        c.reset();
        auto x = compressorInput (48000);
        for (auto& ch : x)
            for (auto& v : ch)
                v *= 0.9f;  // peaks under 0 dBFS, so "above" is never reached
        const auto in = x;
        run (c, x, 512);
        CHECK (x == in);
    }
}

TEST_CASE ("Compressor static curve: continuous, monotonic, with the set ratio", "[compressor]")
{
    for (double ratio : { 1.5, 2.0, 4.0, 20.0 })
        for (double knee : { 0.0, 6.0, 12.0 })
        {
            double previous = -1e9;
            for (int i = 0; i <= 6000; ++i)
            {
                const double level = -60.0 + i * 0.01;
                const double out = level - Compressor::reductionDb (level, -24.0, ratio, knee);
                REQUIRE (out > previous);
                REQUIRE ((i == 0 || out - previous < 0.0101));
                previous = out;
                if (level > -24.0 + knee / 2.0 + 1e-9)
                    REQUIRE (out == Catch::Approx (-24.0 + (level + 24.0) / ratio).margin (1e-9));
                if (level < -24.0 - knee / 2.0 - 1e-9)
                    REQUIRE (out == level);
            }
        }
}

TEST_CASE ("Compressor settles on the static curve", "[compressor]")
{
    for (double levelDb : { -30.0, -21.0, -18.0, -6.0 })
    {
        Compressor c;
        c.prepare (48000.0, 1);
        c.setSettings (settings (-18.0, 4.0, 6.0, 10.0, 100.0, 1.0, 0.0));
        const auto amp = (float) std::pow (10.0, levelDb / 20.0);
        Planar x { std::vector<float> (48000 * 3) };
        for (int i = 0; i < (int) x[0].size(); ++i)
            x[0][(std::size_t) i] = (i / 50) % 2 == 0 ? amp : -amp;  // constant |x|
        const auto reductions = run (c, x, 480);
        // The float amplitude is the level the detector sees.
        const double seen = 20.0 * std::log10 ((double) amp);
        CHECK (-reductions.back() == Catch::Approx (Compressor::reductionDb (seen, -18.0, 4.0, 6.0)).margin (1e-6));
    }
}

TEST_CASE ("Compressor attack and release are one-pole time constants", "[compressor]")
{
    Compressor c;
    c.prepare (48000.0, 1);
    c.setSettings (settings (-18.0, 4.0, 0.0, 20.0, 150.0, 0.0, 0.0));
    Planar x { std::vector<float> (96000, (float) std::pow (10.0, -6.0 / 20.0)) };
    std::fill (x[0].begin() + 48000, x[0].end(), (float) std::pow (10.0, -40.0 / 20.0));
    const auto r = run (c, x, 1);  // one reading per sample
    const double full = Compressor::reductionDb (20.0 * std::log10 ((double) x[0][0] / 1.0), -18.0, 4.0, 0.0);
    int attackSamples = 0;
    while (-r[(std::size_t) attackSamples] < full * (1.0 - std::exp (-1.0)))
        ++attackSamples;
    CHECK (std::abs (attackSamples - 960) <= 2);
    int releaseSamples = 0;
    while (-r[(std::size_t) (48000 + releaseSamples)] > -r[47999] * std::exp (-1.0))
        ++releaseSamples;
    CHECK (std::abs (releaseSamples - 7200) <= 2);
}

TEST_CASE ("Compressor release adapts to how long the compression lasted", "[compressor]")
{
    const double shortHit = recoveryMs (480, 1.0), sustained = recoveryMs (3 * 48000, 1.0);
    CHECK (shortHit < 400.0);
    CHECK (sustained > 2.0 * shortHit);
    CHECK (recoveryMs (3 * 48000, 0.0) == Catch::Approx (100.0 * std::log (13.5)).epsilon (0.01));
}

TEST_CASE ("Compressor RMS detector reads a sine at its peak level", "[compressor]")
{
    for (double levelDb : { -24.0, -12.0 })
    {
        Compressor c;
        c.prepare (48000.0, 1);
        c.setSettings (settings (-30.0, 4.0, 0.0, 10.0, 100.0, 1.0, 5.0));
        Planar x { std::vector<float> (96000) };
        for (int i = 0; i < 96000; ++i)
            x[0][(std::size_t) i] = (float) (std::pow (10.0, levelDb / 20.0) * std::sin (2.0 * std::numbers::pi * 997.0 * i / 48000.0));
        const auto r = run (c, x, 4800);
        CHECK (-r.back() == Catch::Approx (Compressor::reductionDb (levelDb, -30.0, 4.0, 0.0)).margin (0.05));
    }
}

TEST_CASE ("Compressor links the channels", "[compressor]")
{
  for (double rms : { 0.0, 5.0 })
  {
    Compressor c;
    c.prepare (48000.0, 2);
    c.setSettings (settings (-24.0, 4.0, 6.0, 30.0, 200.0, 1.0, rms));
    auto x = compressorInput (48000);
    for (auto& v : x[1])
        v *= 0.1f;
    const auto in = x;
    run (c, x, 256);
    for (std::size_t i = 0; i < x[0].size(); ++i)
        if (in[0][i] != 0.0f && in[1][i] != 0.0f)
            REQUIRE ((double) x[0][i] / in[0][i] == Catch::Approx ((double) x[1][i] / in[1][i]).epsilon (1e-6));
  }
}

TEST_CASE ("Compressor sidechain high-pass ignores the bass", "[compressor]")
{
    const auto lastReduction = [] (double sidechainHz)
    {
        Compressor c;
        c.prepare (48000.0, 2);
        auto s = settings (-24.0, 4.0);
        s.sidechainHz = sidechainHz;
        c.setSettings (s);
        Planar x (2, std::vector<float> (48000));
        for (int i = 0; i < 48000; ++i)
            x[0][(std::size_t) i] = x[1][(std::size_t) i] = (float) (0.8 * std::sin (2.0 * std::numbers::pi * 40.0 * i / 48000.0));
        return -run (c, x, 480).back();
    };
    const double plain = lastReduction (0.0), filtered = lastReduction (150.0);
    CHECK (plain > 10.0);
    CHECK (filtered < plain - 8.0);
}

TEST_CASE ("Compressor makeup and mix ramp instead of stepping", "[compressor]")
{
    Compressor c;
    c.prepare (48000.0, 1);
    c.setSettings (settings (0.0, 1.0));  // no compression: the gain is makeup and mix alone
    Planar x { std::vector<float> (4800, 0.25f) };
    auto s = settings (0.0, 1.0);
    s.makeupDb = 12.0;
    c.setSettings (s);
    run (c, x, 4800);
    // 20 ms at 48 kHz: 960 samples from 0 to +12 dB in equal dB steps.
    for (int i = 1; i < 960; ++i)
        REQUIRE (x[0][(std::size_t) i] > x[0][(std::size_t) (i - 1)]);
    CHECK (x[0][100] < 0.3f);
    CHECK (x[0][959] == Catch::Approx (0.25 * std::pow (10.0, 12.0 / 20.0)).epsilon (1e-6));
    CHECK (x[0][4799] == x[0][959]);
}

TEST_CASE ("Compressor mutes non-finite frames and keeps working", "[compressor]")
{
    Compressor c;
    c.prepare (48000.0, 2);
    c.setSettings (settings (-24.0, 4.0));
    auto x = compressorInput (48000);
    x[0][1000] = std::numeric_limits<float>::quiet_NaN();
    x[1][2000] = std::numeric_limits<float>::infinity();
    run (c, x, 512);
    for (const auto& ch : x)
        for (float v : ch)
            REQUIRE (std::isfinite (v));
    CHECK (x[0][1000] == 0.0f);
    CHECK (x[1][2000] == 0.0f);
    CHECK (c.gainReductionDb() < -1.0);
}

TEST_CASE ("Compressor clamps settings and rejects bad arguments", "[compressor]")
{
    Compressor c;
    c.prepare (48000.0, 2);
    CompressorSettings wild;
    wild.thresholdDb = 10.0;
    wild.ratio = 0.5;
    wild.kneeDb = 40.0;
    wild.attackMs = 0.0;
    wild.releaseMs = 1e6;
    wild.adaptive = -1.0;
    wild.makeupDb = 99.0;
    wild.mix = 2.0;
    wild.sidechainHz = 5000.0;
    wild.rmsMs = 1000.0;
    c.setSettings (wild);
    CHECK (c.settings().rmsMs == 100.0);
    CHECK (c.settings().thresholdDb == 0.0);
    CHECK (c.settings().ratio == 1.0);
    CHECK (c.settings().kneeDb == 24.0);
    CHECK (c.settings().attackMs == 0.1);
    CHECK (c.settings().releaseMs == 5000.0);
    CHECK (c.settings().adaptive == 0.0);
    CHECK (c.settings().makeupDb == 24.0);
    CHECK (c.settings().mix == 1.0);
    CHECK (c.settings().sidechainHz == 500.0);
    wild.sidechainHz = 10.0;
    wild.rmsMs = 0.5;
    c.setSettings (wild);
    CHECK (c.settings().sidechainHz == 0.0);
    CHECK (c.settings().rmsMs == 0.0);
    CHECK (c.latencySamples() == 0);

    CHECK_THROWS_AS (c.prepare (0.0, 2), std::invalid_argument);
    CHECK_THROWS_AS (c.prepare (48000.0, 0), std::invalid_argument);
    CHECK_THROWS_AS (c.prepare (48000.0, 65), std::invalid_argument);
}

TEST_CASE ("Compressor: sending the same settings again changes nothing", "[compressor]")
{
    // A host may send settings every block; that must not restart the makeup and mix ramp.
    auto s = settings (-24.0, 4.0);
    Compressor once, repeated;
    for (auto* c : { &once, &repeated })
    {
        c->prepare (48000.0, 2);
        c->setSettings (s);
        c->reset();
    }
    s.makeupDb = 6.0;
    s.mix = 0.5;
    once.setSettings (s);
    auto a = compressorInput (48000);
    auto b = a;
    std::vector<float*> pa (2), pb (2);
    for (int start = 0; start < 48000; start += 64)
    {
        repeated.setSettings (s);
        for (int ch = 0; ch < 2; ++ch)
        {
            pa[(std::size_t) ch] = a[(std::size_t) ch].data() + start;
            pb[(std::size_t) ch] = b[(std::size_t) ch].data() + start;
        }
        once.process (pa.data(), 2, 64);
        repeated.process (pb.data(), 2, 64);
    }
    CHECK (a == b);
}
