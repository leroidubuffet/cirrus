// Tests for cirrus::core::Clipper (issue #18).

#include "Golden.h"
#include "TestSignals.h"

#include <cirrus/core/Clipper.h>
#include <cirrus/core/OversampledBlock.h>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <random>
#include <vector>

using cirrus::core::Clipper;
using cirrus::core::ClipperSettings;
using cirrus::core::OversampledBlock;
using cirrus::core::OversamplingMode;

namespace
{
std::vector<float> clipperInput()  // must match golden._clipper_input
{
    const auto noise = cirrus::test::lcgNoise (2048, 5);
    std::vector<float> x (2048);
    for (int i = 0; i < 2048; ++i)
        x[(std::size_t) i] = (float) (1.6 * std::sin (2.0 * std::numbers::pi * 3000.0 * i / 192000.0) + 0.2 * (double) noise[(std::size_t) i]);
    return x;
}

double maxAbsDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    double worst = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
        worst = std::max (worst, std::abs ((double) a[i] - (double) b[i]));
    return worst;
}

std::vector<float> runClipper (ClipperSettings s, std::vector<float> x, int blockSize)
{
    Clipper c;
    c.prepare (1);
    c.setSettings (s);
    for (int start = 0; start < (int) x.size(); start += blockSize)
    {
        float* io[1] { x.data() + start };
        c.process (io, 1, std::min (blockSize, (int) x.size() - start));
    }
    return x;
}
} // namespace

TEST_CASE ("Clipper matches the Python reference", "[clipper][golden]")
{
    const auto x = clipperInput();
    const auto hard = runClipper ({ -1.0, 0.0, 0.0 }, x, 333);
    const auto soft = runClipper ({ -1.0, 0.5, 3.0 }, x, 333);
    const auto expectedHard = cirrus::test::loadGolden ("clipper/hard", 1).channels[0];
    const auto expectedSoft = cirrus::test::loadGolden ("clipper/soft", 1).channels[0];
    REQUIRE (hard.size() == expectedHard.size());
    CHECK (cirrus::test::goldenDelta ("clipper/hard", maxAbsDiff (hard, expectedHard), 1e-6) < 1e-6);
    CHECK (cirrus::test::goldenDelta ("clipper/soft", maxAbsDiff (soft, expectedSoft), 1e-6) < 1e-6);
}

TEST_CASE ("Clipper inside the oversampled block matches the Python reference", "[clipper][golden]")
{
    const auto program = cirrus::test::program (48000);
    std::vector<float> l (program[0].begin(), program[0].begin() + 4096), r (program[1].begin(), program[1].begin() + 4096);
    for (auto* ch : { &l, &r })
        for (auto& v : *ch)
            v = (float) ((double) v * 4.0);

    OversampledBlock block;
    block.prepare (48000.0, 500, 2, OversamplingMode::linearPhase, Clipper::latencyOversampled);
    CHECK (block.latencySamples() == 90);
    Clipper clipper;
    clipper.prepare (2);
    clipper.setSettings ({ -1.0, 0.0, 0.0 });
    for (int start = 0; start < 4096; start += 500)
    {
        float* io[2] { l.data() + start, r.data() + start };
        block.process (io, std::min (500, 4096 - start), [&] (float* const* os, int ch, int n) { clipper.process (os, ch, n); });
    }
    const auto expected = cirrus::test::loadGolden ("clipper/hard_in_block_48000", 2);
    CHECK (cirrus::test::goldenDelta ("clipper/hard_in_block_48000", std::max (maxAbsDiff (l, expected.channels[0]), maxAbsDiff (r, expected.channels[1])), 1e-6)
           < 1e-6);
}

TEST_CASE ("Clipper output never exceeds the ceiling", "[clipper]")
{
    std::mt19937 rng (4);
    std::normal_distribution<float> dist (0.0f, 3.0f);
    std::vector<float> x (50000);
    for (auto& v : x)
        v = dist (rng);
    const double ceiling = std::pow (10.0, -1.0 / 20.0);
    for (double knee : { 0.0, 0.5, 1.0 })
        for (float v : runClipper ({ -1.0, knee, 6.0 }, x, 512))
            REQUIRE (std::abs ((double) v) <= ceiling);
}

TEST_CASE ("Clipper is a pure delay below the knee", "[clipper]")
{
    std::vector<float> x (20000);
    for (int i = 0; i < 20000; ++i)
        x[(std::size_t) i] = (float) (0.3 * std::sin (2.0 * std::numbers::pi * 0.01 * i) + 0.2 * std::sin (2.0 * std::numbers::pi * 0.07 * i));
    const auto y = runClipper ({ -1.0, 0.0, 0.0 }, x, 256);
    double worst = 0.0;
    for (int i = 100; i < 20000 - Clipper::latencyOversampled; ++i)
        worst = std::max (worst, std::abs ((double) y[(std::size_t) (i + Clipper::latencyOversampled)] - x[(std::size_t) i]));
    CHECK (worst < 2e-3);
}

TEST_CASE ("Clipper clamps settings and resets", "[clipper]")
{
    Clipper c;
    c.prepare (1);
    c.setSettings ({ 6.0, 2.0, 99.0 });
    CHECK (c.settings().ceilingDb == 0.0);
    CHECK (c.settings().knee == 1.0);
    CHECK (c.settings().driveDb == 36.0);

    c.setSettings ({});
    std::vector<float> loud (64, 0.9f), silent (64, 0.0f);
    float* a[1] { loud.data() };
    c.process (a, 1, 64);
    c.reset();
    float* b[1] { silent.data() };
    c.process (b, 1, 64);
    for (float v : silent)
        CHECK (v == 0.0f);
}
