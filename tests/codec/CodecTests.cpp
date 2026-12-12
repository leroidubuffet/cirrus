// Tests for the codec round trip (issue #22): alignment, fidelity, reporting.

#include "TestSignals.h"

#include <cirrus/codec/Codec.h>
#include <cirrus/codec/Resampler.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <numbers>
#include <string>
#include <vector>

using namespace cirrus::codec;

namespace
{
using Planar = std::vector<std::vector<float>>;

/** 3 s of stereo music-like material: the test program's noise, low-passed so codecs keep most of it. */
Planar material (int rate)
{
    const auto p = cirrus::test::program (rate);
    Planar x (2, std::vector<float> ((std::size_t) (3 * rate)));
    for (int c = 0; c < 2; ++c)
    {
        double y1 = 0.0, y2 = 0.0;
        for (int i = 0; i < 3 * rate; ++i)
        {
            // Two one-pole low-passes near 4 kHz, then a 300 Hz tone so there is something tonal.
            const double a = std::exp (-2.0 * std::numbers::pi * 4000.0 / rate);
            y1 = (1.0 - a) * p[(std::size_t) c][(std::size_t) i] + a * y1;
            y2 = (1.0 - a) * y1 + a * y2;
            x[(std::size_t) c][(std::size_t) i] = (float) (0.8 * y2 + 0.2 * std::sin (2.0 * std::numbers::pi * 300.0 * i / rate));
        }
    }
    return x;
}

/** The lag (decoded relative to input) with the highest correlation, searched over +-maxLag. */
int bestLag (const std::vector<float>& input, const std::vector<float>& decoded, int maxLag)
{
    double best = -1e300;
    int bestAt = 0;
    const int n = (int) input.size();
    for (int lag = -maxLag; lag <= maxLag; ++lag)
    {
        double acc = 0.0;
        for (int i = std::max (0, -lag) + 2000; i < std::min (n, n - lag) - 2000; ++i)
            acc += (double) input[(std::size_t) i] * decoded[(std::size_t) (i + lag)];
        if (acc > best)
        {
            best = acc;
            bestAt = lag;
        }
    }
    return bestAt;
}

/** Error relative to the signal, in dB, away from the edges. */
double deltaDb (const std::vector<float>& input, const std::vector<float>& decoded)
{
    double s = 0.0, e = 0.0;
    for (std::size_t i = 4000; i + 4000 < input.size(); ++i)
    {
        s += (double) input[i] * input[i];
        const double d = (double) decoded[i] - input[i];
        e += d * d;
    }
    return 10.0 * std::log10 (e / s);
}
} // namespace

TEST_CASE ("Resampler round trip is transparent in the audio band", "[codec][resampler]")
{
    for (auto [from, to] : { std::pair { 44100, 48000 }, std::pair { 96000, 48000 }, std::pair { 88200, 48000 } })
    {
        INFO (from << " -> " << to << " -> " << from);
        std::vector<float> x ((std::size_t) from);
        for (int i = 0; i < from; ++i)
            x[(std::size_t) i] = (float) (0.5 * std::sin (2.0 * std::numbers::pi * 997.0 * i / from)
                                          + 0.3 * std::sin (2.0 * std::numbers::pi * 15000.0 * i / from));
        const auto there = resample (x, from, to);
        CHECK (there.size() == (std::size_t) to);
        const auto back = resample (there, to, from);
        REQUIRE (back.size() == x.size());
        double worst = 0.0;
        for (std::size_t i = 1000; i + 1000 < x.size(); ++i)
            worst = std::max (worst, std::abs ((double) back[i] - x[i]));
        CHECK (20.0 * std::log10 (worst) < -90.0);  // no delay, no level change
    }
}

TEST_CASE ("Codec round trip is sample-aligned and faithful", "[codec]")
{
    const auto kind = GENERATE (Kind::opus, Kind::vorbis, Kind::aac);
    const int rate = GENERATE (44100, 48000, 96000);
    if (! available (kind))
        SKIP (name (kind) << " is not available on this platform");
    INFO (name (kind) << " at " << rate << " Hz");

    const auto x = material (rate);
    const auto r = roundTrip (x, rate, { kind, 256 });
    REQUIRE (r.channels.size() == 2);
    REQUIRE (r.channels[0].size() == x[0].size());
    // Windows' AAC encoder tops out at 192 kbps and says so; the others give what was asked.
    if (kind == Kind::aac)
        CHECK ((r.bitrateKbps > 0 && r.bitrateKbps <= 256));
    else
        CHECK (r.bitrateKbps == 256);
    CHECK (r.codecRate == (kind == Kind::opus || rate == 96000 ? 48000 : rate));
    CHECK_FALSE (r.encoder.empty());
    for (int c = 0; c < 2; ++c)
    {
        CHECK (bestLag (x[(std::size_t) c], r.channels[(std::size_t) c], 3000) == 0);
        CHECK (deltaDb (x[(std::size_t) c], r.channels[(std::size_t) c]) < -20.0);
    }
}

TEST_CASE ("Codec round trip reports what it used", "[codec]")
{
    const auto x = material (48000);
    const auto opus = roundTrip (x, 48000, { Kind::opus, 128 });
    CHECK (opus.encoder.find ("libopus") != std::string::npos);
    CHECK (opus.codecRate == 48000);
    CHECK (opus.removedDelay > 0);
    const auto vorbis = roundTrip (x, 48000, { Kind::vorbis, 160 });
    CHECK (vorbis.encoder.find ("Xiph") != std::string::npos);
    CHECK (vorbis.bitrateKbps == 160);
}

TEST_CASE ("Codec round trip rejects bad input", "[codec]")
{
    CHECK_THROWS_AS (roundTrip ({}, 48000, { Kind::opus, 128 }), std::invalid_argument);
    CHECK_THROWS_AS (roundTrip ({ { 0.0f, 0.0f }, { 0.0f } }, 48000, { Kind::opus, 128 }), std::invalid_argument);
    CHECK_THROWS_AS (roundTrip (Planar (2, std::vector<float> (100)), 48000, { Kind::opus, 4 }), std::invalid_argument);
    CHECK_THROWS_AS (roundTrip (Planar (3, std::vector<float> (4800)), 48000, { Kind::opus, 128 }), std::invalid_argument);
}

TEST_CASE ("A steady tone comes back in phase and at level", "[codec]")
{
    const auto kind = GENERATE (Kind::opus, Kind::vorbis, Kind::aac);
    const int rate = GENERATE (44100, 48000);
    if (! available (kind))
        SKIP (name (kind) << " is not available on this platform");
    INFO (name (kind) << " at " << rate << " Hz");

    // Phase and level of a 1 kHz tone (a whole number of cycles in the window), by DFT.
    const double f = 1000.0;
    const int n = 2 * rate;
    Planar x (2, std::vector<float> ((std::size_t) (n + rate)));
    for (int i = 0; i < n + rate; ++i)
        x[0][(std::size_t) i] = x[1][(std::size_t) i] = (float) (0.5 * std::sin (2.0 * std::numbers::pi * f * i / rate + 0.4));
    const auto r = roundTrip (x, rate, { kind, 256 });
    auto bin = [&] (const std::vector<float>& y)
    {
        double re = 0.0, im = 0.0;
        for (int i = rate / 2; i < rate / 2 + n; ++i)
        {
            re += y[(std::size_t) i] * std::cos (2.0 * std::numbers::pi * f * i / rate);
            im -= y[(std::size_t) i] * std::sin (2.0 * std::numbers::pi * f * i / rate);
        }
        return std::pair { std::hypot (re, im), std::atan2 (im, re) };
    };
    const auto [a0, p0] = bin (x[0]);
    const auto [a1, p1] = bin (r.channels[0]);
    const double samples = std::remainder (p1 - p0, 2.0 * std::numbers::pi) / (2.0 * std::numbers::pi * f) * rate;
    INFO ("offset " << samples << " samples, level " << 20.0 * std::log10 (a1 / a0) << " dB");
    CHECK (std::abs (samples) < 0.05);
    CHECK (std::abs (20.0 * std::log10 (a1 / a0)) < 0.1);
}
