// Tests for cirrus::core::OversampledBlock (issue #17, ADR 0001).

#include "Golden.h"
#include "TestSignals.h"

#include <cirrus/core/OversampledBlock.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <numbers>
#include <string>
#include <vector>

using cirrus::core::OversampledBlock;
using cirrus::core::OversamplingMode;
using Catch::Approx;

namespace
{
const char* modeName (OversamplingMode m) { return m == OversamplingMode::linearPhase ? "linear" : "iir"; }

std::vector<float> goldenInput()
{
    auto x = cirrus::test::lcgNoise (2048, 3);
    for (auto& v : x)
        v *= 0.5f;
    return x;
}

double maxAbsDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    double worst = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
        worst = std::max (worst, std::abs ((double) a[i] - (double) b[i]));
    return worst;
}
} // namespace

TEST_CASE ("Oversampling factor follows ADR 0001", "[oversampling]")
{
    CHECK (cirrus::core::oversamplingFactor (44100.0) == 4);
    CHECK (cirrus::core::oversamplingFactor (48000.0) == 4);
    CHECK (cirrus::core::oversamplingFactor (88200.0) == 2);
    CHECK (cirrus::core::oversamplingFactor (96000.0) == 2);
    CHECK (cirrus::core::oversamplingFactor (176400.0) == 1);
    CHECK (cirrus::core::oversamplingFactor (192000.0) == 1);
}

TEST_CASE ("Reported latency", "[oversampling]")
{
    OversampledBlock b;
    b.prepare (44100.0, 512, 2, OversamplingMode::linearPhase);
    CHECK (b.latencySamples() == 89);
    b.prepare (48000.0, 512, 2, OversamplingMode::linearPhase);
    CHECK (b.latencySamples() == 89);
    b.prepare (96000.0, 512, 2, OversamplingMode::linearPhase);
    CHECK (b.latencySamples() == 81);
    b.prepare (192000.0, 512, 2, OversamplingMode::linearPhase);
    CHECK (b.latencySamples() == 0);
    b.prepare (48000.0, 512, 2, OversamplingMode::lowLatency);
    CHECK (b.latencySamples() == 0);
}

TEST_CASE ("Oversampled block matches the Python reference", "[oversampling][golden]")
{
    const int fs = GENERATE (44100, 96000);
    const auto mode = GENERATE (OversamplingMode::linearPhase, OversamplingMode::lowLatency);
    const std::string base = std::string ("oversampling/") + modeName (mode) + "_" + std::to_string (fs);
    INFO (base);

    OversampledBlock b;
    b.prepare (fs, 300, 1, mode);
    const auto x = goldenInput();

    // Uneven blocks exercise the filter histories across calls.
    std::vector<float> up, roundTrip;
    for (int start = 0; start < (int) x.size(); start += 300)
    {
        const int n = std::min (300, (int) x.size() - start);
        std::vector<float> block (x.begin() + start, x.begin() + start + n);
        float* io[1] { block.data() };
        const int osn = b.upsample (io, n);
        up.insert (up.end(), b.oversampledChannels()[0], b.oversampledChannels()[0] + osn);
        b.downsample (io, n);
        roundTrip.insert (roundTrip.end(), block.begin(), block.end());
    }

    const auto expectedUp = cirrus::test::loadGolden (base + "_up", 1).channels[0];
    const auto expectedRoundTrip = cirrus::test::loadGolden (base + "_round_trip", 1).channels[0];
    REQUIRE (up.size() == expectedUp.size());
    REQUIRE (roundTrip.size() == expectedRoundTrip.size());
    CHECK (cirrus::test::goldenDelta (base + "_up", maxAbsDiff (up, expectedUp), 1e-6) < 1e-6);
    CHECK (cirrus::test::goldenDelta (base + "_round_trip", maxAbsDiff (roundTrip, expectedRoundTrip), 1e-6) < 1e-6);
}

TEST_CASE ("Linear-phase round trip is a pure delay of the reported latency", "[oversampling]")
{
    const int fs = GENERATE (44100, 48000, 96000);
    INFO ("sample rate " << fs);
    OversampledBlock b;
    b.prepare (fs, 512, 2, OversamplingMode::linearPhase);
    const int latency = b.latencySamples();

    const int n = 8192;
    std::vector<float> x (n), left (n), right (n);
    for (int i = 0; i < n; ++i)
        x[(std::size_t) i] = (float) (0.5 * std::sin (2.0 * std::numbers::pi * 1000.0 * i / fs)
                                      + 0.3 * std::sin (2.0 * std::numbers::pi * 15000.0 * i / fs));
    left = right = x;
    for (int start = 0; start < n; start += 512)
    {
        float* io[2] { left.data() + start, right.data() + start };
        b.process (io, 512, [] (float* const*, int, int) {});
    }

    double worst = 0.0;
    for (int i = 2000; i < n - latency; ++i)
        worst = std::max ({ worst, std::abs ((double) left[(std::size_t) (i + latency)] - x[(std::size_t) i]),
                            std::abs ((double) right[(std::size_t) (i + latency)] - x[(std::size_t) i]) });
    // Float storage at the top rate limits this to about -130 dBFS.
    CHECK (20.0 * std::log10 (worst) < -110.0);
}

TEST_CASE ("Oversampled processing sees the higher rate", "[oversampling]")
{
    OversampledBlock b;
    b.prepare (48000.0, 256, 2, OversamplingMode::lowLatency);
    CHECK (b.oversampledRate() == 192000.0);

    std::vector<float> l (256, 0.25f), r (256, -0.25f);
    float* io[2] { l.data(), r.data() };
    int seenChannels = 0, seenSamples = 0;
    b.process (io, 256, [&] (float* const* os, int channels, int samples)
    {
        seenChannels = channels;
        seenSamples = samples;
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < samples; ++i)
                os[c][i] = 0.0f;  // processing in the oversampled domain reaches the output
    });
    CHECK (seenChannels == 2);
    CHECK (seenSamples == 1024);
    for (float v : l)
        CHECK (std::abs (v) < 1e-6f);
}

TEST_CASE ("Reset clears the filter state", "[oversampling]")
{
    const auto mode = GENERATE (OversamplingMode::linearPhase, OversamplingMode::lowLatency);
    OversampledBlock b;
    b.prepare (48000.0, 64, 1, mode);
    std::vector<float> loud (64, 0.9f), silent (64, 0.0f);
    float* io[1] { loud.data() };
    b.process (io, 64, [] (float* const*, int, int) {});
    b.reset();
    float* s[1] { silent.data() };
    b.process (s, 64, [] (float* const*, int, int) {});
    for (float v : silent)
        CHECK (v == 0.0f);
}

TEST_CASE ("Oversampled block rejects bad arguments", "[oversampling]")
{
    OversampledBlock b;
    CHECK_THROWS_AS (b.prepare (0.0, 512, 2, OversamplingMode::linearPhase), std::invalid_argument);
    CHECK_THROWS_AS (b.prepare (48000.0, 0, 2, OversamplingMode::linearPhase), std::invalid_argument);
    CHECK_THROWS_AS (b.prepare (48000.0, 512, 9, OversamplingMode::linearPhase), std::invalid_argument);
}
