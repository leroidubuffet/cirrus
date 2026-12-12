#include <cirrus/core/Chain.h>
#include <cirrus/core/Version.h>

#include "TestSignals.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <cstring>
#include <random>
#include <vector>

namespace
{
using cirrus::core::Chain;
using cirrus::core::ChainSettings;
using cirrus::core::Module;
using cirrus::core::MonitorSettings;
using Planar = std::vector<std::vector<float>>;
using Listen = MonitorSettings::Listen;
using Level = MonitorSettings::Level;

constexpr double rate = 48000.0;

/** A hot setting: clipper driven 6 dB, limiter at -1 dBTP, 16-bit dither. Every module acts. */
ChainSettings hot()
{
    ChainSettings s;
    s.clipperOn = true;
    s.clipper = { -0.5, 0.3, 6.0 };
    s.limiterOn = true;
    s.dither = { cirrus::core::OutputFormat::pcm16, true };
    return s;
}

Planar program (double gain, int seconds = 6)
{
    const auto p = cirrus::test::program ((int) rate);
    Planar x (2);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < seconds * (int) rate; ++i)
            x[(std::size_t) c].push_back ((float) (gain * p[(std::size_t) c][(std::size_t) i % p[0].size()]));
    return x;
}

/** Runs a fresh chain over x in blocks of blockSize; returns what it writes. */
Planar render (const Planar& x, const ChainSettings& settings, const MonitorSettings& monitor, int blockSize = 512,
               int maxBlock = 512, Chain* keep = nullptr)
{
    Chain local;
    Chain& chain = keep != nullptr ? *keep : local;
    chain.setSettings (settings);
    chain.prepare ({ rate, maxBlock, 2 });
    chain.setMonitor (monitor);
    auto y = x;
    const int n = (int) y[0].size();
    for (int start = 0; start < n; start += blockSize)
    {
        std::array<float*, 2> ptrs { y[0].data() + start, y[1].data() + start };
        chain.process (ptrs.data(), 2, std::min (blockSize, n - start));
    }
    return y;
}

MonitorSettings listen (Listen l, Module m = Module::limiter, Level level = Level::off)
{
    MonitorSettings mon;
    mon.listen = l;
    mon.deltaModule = m;
    mon.level = level;
    return mon;
}

double shortTermOfTail (const Planar& x, double seconds = 3.0)
{
    cirrus::core::LoudnessMeter meter;
    meter.prepare (rate, 2);
    const int n = (int) x[0].size(), from = n - (int) (seconds * rate);
    const float* ptrs[2] { x[0].data() + from, x[1].data() + from };
    meter.process (ptrs, n - from);
    return meter.shortTerm();
}
} // namespace

TEST_CASE ("Chain latency is constant whatever is switched on", "[chain]")
{
    Chain chain;
    chain.prepare ({ rate, 512, 2 });
    const int total = chain.latencySamples();
    CHECK (chain.moduleLatency (Module::limiter) == 402);
    CHECK (chain.moduleLatency (Module::clipper) > 0);
    CHECK (chain.moduleLatency (Module::dither) == 0);
    CHECK (total == chain.moduleLatency (Module::clipper) + 402);
    for (bool clip : { false, true })
        for (bool lim : { false, true })
        {
            auto s = hot();
            s.clipperOn = clip;
            s.limiterOn = lim;
            chain.setSettings (s);
            CHECK (chain.latencySamples() == total);
        }
}

TEST_CASE ("With every module off the chain is an exact delay", "[chain]")
{
    ChainSettings off;
    off.limiterOn = false;  // clipper off by default, dither inactive for float output
    const auto x = program (0.5, 2);
    Chain chain;
    const auto y = render (x, off, {}, 333, 512, &chain);
    const int d = chain.latencySamples();
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i + (std::size_t) d < x[0].size(); ++i)
            REQUIRE (y[(std::size_t) c][i + (std::size_t) d] == x[(std::size_t) c][i]);

    // The host's bypass is the same delay.
    auto b = x;
    std::array<float*, 2> ptrs { b[0].data(), b[1].data() };
    chain.reset();
    chain.processBypassed (ptrs.data(), 2, (int) b[0].size());
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i + (std::size_t) d < x[0].size(); ++i)
            REQUIRE (b[(std::size_t) c][i + (std::size_t) d] == x[(std::size_t) c][i]);
}

TEST_CASE ("A is the input lined up with B", "[chain][monitor]")
{
    const auto x = program (2.0, 2);
    Chain chain;
    const auto a = render (x, hot(), listen (Listen::input), 512, 512, &chain);
    const int d = chain.latencySamples();
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i + (std::size_t) d < x[0].size(); ++i)
            REQUIRE (a[(std::size_t) c][i + (std::size_t) d] == x[(std::size_t) c][i]);
}

TEST_CASE ("Module deltas add up to the difference between B and A", "[chain][monitor]")
{
    // A + delta(clipper) + delta(limiter) + delta(dither) = B, sample for sample: each delta is
    // its module's output minus its input, both lined up with the chain output.
    const auto x = program (2.0, 3);
    const auto b = render (x, hot(), listen (Listen::output));
    auto sum = render (x, hot(), listen (Listen::input));
    for (Module m : { Module::clipper, Module::limiter, Module::dither })
    {
        const auto d = render (x, hot(), listen (Listen::delta, m));
        double energy = 0.0;
        for (int c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < x[0].size(); ++i)
            {
                sum[(std::size_t) c][i] += d[(std::size_t) c][i];
                energy += (double) d[(std::size_t) c][i] * d[(std::size_t) c][i];
            }
        CHECK (energy > 0.0);  // every module does something to this signal
    }
    double worst = 0.0;
    for (int c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < x[0].size(); ++i)
            worst = std::max (worst, std::abs ((double) sum[(std::size_t) c][i] - b[(std::size_t) c][i]));
    CHECK (worst < 1e-5);
}

TEST_CASE ("The delta of a module that is off is silence", "[chain][monitor]")
{
    auto s = hot();
    s.clipperOn = false;
    const auto d = render (program (2.0, 2), s, listen (Listen::delta, Module::clipper));
    for (const auto& ch : d)
        for (float v : ch)
            REQUIRE (v == 0.0f);
}

TEST_CASE ("Loudness match brings B to A's short-term loudness", "[chain][monitor]")
{
    // Quiet input, driven hard: B is several LU louder than A until matched.
    const auto x = program (0.25, 12);
    const auto a = render (x, hot(), listen (Listen::input));
    const auto raw = render (x, hot(), listen (Listen::output));
    const auto matched = render (x, hot(), listen (Listen::output, Module::limiter, Level::matched));
    const double la = shortTermOfTail (a), lraw = shortTermOfTail (raw), lmatched = shortTermOfTail (matched);
    INFO ("A " << la << ", B " << lraw << ", B matched " << lmatched);
    REQUIRE (lraw - la > 3.0);
    CHECK (std::abs (lmatched - la) < 0.5);
}

TEST_CASE ("The match is frozen while comparing", "[chain][monitor]")
{
    Chain chain;
    const auto x = program (0.25, 8);
    render (x, hot(), listen (Listen::output, Module::limiter, Level::matched), 512, 512, &chain);
    const double settled = chain.matchGainDb();
    REQUIRE (settled < -3.0);

    // Listening to A, with material at a different level: the match does not move.
    const auto y = program (0.05, 4);
    auto io = y;
    chain.setMonitor (listen (Listen::input, Module::limiter, Level::matched));
    for (std::size_t start = 0; start < io[0].size(); start += 512)
    {
        std::array<float*, 2> ptrs { io[0].data() + start, io[1].data() + start };
        chain.process (ptrs.data(), 2, (int) std::min<std::size_t> (512, io[0].size() - start));
    }
    CHECK (chain.matchGainDb() == settled);

    // The explicit freeze holds it on B too.
    auto mon = listen (Listen::output, Module::limiter, Level::matched);
    mon.freeze = true;
    chain.setMonitor (mon);
    io = y;
    for (std::size_t start = 0; start < io[0].size(); start += 512)
    {
        std::array<float*, 2> ptrs { io[0].data() + start, io[1].data() + start };
        chain.process (ptrs.data(), 2, (int) std::min<std::size_t> (512, io[0].size() - start));
    }
    CHECK (chain.matchGainDb() == settled);
}

TEST_CASE ("Platform preview applies the platform's own gain to A and to B", "[chain][monitor]")
{
    Chain chain;
    auto mon = listen (Listen::output, Module::limiter, Level::platform);
    mon.platform = { -14.0, true, 1.0 };  // Spotify's rule
    const auto x = program (1.0, 10);
    render (x, hot(), mon, 512, 512, &chain);
    const auto& in = chain.inputMeter();
    const auto& out = chain.outputMeter();
    CHECK (chain.platformGainDb (true) == Catch::Approx (cirrus::core::normalizationGainDb (in.integrated(), in.truePeak(), mon.platform)).margin (0.25));
    CHECK (chain.platformGainDb (false) == Catch::Approx (cirrus::core::normalizationGainDb (out.integrated(), out.truePeak(), mon.platform)).margin (0.25));
    CHECK (chain.platformGainDb (false) < 0.0);  // the limited master is louder than -14 LUFS: turned down
    CHECK (chain.platformGainDb (true) > chain.platformGainDb (false));  // A is quieter than B, so turned down less
}

TEST_CASE ("Playback normalization follows the platform's rule", "[chain][monitor]")
{
    using cirrus::core::normalizationGainDb;
    const cirrus::core::PlaybackNormalization spotify { -14.0, true, 1.0 }, apple { -16.0, false, 0.0 };
    CHECK (normalizationGainDb (-8.0, -1.0, spotify) == Catch::Approx (-6.0));
    CHECK (normalizationGainDb (-20.0, -5.0, spotify) == Catch::Approx (4.0));  // Spotify's own example
    CHECK (normalizationGainDb (-20.0, -10.0, spotify) == Catch::Approx (6.0));
    CHECK (normalizationGainDb (-20.0, -0.5, spotify) == Catch::Approx (0.0));
    CHECK (normalizationGainDb (-10.0, -1.0, apple) == Catch::Approx (-6.0));
    CHECK (normalizationGainDb (-20.0, -10.0, apple) == Catch::Approx (0.0));  // not documented to raise
    CHECK (normalizationGainDb (-std::numeric_limits<double>::infinity(), -100.0, spotify) == 0.0);
}

TEST_CASE ("Blocks longer than prepared are processed in full", "[chain]")
{
    const auto x = program (2.0, 1);
    const auto small = render (x, hot(), {}, 256, 256);
    const auto large = render (x, hot(), {}, 4096, 256);
    CHECK (small == large);
}

TEST_CASE ("Version string matches the project version", "[version]")
{
    CHECK (std::strcmp (cirrus::core::versionString(), "0.1.0") == 0);
}
