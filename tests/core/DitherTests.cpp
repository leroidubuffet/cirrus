// Tests for cirrus::core::Dither (issue #21).

#include "Golden.h"
#include "TestSignals.h"

#include <cirrus/core/Dither.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <vector>

using cirrus::core::Dither;
using cirrus::core::DitherSettings;
using cirrus::core::OutputFormat;
using Catch::Approx;

namespace
{
using Planar = std::vector<std::vector<float>>;

Planar goldenInput (int rate)  // must match golden._dither_input: exact in float32
{
    const auto program = cirrus::test::program (rate);
    Planar x (2);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < rate / 4; ++i)
            x[(std::size_t) ch].push_back (program[(std::size_t) ch][(std::size_t) i] * 0.015625f);
    return x;
}

void run (Dither& d, Planar& x, int blockSize)
{
    const int n = (int) x[0].size();
    std::vector<float*> ptrs (x.size());
    for (int start = 0; start < n; start += blockSize)
    {
        for (std::size_t ch = 0; ch < x.size(); ++ch)
            ptrs[ch] = x[ch].data() + start;
        d.process (ptrs.data(), (int) x.size(), std::min (blockSize, n - start));
    }
}

Planar reduce (Planar x, double rate, OutputFormat format, bool shaped)
{
    Dither d;
    d.prepare (rate, (int) x.size());
    d.setSettings ({ format, shaped });
    run (d, x, 333);
    return x;
}
} // namespace

TEST_CASE ("Dither matches the Python reference bit for bit", "[dither][golden]")
{
    struct Case
    {
        const char* name;
        int rate;
        OutputFormat format;
        bool shaped;
    };
    const Case cases[] {
        { "dither/flat16_44100", 44100, OutputFormat::pcm16, false },
        { "dither/shaped16_44100", 44100, OutputFormat::pcm16, true },
        { "dither/shaped16_96000", 96000, OutputFormat::pcm16, true },
        { "dither/flat24_48000", 48000, OutputFormat::pcm24, false },
    };
    for (const auto& c : cases)
    {
        INFO (c.name);
        const auto y = reduce (goldenInput (c.rate), c.rate, c.format, c.shaped);
        const auto expected = cirrus::test::loadGolden (c.name, 2).channels;
        int mismatches = 0;
        for (std::size_t ch = 0; ch < 2; ++ch)
            for (std::size_t i = 0; i < y[ch].size(); ++i)
                mismatches += y[ch][i] != expected[ch][i];
        cirrus::test::goldenDelta (c.name, cirrus::test::maxAbsDifference (y, expected), 0.0);
        CHECK (mismatches == 0);
    }
}

TEST_CASE ("TPDF error is independent of the signal", "[dither]")
{
    const double lsb = std::ldexp (1.0, -15);
    for (double offset : { 0.0, 0.25, 0.5, 0.73 })
    {
        INFO ("offset " << offset << " LSB");
        const float level = (float) (0.1 + offset * lsb);
        const auto y = reduce (Planar { std::vector<float> (100000, level) }, 44100.0, OutputFormat::pcm16, false);
        double sum = 0.0, sumSq = 0.0;
        for (float v : y[0])
        {
            const double e = ((double) v - (double) level) / lsb;
            sum += e;
            sumSq += e * e;
        }
        const double mean = sum / 100000.0;
        CHECK (mean == Approx (0.0).margin (0.01));
        CHECK (sumSq / 100000.0 - mean * mean == Approx (0.25).epsilon (0.03));
    }
}

TEST_CASE ("Dithered output is on the format's grid and in range", "[dither]")
{
    std::vector<float> ramp (40000);
    for (int i = 0; i < 40000; ++i)
        ramp[(std::size_t) i] = (float) (1.3 * std::sin (i * 0.001));
    for (auto [format, bits] : { std::pair { OutputFormat::pcm16, 16 }, std::pair { OutputFormat::pcm24, 24 } })
        for (bool shaped : { false, true })
        {
            const auto y = reduce (Planar { ramp }, 48000.0, format, shaped);
            const double scale = std::ldexp (1.0, bits - 1);
            for (float v : y[0])
            {
                const double q = (double) v * scale;
                REQUIRE (q == std::round (q));
                REQUIRE (q >= -scale);
                REQUIRE (q <= scale - 1.0);
            }
        }
}

TEST_CASE ("Dither switches itself off for float and lossy output", "[dither]")
{
    CHECK (cirrus::core::ditherApplies (OutputFormat::pcm16));
    CHECK (cirrus::core::ditherApplies (OutputFormat::pcm24));
    for (auto format : { OutputFormat::float32, OutputFormat::aac, OutputFormat::opus, OutputFormat::vorbis })
    {
        CHECK_FALSE (cirrus::core::ditherApplies (format));
        Dither d;
        d.prepare (48000.0, 2);
        d.setSettings ({ format, true });
        CHECK_FALSE (d.active());
        const auto x = goldenInput (48000);
        auto y = x;
        run (d, y, 256);
        CHECK (y == x);  // bit for bit
    }
}

TEST_CASE ("Dither reset restarts the sequence", "[dither]")
{
    Dither d;
    d.prepare (44100.0, 1);
    d.setSettings ({ OutputFormat::pcm16, true });
    Planar a { std::vector<float> (1000, 0.001f) }, b = a;
    run (d, a, 100);
    d.reset();
    run (d, b, 100);
    CHECK (a == b);
    CHECK_THROWS_AS (d.prepare (0.0, 1), std::invalid_argument);
}
