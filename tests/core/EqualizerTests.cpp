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
#include <string>
#include <utility>
#include <vector>

using cirrus::core::Biquad;
using cirrus::core::EqBand;
using cirrus::core::Equalizer;
using cirrus::core::EqKind;
using cirrus::core::EqPhase;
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

EqSettings goldenBands()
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
    return s;
}

TEST_CASE ("Equalizer matches the Python reference", "[eq][golden]")
{
    const auto s = goldenBands();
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
    CHECK_THROWS_AS (eq.prepare (48000.0, 3), std::invalid_argument);
}

// Linear phase ------------------------------------------------------------------------------

namespace
{
int linearLatency (double rate)
{
    return rate <= 50000.0 ? 5120 : rate <= 100000.0 ? 10240 : 20480;
}
} // namespace

TEST_CASE ("Equalizer in linear phase matches the Python reference", "[eq][golden]")
{
    const auto s = goldenBands();
    for (auto [rate, channels] : { std::pair { 48000, 2 }, std::pair { 96000, 2 }, std::pair { 44100, 1 } })
    {
        const std::string name = channels == 1 ? "eq/linear_mono_" + std::to_string (rate)
                                               : "eq/linear_eight_" + std::to_string (rate);
        INFO (name);
        Equalizer eq;
        eq.prepare (rate, channels, EqPhase::linear);
        eq.setSettings (s);
        eq.reset();
        auto x = programFrom (rate, 1, 1);
        x.resize ((std::size_t) channels);
        run (eq, x, 441);
        const auto expected = cirrus::test::loadGolden (name, channels);
        CHECK (cirrus::test::goldenDelta (name, cirrus::test::maxAbsDifference (x, expected.channels), 1e-6) < 1e-6);
    }
}

TEST_CASE ("Equalizer latency depends only on the phase mode", "[eq]")
{
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        Equalizer eq;
        eq.prepare (rate, 2);
        CHECK (eq.latencySamples() == 0);
        eq.prepare (rate, 2, EqPhase::linear);
        CHECK (eq.latencySamples() == linearLatency (rate));
        eq.setSettings (goldenBands());
        CHECK (eq.latencySamples() == linearLatency (rate));
    }
}

TEST_CASE ("Equalizer in linear phase is neutral bit for bit after its latency", "[eq]")
{
    // Off bands, 0 dB bands, and a redesign that leaves the EQ neutral (a kind change on an
    // off band) must all give the input delayed, exactly.
    EqSettings s;
    s.bands[0] = band (EqKind::bell, 1000.0, 0.0, 1.0, EqPlacement::mid);
    s.bands[1] = band (EqKind::highPass, 30.0, 0.0, 0.7);
    s.bands[1].enabled = false;
    for (int channels : { 1, 2 })
    {
        Equalizer eq;
        eq.prepare (48000.0, channels, EqPhase::linear);
        eq.setSettings (s);
        eq.reset();
        auto x = programFrom (48000, 0, 1);
        x.resize ((std::size_t) channels);
        const auto in = x;
        std::vector<float*> ptrs ((std::size_t) channels);
        auto changed = s;
        for (int start = 0; start < 48000; start += 500)
        {
            changed.bands[1].kind = (start / 500) % 2 == 0 ? EqKind::lowPass : EqKind::highPass;
            eq.setSettings (changed);
            for (int ch = 0; ch < channels; ++ch)
                ptrs[(std::size_t) ch] = x[(std::size_t) ch].data() + start;
            eq.process (ptrs.data(), channels, std::min (500, 48000 - start));
        }
        const int latency = eq.latencySamples();
        for (int ch = 0; ch < channels; ++ch)
        {
            for (int i = 0; i < latency; ++i)
                REQUIRE (x[(std::size_t) ch][(std::size_t) i] == 0.0f);
            for (int i = latency; i < 48000; ++i)
                REQUIRE (x[(std::size_t) ch][(std::size_t) i] == in[(std::size_t) ch][(std::size_t) (i - latency)]);
        }
    }
}

TEST_CASE ("Equalizer in linear phase: a left band leaves the right channel exact", "[eq]")
{
    Equalizer eq;
    eq.prepare (48000.0, 2, EqPhase::linear);
    EqSettings s;
    s.bands[0] = band (EqKind::bell, 2000.0, 6.0, 1.0, EqPlacement::left);
    eq.setSettings (s);
    eq.reset();
    auto x = programFrom (48000, 0, 1);
    const auto in = x;
    run (eq, x, 512);
    const int latency = eq.latencySamples();
    double changed = 0.0;
    for (int i = latency; i < 48000; ++i)
    {
        REQUIRE (x[1][(std::size_t) i] == in[1][(std::size_t) (i - latency)]);
        changed = std::max (changed, std::abs ((double) x[0][(std::size_t) i] - in[0][(std::size_t) (i - latency)]));
    }
    CHECK (changed > 0.01);
}

TEST_CASE ("Equalizer in linear phase does not depend on the block size", "[eq]")
{
    Planar outs[2];
    int k = 0;
    for (int block : { 37, 512 })
    {
        Equalizer eq;
        eq.prepare (48000.0, 2, EqPhase::linear);
        eq.setSettings (goldenBands());
        eq.reset();
        auto x = programFrom (48000, 0, 1);
        run (eq, x, block);
        outs[k++] = x;
    }
    CHECK (outs[0] == outs[1]);
}

TEST_CASE ("Equalizer in linear phase glides, and sending the same settings again changes nothing", "[eq]")
{
    // Every 10 ms swing a bell between +12 and -12 dB on a tone, then switch it off. Once
    // sent, the settings are sent again every 64 samples to a second EQ: the outputs must match.
    Equalizer once, repeated;
    EqSettings s;
    s.bands[0] = band (EqKind::bell, 1000.0, 0.0, 1.0, EqPlacement::mid);
    for (auto* eq : { &once, &repeated })
    {
        eq->prepare (48000.0, 2, EqPhase::linear);
        eq->setSettings (s);
        eq->reset();
    }
    Planar a (2, std::vector<float> (48000));
    for (int i = 0; i < 48000; ++i)
        a[0][(std::size_t) i] = a[1][(std::size_t) i] = (float) (0.25 * std::sin (2.0 * std::numbers::pi * 1000.0 * i / 48000.0));
    const auto in = a;
    auto b = a;
    std::vector<float*> pa (2), pb (2);
    for (int start = 0; start < 48000; start += 64)
    {
        if (start % 480 == 0)
        {
            s.bands[0].gainDb = (start / 480) % 2 == 0 ? 12.0 : -12.0;
            s.bands[0].enabled = start < 38400;
            once.setSettings (s);
        }
        repeated.setSettings (s);
        for (int ch = 0; ch < 2; ++ch)
        {
            pa[(std::size_t) ch] = a[(std::size_t) ch].data() + start;
            pb[(std::size_t) ch] = b[(std::size_t) ch].data() + start;
        }
        const int n = std::min (64, 48000 - start);
        once.process (pa.data(), 2, n);
        repeated.process (pb.data(), 2, n);
    }
    CHECK (a == b);
    double maxStep = 0.0;
    for (std::size_t i = 1; i < 48000; ++i)
        maxStep = std::max (maxStep, std::abs ((double) a[0][i] - a[0][i - 1]));
    CHECK (maxStep < 0.16);  // the tone at +12 dB steps by up to 0.13 per sample
    // Switched off at 0.8 s: after the latency and the glide, the input delayed, exactly.
    const int latency = once.latencySamples();
    for (std::size_t i = 38400 + (std::size_t) latency + 2048; i < 48000; ++i)
        REQUIRE (a[0][i] == in[0][i - (std::size_t) latency]);
}

TEST_CASE ("Equalizer in linear phase mutes non-finite frames after its latency", "[eq]")
{
    Equalizer eq;
    eq.prepare (48000.0, 2, EqPhase::linear);
    eq.setSettings (goldenBands());
    eq.reset();
    auto x = programFrom (48000, 0, 1);
    x[0][1000] = std::numeric_limits<float>::quiet_NaN();
    x[1][2000] = std::numeric_limits<float>::infinity();
    run (eq, x, 512);
    const auto latency = (std::size_t) eq.latencySamples();
    for (const auto& ch : x)
        for (float v : ch)
            REQUIRE (std::isfinite (v));
    CHECK (x[0][1000 + latency] == 0.0f);
    CHECK (x[1][1000 + latency] == 0.0f);
    CHECK (x[0][2000 + latency] == 0.0f);
    double tail = 0.0;
    for (std::size_t i = 47000; i < 48000; ++i)
        tail = std::max (tail, std::abs ((double) x[0][i]));
    CHECK (tail > 0.01);
}

namespace
{
/** Three seconds of programme in 64-sample callbacks, the settings changing at 0.5 s (a
    glide) and at 1 s (a kind and a placement), through a linear-phase EQ in the given mode.
    From waitFrom on, each callback waits for a design under way, so it lands at the next
    block; before, designs land whenever a worker finishes them. The test runs far faster
    than real time, so without waiting a design could still be under way at the end. */
Planar runChanging (cirrus::core::DesignMode mode, int waitFrom)
{
    Equalizer eq;
    eq.prepare (48000.0, 2, EqPhase::linear, mode);
    auto s = goldenBands();
    eq.setSettings (s);
    eq.reset();
    auto x = programFrom (48000, 0, 3);
    std::vector<float*> ptrs (2);
    for (int start = 0; start < 3 * 48000; start += 64)
    {
        if (start == 24000)
        {
            s.bands[0].gainDb += 4.0;
            s.bands[2].freqHz *= 1.5;
            eq.setSettings (s);
        }
        if (start == 48000)
        {
            s.bands[1].kind = EqKind::lowShelf;
            s.bands[3].placement = EqPlacement::side;
            eq.setSettings (s);
        }
        for (int ch = 0; ch < 2; ++ch)
            ptrs[(std::size_t) ch] = x[(std::size_t) ch].data() + start;
        eq.process (ptrs.data(), 2, 64);
        if (start >= waitFrom)
            eq.waitForDesign();
    }
    return x;
}
} // namespace

TEST_CASE ("Equalizer in linear phase designs on the worker pool and lands on the same output", "[eq][worker]")
{
    using cirrus::core::DesignMode;
    const auto reference = runChanging (DesignMode::synchronous, 0);
    // Once every design has landed the filters are the same, and so is the output, bit for
    // bit: in the last second, whether each design lands at the next block or whenever a
    // worker gets to it.
    for (int waitFrom : { 0, 72000 })
    {
        INFO ("waiting from sample " << waitFrom);
        const auto y = runChanging (DesignMode::background, waitFrom);
        for (std::size_t ch = 0; ch < 2; ++ch)
            for (std::size_t i = 2 * 48000; i < 3 * 48000; ++i)
                REQUIRE (y[ch][i] == reference[ch][i]);
    }
}

TEST_CASE ("The worker pool stops its threads when the last engine leaves", "[eq][worker]")
{
    auto& pool = cirrus::core::WorkerPool::instance();
    {
        std::vector<Equalizer> eqs (6);
        for (auto& eq : eqs)
            eq.prepare (48000.0, 2, EqPhase::linear, cirrus::core::DesignMode::background);
        CHECK (pool.threadCount() >= 1);
        CHECK (pool.threadCount() <= 2);
        // Prepared again in synchronous mode, an engine leaves the pool.
        for (auto& eq : eqs)
            eq.prepare (48000.0, 2, EqPhase::linear);
        CHECK (pool.threadCount() == 0);
        eqs[0].prepare (48000.0, 2, EqPhase::linear, cirrus::core::DesignMode::background);
        CHECK (pool.threadCount() >= 1);
    }
    CHECK (pool.threadCount() == 0);
}
