// Tests for cirrus::core::Limiter (issue #19).

#include "Golden.h"
#include "TestSignals.h"

#include <cirrus/core/Limiter.h>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>
#include <random>
#include <string>
#include <vector>

using cirrus::core::Limiter;
using cirrus::core::LimiterSettings;

namespace
{
using Planar = std::vector<std::vector<float>>;

Planar limiterInput (int rate)  // must match golden._limiter_input
{
    const auto program = cirrus::test::program (rate);
    const int start = rate * 3 / 2;
    Planar x (2);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < rate; ++i)
            x[(std::size_t) ch].push_back ((float) ((double) program[(std::size_t) ch][(std::size_t) (start + i)] * 4.0));
    return x;
}

void run (Limiter& lim, Planar& x, int blockSize)
{
    const int n = (int) x[0].size();
    std::vector<float*> ptrs (x.size());
    for (int start = 0; start < n; start += blockSize)
    {
        for (std::size_t ch = 0; ch < x.size(); ++ch)
            ptrs[ch] = x[ch].data() + start;
        lim.process (ptrs.data(), (int) x.size(), std::min (blockSize, n - start));
    }
}

double maxAbs (const Planar& x)
{
    double m = 0.0;
    for (const auto& ch : x)
        for (float v : ch)
            m = std::max (m, std::abs ((double) v));
    return m;
}

double recoveryMs (const std::vector<float>& signal, double adaptive)
{
    Limiter lim;
    lim.prepare (48000.0, 1);
    lim.setSettings ({ -1.0, 5.0, 40.0, adaptive });
    Planar x { signal };
    run (lim, x, 512);
    // Gain = output / delayed input wherever the input is the quiet 0.1 bed.
    int lastLoud = 0;
    for (int i = 0; i < (int) signal.size(); ++i)
        if (std::abs (signal[(std::size_t) i]) > 0.9f)
            lastLoud = i;
    for (int i = lastLoud + 1; i + 240 < (int) signal.size(); ++i)
        if (20.0 * std::log10 (std::abs ((double) x[0][(std::size_t) (i + 240)]) / 0.1) > -0.1)
            return (i - lastLoud) * 1000.0 / 48000.0;
    return 1e9;
}
} // namespace

TEST_CASE ("Limiter matches the Python reference", "[limiter][golden]")
{
    struct Case
    {
        const char* name;
        int rate;
        double maxLookahead;
        LimiterSettings settings;
    };
    const Case cases[] {
        { "limiter/default_48000", 48000, 5.0, { -1.0, 5.0, 40.0, 1.0 } },
        { "limiter/short_44100", 44100, 5.0, { -3.0, 1.5, 120.0, 0.5 } },
        { "limiter/zero_latency_96000", 96000, 0.0, { -1.0, 0.0, 10.0, 1.0 } },
    };
    for (const auto& c : cases)
    {
        INFO (c.name);
        Limiter lim;
        lim.prepare (c.rate, 2, c.maxLookahead);
        lim.setSettings (c.settings);
        auto x = limiterInput (c.rate);
        run (lim, x, 441);
        const auto expected = cirrus::test::loadGolden (c.name, 2);
        double worst = 0.0;
        for (std::size_t ch = 0; ch < 2; ++ch)
            for (std::size_t i = 0; i < x[ch].size(); ++i)
                worst = std::max (worst, std::abs ((double) x[ch][i] - (double) expected.channels[ch][i]));
        CHECK (cirrus::test::goldenDelta (c.name, worst, 1e-6) < 1e-6);
    }
}

TEST_CASE ("Limiter output never exceeds the ceiling", "[limiter]")
{
    std::mt19937 rng (7);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    std::uniform_real_distribution<float> level (-3.0f, 3.0f);
    Planar x (2, std::vector<float> (96000));
    for (int seg = 0; seg < 960; ++seg)
    {
        const float g = std::pow (10.0f, level (rng));
        for (int i = 0; i < 100; ++i)
            for (auto& ch : x)
                ch[(std::size_t) (seg * 100 + i)] = noise (rng) * g;
    }
    for (double lookahead : { 1.0, 2.5, 5.0 })
        for (double release : { 1.0, 40.0, 1000.0 })
        {
            Limiter lim;
            lim.prepare (48000.0, 2);
            lim.setSettings ({ -0.3, lookahead, release, 1.0 });
            auto y = x;
            run (lim, y, 256);
            REQUIRE (maxAbs (y) <= std::pow (10.0, -0.3 / 20.0));
        }
}

TEST_CASE ("Limiter latency is constant and below the ceiling it is a pure delay", "[limiter]")
{
    for (double lookahead : { 1.0, 3.0, 5.0 })
    {
        Limiter lim;
        lim.prepare (48000.0, 1);
        lim.setSettings ({ -1.0, lookahead, 40.0, 1.0 });
        CHECK (lim.latencySamples() == 240);
        Planar x { std::vector<float> (2000, 0.0f) };
        x[0][100] = 0.5f;
        x[0][700] = -0.8f;
        run (lim, x, 64);
        CHECK (x[0][340] == 0.5f);
        CHECK (x[0][940] == -0.8f);
    }
    Limiter zero;
    zero.prepare (48000.0, 1, 0.0);
    CHECK (zero.latencySamples() == 0);
}

TEST_CASE ("Limiter release adapts to the length of the overload", "[limiter]")
{
    std::vector<float> burst (48000 * 4, 0.1f), sustained (48000 * 6, 0.1f);
    for (int i = 0; i < 48; ++i)
        burst[(std::size_t) (48000 + i)] = 2.0f;
    for (int i = 0; i < 24000; ++i)
        sustained[(std::size_t) (48000 + i)] = std::sin (i * 0.3) + 1e-9 >= 0.0 ? 2.0f : -2.0f;
    CHECK (recoveryMs (burst, 1.0) < 300.0);
    CHECK (recoveryMs (sustained, 1.0) > 1000.0);
    CHECK (recoveryMs (sustained, 0.0) < 300.0);
}

TEST_CASE ("Limiter mutes non-finite samples and keeps working", "[limiter]")
{
    Limiter lim;
    lim.prepare (48000.0, 2);
    auto x = limiterInput (48000);
    x[0][1000] = std::numeric_limits<float>::quiet_NaN();
    x[1][2000] = std::numeric_limits<float>::infinity();
    run (lim, x, 512);
    for (const auto& ch : x)
        for (float v : ch)
            REQUIRE (std::isfinite (v));
    CHECK (maxAbs (x) <= std::pow (10.0, -1.0 / 20.0));
    CHECK (lim.gainReductionDb() < 0.0);
}

TEST_CASE ("Limiter clamps settings, survives lookahead changes and rejects bad arguments", "[limiter]")
{
    Limiter lim;
    lim.prepare (48000.0, 2);
    lim.setSettings ({ 3.0, 9.0, 0.0, 2.0 });
    CHECK (lim.settings().ceilingDb == 0.0);
    CHECK (lim.settings().lookaheadMs == 5.0);
    CHECK (lim.settings().releaseMs == 1.0);
    CHECK (lim.settings().adaptive == 1.0);

    // Change the lookahead between every block of hot audio: the ceiling must still hold.
    auto x = limiterInput (48000);
    std::vector<float*> ptrs (2);
    for (int start = 0, k = 0; start < 48000; start += 300, ++k)
    {
        lim.setSettings ({ -1.0, 1.0 + (k % 5), 40.0, 1.0 });
        ptrs[0] = x[0].data() + start;
        ptrs[1] = x[1].data() + start;
        lim.process (ptrs.data(), 2, std::min (300, 48000 - start));
    }
    CHECK (maxAbs (x) <= std::pow (10.0, -1.0 / 20.0));

    CHECK_THROWS_AS (lim.prepare (0.0, 2), std::invalid_argument);
    CHECK_THROWS_AS (lim.prepare (48000.0, 0), std::invalid_argument);
    CHECK_THROWS_AS (lim.prepare (48000.0, 2, -1.0), std::invalid_argument);
}
