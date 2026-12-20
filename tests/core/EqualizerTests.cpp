// Tests for cirrus::core::Equalizer (issue #32).

#include "Golden.h"
#include "TestSignals.h"

#include <cirrus/core/Equalizer.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <vector>

using cirrus::core::Biquad;
using cirrus::core::EqBand;
using cirrus::core::Equalizer;
using cirrus::core::EqKind;
using cirrus::core::EqPlacement;
using cirrus::core::EqSettings;

namespace
{
using Planar = std::vector<std::vector<float>>;

Planar programFrom (int rate, int startSeconds, int seconds)
{
    const auto program = cirrus::test::program (rate);
    Planar x (2);
    for (int ch = 0; ch < 2; ++ch)
        x[(std::size_t) ch].assign (program[(std::size_t) ch].begin() + startSeconds * rate,
                                    program[(std::size_t) ch].begin() + (startSeconds + seconds) * rate);
    return x;
}

void run (Equalizer& eq, Planar& x, int blockSize)
{
    const int n = (int) x[0].size();
    std::vector<float*> ptrs (x.size());
    for (int start = 0; start < n; start += blockSize)
    {
        for (std::size_t ch = 0; ch < x.size(); ++ch)
            ptrs[ch] = x[ch].data() + start;
        eq.process (ptrs.data(), (int) x.size(), std::min (blockSize, n - start));
    }
}

EqBand band (EqKind kind, double freq, double gain, double q, EqPlacement place = EqPlacement::stereo)
{
    return { true, kind, freq, gain, q, place };
}

double magnitudeDb (const Biquad& s, double freq, double rate)
{
    const auto z = std::polar (1.0, -2.0 * std::numbers::pi * freq / rate);
    const auto h = (s.b0 + s.b1 * z + s.b2 * z * z) / (1.0 + s.a1 * z + s.a2 * z * z);
    return 20.0 * std::log10 (std::abs (h));
}
} // namespace

TEST_CASE ("Equalizer matches the Python reference", "[eq][golden]")
{
    // golden.EQ_BANDS
    EqSettings s;
    s.bands = { band (EqKind::highPass, 30.0, 0.0, 0.7071),
                band (EqKind::lowShelf, 120.0, 2.0, 0.7, EqPlacement::mid),
                band (EqKind::bell, 400.0, -3.0, 1.2),
                band (EqKind::bell, 3000.0, 2.5, 0.9, EqPlacement::side),
                band (EqKind::highShelf, 10000.0, 3.0, 0.7),
                band (EqKind::bell, 16000.0, -4.0, 2.0, EqPlacement::left),
                band (EqKind::lowPass, 19000.0, 0.0, 0.7071, EqPlacement::right),
                band (EqKind::bell, 1000.0, 0.0, 1.0) };
    for (int rate : { 44100, 48000, 96000 })
    {
        const std::string name = "eq/eight_" + std::to_string (rate);
        INFO (name);
        Equalizer eq;
        eq.prepare (rate, 2);
        eq.setSettings (s);
        eq.reset();
        auto x = programFrom (rate, 1, 1);
        run (eq, x, 441);
        const auto expected = cirrus::test::loadGolden (name, 2);
        CHECK (cirrus::test::goldenDelta (name, cirrus::test::maxAbsDifference (x, expected.channels), 1e-6) < 1e-6);
    }
}

TEST_CASE ("Equalizer sections are stable and matched at DC and Nyquist", "[eq]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (auto kind : { EqKind::bell, EqKind::lowShelf, EqKind::highShelf, EqKind::lowPass, EqKind::highPass })
            for (double f : { 20.0, 100.0, 1000.0, 5000.0, 12000.0, 16000.0, 20000.0 })
                for (double g : { -24.0, -6.0, 3.0, 24.0 })
                    for (double q : { 0.1, 0.707, 4.0, 18.0 })
                    {
                        const auto s = Equalizer::design (kind, f, g, q, rate);
                        // Poles inside the unit circle: |a2| < 1 and |a1| < 1 + a2.
                        REQUIRE (std::abs (s.a2) < 1.0);
                        REQUIRE (std::abs (s.a1) < 1.0 + s.a2);
                        if (kind == EqKind::bell)
                        {
                            // The analogue bell is 0 dB at DC and Nyquist-far frequencies tend to 0 dB too;
                            // the matched section is exact at DC.
                            REQUIRE (magnitudeDb (s, 1e-6, rate) == Catch::Approx (0.0).margin (1e-6));
                        }
                    }
    // A matched bell is exact at its centre up to fs / 4 (8 kHz here) and close above it:
    // the analogue bell at 12 kHz, Q 0.7, is +6 dB, the matched section within 0.15 dB.
    CHECK (magnitudeDb (Equalizer::design (EqKind::bell, 8000.0, 6.0, 0.7, 44100.0), 8000.0, 44100.0)
           == Catch::Approx (6.0).margin (1e-6));
    const auto bell = Equalizer::design (EqKind::bell, 12000.0, 6.0, 0.7, 44100.0);
    CHECK (magnitudeDb (bell, 12000.0, 44100.0) == Catch::Approx (6.0).margin (0.15));
    // And a cut is the inverse of the boost.
    const auto cut = Equalizer::design (EqKind::bell, 12000.0, -6.0, 0.7, 44100.0);
    for (double f : { 100.0, 5000.0, 12000.0, 18000.0 })
        CHECK (magnitudeDb (cut, f, 44100.0) == Catch::Approx (-magnitudeDb (bell, f, 44100.0)).margin (1e-9));
}

TEST_CASE ("Equalizer neutral settings return the input bit for bit", "[eq]")
{
    EqSettings flat;  // all bands disabled
    EqSettings zero;
    zero.bands[0] = band (EqKind::bell, 1000.0, 0.0, 1.0);
    zero.bands[1] = band (EqKind::highShelf, 8000.0, 0.0, 0.7, EqPlacement::side);
    zero.bands[2] = band (EqKind::highPass, 30.0, 0.0, 0.7);
    zero.bands[2].enabled = false;
    for (const auto& s : { flat, zero })
    {
        Equalizer eq;
        eq.prepare (48000.0, 2);
        eq.setSettings (s);
        eq.reset();
        auto x = programFrom (48000, 0, 1);
        const auto in = x;
        run (eq, x, 512);
        CHECK (x == in);
    }
}

TEST_CASE ("Equalizer placements touch only their part of the signal", "[eq]")
{
    for (auto place : { EqPlacement::left, EqPlacement::right, EqPlacement::mid, EqPlacement::side })
    {
        Equalizer eq;
        eq.prepare (48000.0, 2);
        EqSettings s;
        s.bands[0] = band (EqKind::bell, 2000.0, 9.0, 0.8, place);
        eq.setSettings (s);
        eq.reset();
        auto x = programFrom (48000, 0, 1);
        const auto in = x;
        run (eq, x, 512);
        double untouched = 0.0, changed = 0.0;
        for (std::size_t i = 0; i < x[0].size(); ++i)
        {
            const double l = x[0][i], r = x[1][i], l0 = in[0][i], r0 = in[1][i];
            const double same = place == EqPlacement::left ? r - r0 : place == EqPlacement::right ? l - l0
                              : place == EqPlacement::mid  ? (l - r) - (l0 - r0)
                                                           : (l + r) - (l0 + r0);
            untouched = std::max (untouched, std::abs (same));
            changed = std::max (changed, std::max (std::abs (l - l0), std::abs (r - r0)));
        }
        CHECK (untouched < 1e-6);
        CHECK (changed > 0.01);
    }
}

TEST_CASE ("Equalizer changes glide, and a band glided to 0 dB drops out exactly", "[eq]")
{
    Equalizer eq;
    eq.prepare (48000.0, 1);
    EqSettings s;
    s.bands[0] = band (EqKind::bell, 1000.0, 0.0, 1.0);
    eq.setSettings (s);
    eq.reset();
    Planar x { std::vector<float> (48000) };
    for (int i = 0; i < 48000; ++i)
        x[0][(std::size_t) i] = (float) (0.25 * std::sin (2.0 * std::numbers::pi * 1000.0 * i / 48000.0));
    const auto in = x;
    std::vector<float*> ptrs (1);
    for (int start = 0, k = 0; start < 48000; start += 480, ++k)
    {
        // Every 10 ms swing the gain between +12 and -12 dB, then turn the band off for the last 0.2 s.
        s.bands[0].gainDb = k % 2 == 0 ? 12.0 : -12.0;
        s.bands[0].enabled = start < 38400;
        eq.setSettings (s);
        ptrs[0] = x[0].data() + start;
        eq.process (ptrs.data(), 1, 480);
    }
    double maxStep = 0.0;
    for (std::size_t i = 1; i < x[0].size(); ++i)
        maxStep = std::max (maxStep, std::abs ((double) x[0][i] - x[0][i - 1]));
    // The tone at +12 dB (amplitude 1.0) steps by at most 2 pi 1000 / 48000 = 0.13 per sample.
    CHECK (maxStep < 0.16);
    for (std::size_t i = 38400 + 2400; i < 48000; ++i)
        REQUIRE (x[0][i] == in[0][i]);
}

TEST_CASE ("Equalizer mutes non-finite frames, which do not stay in the filters", "[eq]")
{
    Equalizer eq;
    eq.prepare (48000.0, 2);
    EqSettings s;
    s.bands[0] = band (EqKind::bell, 2000.0, 6.0, 1.0);
    eq.setSettings (s);
    auto x = programFrom (48000, 0, 1);
    x[0][1000] = std::numeric_limits<float>::quiet_NaN();
    x[1][2000] = std::numeric_limits<float>::infinity();
    run (eq, x, 512);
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

TEST_CASE ("Equalizer clamps settings and rejects bad arguments", "[eq]")
{
    Equalizer eq;
    eq.prepare (44100.0, 2);
    EqSettings s;
    s.bands[0] = band (EqKind::bell, 5.0, 40.0, 0.01);
    s.bands[1] = band (EqKind::lowPass, 30000.0, 0.0, 100.0);
    eq.setSettings (s);
    CHECK (eq.settings().bands[0].freqHz == 20.0);
    CHECK (eq.settings().bands[0].gainDb == 24.0);
    CHECK (eq.settings().bands[0].q == 0.1);
    CHECK (eq.settings().bands[1].freqHz == 20000.0);
    CHECK (eq.settings().bands[1].q == 18.0);
    CHECK (eq.latencySamples() == 0);
    CHECK_THROWS_AS (eq.prepare (0.0, 2), std::invalid_argument);
    CHECK_THROWS_AS (eq.prepare (48000.0, 0), std::invalid_argument);
}
