// Tests for cirrus::core::Crossover and MultibandCompressor (issue #34).

#include "Golden.h"
#include "TestSignals.h"

#include <cirrus/core/Compressor.h>
#include <cirrus/core/Crossover.h>
#include <cirrus/core/MultibandCompressor.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

using cirrus::core::Biquad;
using cirrus::core::Compressor;
using cirrus::core::CompressorSettings;
using cirrus::core::Crossover;
using cirrus::core::MultibandCompressor;
using cirrus::core::MultibandSettings;

namespace
{
using Planar = std::vector<std::vector<float>>;
using PlanarD = std::vector<std::vector<double>>;

Planar programFrom (int rate, int startSeconds, int seconds)
{
    const auto program = cirrus::test::program (rate);
    Planar x (2);
    for (int ch = 0; ch < 2; ++ch)
        x[(std::size_t) ch].assign (program[(std::size_t) ch].begin() + startSeconds * rate,
                                    program[(std::size_t) ch].begin() + (startSeconds + seconds) * rate);
    return x;
}

void run (MultibandCompressor& m, Planar& x, int blockSize)
{
    const int n = (int) x[0].size();
    std::vector<float*> ptrs (x.size());
    for (int start = 0; start < n; start += blockSize)
    {
        for (std::size_t ch = 0; ch < x.size(); ++ch)
            ptrs[ch] = x[ch].data() + start;
        m.process (ptrs.data(), (int) x.size(), std::min (blockSize, n - start));
    }
}

/** Splits x (in double) and returns the bands: bands[b][ch][i]. */
std::vector<PlanarD> split (Crossover& xo, const Planar& x, int blockSize)
{
    const int nch = (int) x.size(), n = (int) x[0].size(), nb = xo.numBands();
    std::vector<PlanarD> bands ((std::size_t) nb, PlanarD ((std::size_t) nch, std::vector<double> ((std::size_t) n)));
    PlanarD in ((std::size_t) nch);
    for (int ch = 0; ch < nch; ++ch)
        in[(std::size_t) ch].assign (x[(std::size_t) ch].begin(), x[(std::size_t) ch].end());
    for (int start = 0; start < n; start += blockSize)
    {
        const int len = std::min (blockSize, n - start);
        std::vector<const double*> ip;
        for (auto& c : in)
            ip.push_back (c.data() + start);
        std::vector<std::vector<double*>> bp ((std::size_t) nb);
        std::vector<double* const*> bpp;
        for (int b = 0; b < nb; ++b)
        {
            for (auto& c : bands[(std::size_t) b])
                bp[(std::size_t) b].push_back (c.data() + start);
            bpp.push_back (bp[(std::size_t) b].data());
        }
        xo.split (ip.data(), nch, len, bpp.data());
    }
    return bands;
}

/** x through the allpass of each frequency, in order. */
PlanarD allpassChain (const Planar& x, double rate, std::vector<double> freqs)
{
    PlanarD y ((std::size_t) x.size());
    for (std::size_t ch = 0; ch < x.size(); ++ch)
    {
        y[ch].assign (x[ch].begin(), x[ch].end());
        for (double f : freqs)
        {
            const auto ap = Biquad::allpass (f, rate);
            Biquad::State s;
            for (auto& v : y[ch])
                v = ap.run (v, s);
        }
    }
    return y;
}

CompressorSettings band (double threshold, double ratio)
{
    CompressorSettings s;
    s.thresholdDb = threshold;
    s.ratio = ratio;
    return s;
}

MultibandSettings neutral (int numBands, std::array<double, 3> crossovers)
{
    MultibandSettings s;
    s.numBands = numBands;
    s.crossoverHz = crossovers;
    for (auto& b : s.bands)
        b.ratio = 1.0;
    return s;
}
} // namespace

TEST_CASE ("Multiband compressor matches the Python reference", "[multiband][golden]")
{
    // golden.MULTIBAND_THREE
    MultibandSettings three;
    three.numBands = 3;
    three.crossoverHz = { 150.0, 2500.0, 8000.0 };
    three.bands = {};
    three.bands[0] = band (-24.0, 3.0);
    three.bands[0].attackMs = 50.0;
    three.bands[0].releaseMs = 300.0;
    three.bands[0].rmsMs = 20.0;
    three.bands[1] = band (-20.0, 2.0);
    three.bands[2] = band (-22.0, 3.0);
    three.bands[2].attackMs = 10.0;
    three.bands[2].releaseMs = 100.0;

    // golden.MULTIBAND_FOUR
    MultibandSettings four;
    four.numBands = 4;
    four.crossoverHz = { 80.0, 600.0, 5000.0 };
    four.bands = {};
    four.bands[0] = band (-30.0, 4.0);
    four.bands[0].kneeDb = 0.0;
    four.bands[0].rmsMs = 0.0;
    four.bands[0].adaptive = 0.0;
    four.bands[1] = band (-26.0, 2.5);
    four.bands[1].makeupDb = 2.0;
    four.bands[1].sidechainHz = 200.0;
    four.bands[2].ratio = 1.0;
    four.bands[3] = band (-28.0, 6.0);
    four.bands[3].attackMs = 2.0;
    four.bands[3].releaseMs = 60.0;
    four.bands[3].mix = 0.5;

    struct Case
    {
        const char* name;
        int rate;
        MultibandSettings settings;
    };
    const Case cases[] {
        { "multiband/three_48000", 48000, three },
        { "multiband/four_44100", 44100, four },
        { "multiband/neutral_96000", 96000, neutral (2, { 300.0, 2500.0, 8000.0 }) },
    };
    for (const auto& c : cases)
    {
        INFO (c.name);
        MultibandCompressor m;
        m.prepare (c.rate, 2);
        m.setSettings (c.settings);
        m.reset();
        auto x = programFrom (c.rate, 1, 2);
        run (m, x, 441);
        const auto expected = cirrus::test::loadGolden (c.name, 2);
        CHECK (cirrus::test::goldenDelta (c.name, cirrus::test::maxAbsDifference (x, expected.channels), 1e-6) < 1e-6);
    }
}

TEST_CASE ("Crossover bands sum to the allpass chain", "[multiband]")
{
    const auto x = programFrom (48000, 0, 1);
    struct Case
    {
        int bands;
        std::vector<double> freqs;
    };
    for (const auto& c : { Case { 1, {} }, Case { 2, { 200.0 } }, Case { 3, { 120.0, 2500.0 } }, Case { 4, { 80.0, 600.0, 5000.0 } } })
    {
        Crossover xo;
        xo.prepare (48000.0, 2);
        std::array<double, 3> f { 1000.0, 2000.0, 4000.0 };
        std::copy (c.freqs.begin(), c.freqs.end(), f.begin());
        xo.setBands (c.bands, f);
        xo.reset();
        const auto bands = split (xo, x, 300);
        const auto expected = allpassChain (x, 48000.0, c.freqs);
        double worst = 0.0;
        for (std::size_t ch = 0; ch < 2; ++ch)
            for (std::size_t i = 0; i < x[0].size(); ++i)
            {
                double sum = 0.0;
                for (const auto& b : bands)
                    sum += b[ch][i];
                worst = std::max (worst, std::abs (sum - expected[ch][i]));
            }
        CHECK (worst < 1e-12);
    }
}

TEST_CASE ("Crossover puts each frequency in its band", "[multiband]")
{
    for (auto [freq, expected] : { std::pair { 50.0, 0 }, std::pair { 1000.0, 1 }, std::pair { 10000.0, 2 } })
    {
        Crossover xo;
        xo.prepare (48000.0, 1);
        xo.setBands (3, { 150.0, 2500.0, 8000.0 });
        xo.reset();
        Planar x { std::vector<float> (48000) };
        for (int i = 0; i < 48000; ++i)
            x[0][(std::size_t) i] = (float) std::sin (2.0 * std::numbers::pi * freq * i / 48000.0);
        const auto bands = split (xo, x, 512);
        std::array<double, 3> power {};
        for (int b = 0; b < 3; ++b)
            for (int i = 24000; i < 48000; ++i)
                power[(std::size_t) b] += bands[(std::size_t) b][0][(std::size_t) i] * bands[(std::size_t) b][0][(std::size_t) i];
        for (int b = 0; b < 3; ++b)
            if (b != expected)
                CHECK (10.0 * std::log10 (power[(std::size_t) b] / power[(std::size_t) expected]) < -20.0);
    }
}

TEST_CASE ("Multiband with neutral bands is the allpassed input; one band is the wideband compressor", "[multiband]")
{
    auto x = programFrom (48000, 0, 1);
    const auto expected = allpassChain (x, 48000.0, { 150.0, 2500.0 });
    MultibandCompressor m;
    m.prepare (48000.0, 2);
    m.setSettings (neutral (3, { 150.0, 2500.0, 8000.0 }));
    m.reset();
    run (m, x, 512);
    double worst = 0.0;
    for (std::size_t ch = 0; ch < 2; ++ch)
        for (std::size_t i = 0; i < x[0].size(); ++i)
            worst = std::max (worst, std::abs ((double) x[ch][i] - expected[ch][i]));
    CHECK (worst < 1e-6);
    CHECK (m.gainReductionDb (0) == 0.0);

    MultibandSettings one;
    one.numBands = 1;
    one.bands[0] = band (-24.0, 4.0);
    MultibandCompressor mb;
    mb.prepare (48000.0, 2);
    mb.setSettings (one);
    mb.reset();
    Compressor wide;
    wide.prepare (48000.0, 2);
    wide.setSettings (one.bands[0]);
    wide.reset();
    auto a = programFrom (48000, 0, 1);
    auto b = a;
    run (mb, a, 512);
    std::vector<float*> ptrs { b[0].data(), b[1].data() };
    wide.process (ptrs.data(), 2, (int) b[0].size());
    CHECK (a == b);
}

TEST_CASE ("Multiband compresses only the band that is over", "[multiband]")
{
    MultibandSettings s = neutral (3, { 150.0, 2500.0, 8000.0 });
    s.bands[0] = band (-30.0, 8.0);
    MultibandCompressor m;
    m.prepare (48000.0, 1);
    m.setSettings (s);
    m.reset();
    Planar x { std::vector<float> (96000) };
    for (int i = 0; i < 96000; ++i)
        x[0][(std::size_t) i] = (float) (0.5 * std::sin (2.0 * std::numbers::pi * 60.0 * i / 48000.0)
                                         + 0.5 * std::sin (2.0 * std::numbers::pi * 6000.0 * i / 48000.0));
    run (m, x, 512);
    CHECK (m.gainReductionDb (0) < -10.0);
    CHECK (m.gainReductionDb (1) == 0.0);
    CHECK (m.gainReductionDb (2) == 0.0);
    CHECK (m.gainReductionDb (3) == 0.0);  // not in use
}

TEST_CASE ("Crossover frequency changes glide without clicks", "[multiband]")
{
    MultibandCompressor m;
    m.prepare (48000.0, 1);
    auto s = neutral (3, { 150.0, 2500.0, 8000.0 });
    m.setSettings (s);
    m.reset();
    Planar x { std::vector<float> (48000) };
    for (int i = 0; i < 48000; ++i)
        x[0][(std::size_t) i] = (float) (0.5 * std::sin (2.0 * std::numbers::pi * 1000.0 * i / 48000.0));
    std::vector<float*> ptrs (1);
    for (int start = 0, k = 0; start < 48000; start += 480, ++k)
    {
        // Every 10 ms, swing both crossovers across the tone and back.
        s.crossoverHz = k % 2 == 0 ? std::array<double, 3> { 600.0, 1600.0, 8000.0 } : std::array<double, 3> { 150.0, 2500.0, 8000.0 };
        m.setSettings (s);
        ptrs[0] = x[0].data() + start;
        m.process (ptrs.data(), 1, 480);
    }
    // The tone's own sample-to-sample step is at most 0.5 * 2 pi * 1000 / 48000 = 0.065.
    double maxStep = 0.0, peak = 0.0;
    for (std::size_t i = 1; i < x[0].size(); ++i)
    {
        maxStep = std::max (maxStep, std::abs ((double) x[0][i] - x[0][i - 1]));
        peak = std::max (peak, std::abs ((double) x[0][i]));
    }
    CHECK (maxStep < 0.08);
    CHECK (peak < 0.6);
}

TEST_CASE ("Multiband mutes non-finite frames, which do not stay in the filters", "[multiband]")
{
    MultibandCompressor m;
    m.prepare (48000.0, 2);
    m.reset();
    auto x = programFrom (48000, 0, 1);
    x[0][1000] = std::numeric_limits<float>::quiet_NaN();
    x[1][2000] = std::numeric_limits<float>::infinity();
    run (m, x, 512);
    for (const auto& ch : x)
        for (float v : ch)
            REQUIRE (std::isfinite (v));
    CHECK (x[0][1000] == 0.0f);
    CHECK (x[1][2000] == 0.0f);
    double tail = 0.0;
    for (std::size_t i = 47000; i < 48000; ++i)
        tail = std::max (tail, std::abs ((double) x[0][i]));
    CHECK (tail > 0.01);
}

TEST_CASE ("Multiband clamps settings and rejects bad arguments", "[multiband]")
{
    MultibandCompressor m;
    m.prepare (44100.0, 2);
    MultibandSettings s;
    s.numBands = 9;
    s.crossoverHz = { 5.0, 6.0, 1e6 };
    m.setSettings (s);
    CHECK (m.settings().numBands == 4);
    CHECK (m.settings().crossoverHz[0] == 20.0);
    CHECK (m.settings().crossoverHz[1] == Catch::Approx (20.0 * Crossover::minSpacing));
    CHECK (m.settings().crossoverHz[2] == Catch::Approx (0.45 * 44100.0));
    s.numBands = 0;
    m.setSettings (s);
    CHECK (m.settings().numBands == 1);
    CHECK (m.latencySamples() == 0);
    CHECK (m.gainReductionDb (-1) == 0.0);
    CHECK (m.gainReductionDb (7) == 0.0);

    CHECK_THROWS_AS (m.prepare (0.0, 2), std::invalid_argument);
    CHECK_THROWS_AS (m.prepare (48000.0, 0), std::invalid_argument);
}
