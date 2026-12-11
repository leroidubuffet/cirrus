// Tests for true-peak detection in cirrus::core::Limiter and for cirrus::core::TruePeakLimiter (issue #20).

#include "Golden.h"
#include "TestSignals.h"

#include <cirrus/core/Limiter.h>
#include <cirrus/core/LoudnessMeter.h>
#include <cirrus/core/TruePeakLimiter.h>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <functional>
#include <map>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using cirrus::core::Limiter;
using cirrus::core::LimiterSettings;
using cirrus::core::PeakDetection;
using cirrus::core::TruePeakLimiter;

namespace
{
using Planar = std::vector<std::vector<float>>;

Planar goldenInput (int rate)  // must match golden._true_peak_goldens: half of _limiter_input
{
    const auto program = cirrus::test::program (rate);
    const int start = rate * 3 / 2;
    Planar x (2);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < rate / 2; ++i)
            x[(std::size_t) ch].push_back ((float) ((double) program[(std::size_t) ch][(std::size_t) (start + i)] * 4.0));
    return x;
}

template <typename Processor>
void run (Processor& p, Planar& x, int blockSize)
{
    const int n = (int) x[0].size();
    std::vector<float*> ptrs (x.size());
    for (int start = 0; start < n; start += blockSize)
    {
        for (std::size_t ch = 0; ch < x.size(); ++ch)
            ptrs[ch] = x[ch].data() + start;
        p.process (ptrs.data(), (int) x.size(), std::min (blockSize, n - start));
    }
}

double maxDiff (const Planar& a, const std::vector<std::vector<float>>& b)
{
    double worst = 0.0;
    for (std::size_t ch = 0; ch < a.size(); ++ch)
        for (std::size_t i = 0; i < a[ch].size(); ++i)
            worst = std::max (worst, std::abs ((double) a[ch][i] - (double) b[ch][i]));
    return worst;
}

double truePeakDb (const Planar& x, double rate)
{
    cirrus::core::LoudnessMeter meter;
    meter.prepare (rate, (int) x.size());
    std::vector<const float*> ptrs;
    for (const auto& ch : x)
        ptrs.push_back (ch.data());
    meter.process (ptrs.data(), (int) x[0].size());
    return meter.truePeak();
}

// Stress signals in the spirit of reference/cirrus_ref/stress.py: 1 s, faded over 10 ms, flushed.
Planar framed (std::vector<float> l, std::vector<float> r, int rate)
{
    const int fade = rate / 100;
    for (auto* ch : { &l, &r })
    {
        for (int i = 0; i < fade; ++i)
        {
            const float w = (float) (0.5 - 0.5 * std::cos (std::numbers::pi * i / fade));
            (*ch)[(std::size_t) i] *= w;
            (*ch)[ch->size() - 1 - (std::size_t) i] *= w;
        }
        ch->resize (ch->size() + 2048, 0.0f);
    }
    return { l, r };
}

std::map<std::string, Planar> stressSignals (int rate)
{
    std::map<std::string, Planar> s;
    auto mono = [&] (const std::function<double (int)>& f)
    {
        std::vector<float> x ((std::size_t) rate);
        for (int i = 0; i < rate; ++i)
            x[(std::size_t) i] = (float) f (i);
        return framed (x, x, rate);
    };
    for (double f : { 997.0, 10000.0, 19000.0, 20000.0, 21500.0 })
        s["sine " + std::to_string ((int) f)] = mono ([=] (int i) { return 2.0 * std::sin (2.0 * std::numbers::pi * f * i / rate + 0.3); });
    s["quarter-rate pattern"] = mono ([] (int i) { return (i % 4) < 2 ? 2.0 : -2.0; });
    for (double f : { 1000.0, 7000.0 })
        s["square " + std::to_string ((int) f)] = mono ([=] (int i) { return std::sin (2.0 * std::numbers::pi * f * i / rate + 0.1) >= 0.0 ? 2.0 : -2.0; });
    s["chirp"] = mono ([=] (int i)
    {
        const double t = (double) i / rate, top = 0.497 * rate;
        return 3.0 * std::sin (2.0 * std::numbers::pi * (20.0 * t + (top - 20.0) / 2.0 * t * t));
    });

    std::mt19937 rng (11);
    std::normal_distribution<double> normal (0.0, 1.0);
    std::vector<float> l ((std::size_t) rate), r ((std::size_t) rate), cl ((std::size_t) rate), cr ((std::size_t) rate);
    for (int i = 0; i < rate; ++i)
    {
        l[(std::size_t) i] = (float) (4.0 * normal (rng));
        r[(std::size_t) i] = (float) (4.0 * normal (rng));
        cl[(std::size_t) i] = (float) (4.0 * std::clamp (normal (rng), -0.5, 0.5));
        cr[(std::size_t) i] = (float) (4.0 * std::clamp (normal (rng), -0.5, 0.5));
    }
    s["white noise"] = framed (l, r, rate);
    s["clipped noise"] = framed (cl, cr, rate);

    std::vector<float> imp ((std::size_t) rate, 0.0f), bursts ((std::size_t) rate, 0.0f);
    for (int i = 997; i < rate; i += 4801)
        imp[(std::size_t) i] = 4.0f;
    for (int k = 0; k < 10; ++k)
        for (int i = 0; i < rate / 250; ++i)
            bursts[(std::size_t) (k * rate / 10 + 37 * k + i)] = (float) (3.0 * std::sin (2.0 * std::numbers::pi * (19000.0 + 200.0 * k) * i / rate + k));
    s["impulses"] = framed (imp, imp, rate);
    s["HF tone bursts"] = framed (bursts, bursts, rate);
    return s;
}
} // namespace

TEST_CASE ("True-peak limiter matches the Python reference", "[truepeak][golden]")
{
    struct Case
    {
        const char* name;
        int rate;
        LimiterSettings settings;
    };
    const Case cases[] {
        { "true_peak/limit_44100", 44100, { -1.0, 5.0, 40.0, 1.0 } },
        { "true_peak/limit_48000", 48000, { -1.0, 5.0, 40.0, 1.0 } },
        { "true_peak/limit_96000", 96000, { -2.0, 2.0, 100.0, 1.0 } },
    };
    for (const auto& c : cases)
    {
        INFO (c.name);
        TruePeakLimiter lim;
        lim.prepare (c.rate, 512, 2);
        lim.setSettings (c.settings);
        auto x = goldenInput (c.rate);
        run (lim, x, 512);
        CHECK (maxDiff (x, cirrus::test::loadGolden (c.name, 2).channels) < 1e-6);
    }
}

TEST_CASE ("Safety stage matches the Python reference", "[truepeak][golden]")
{
    Limiter safety;
    safety.prepare (48000.0, 2, TruePeakLimiter::safetyLookaheadMs, PeakDetection::truePeak8x);
    safety.setSettings ({ -1.0 - TruePeakLimiter::safetyMarginDb, 1.0, TruePeakLimiter::safetyReleaseMs, 0.0 });
    CHECK (safety.detectorDelay() == 24);
    CHECK (safety.latencySamples() == 72);
    auto x = goldenInput (48000);
    run (safety, x, 300);
    CHECK (maxDiff (x, cirrus::test::loadGolden ("true_peak/safety_48000", 2).channels) < 1e-6);
}

TEST_CASE ("True-peak limiter latency", "[truepeak]")
{
    TruePeakLimiter lim;
    lim.prepare (44100.0, 512, 2);
    CHECK (lim.latencySamples() == 379);
    lim.prepare (48000.0, 512, 2);
    CHECK (lim.latencySamples() == 402);
    lim.setSettings ({ -1.0, 1.0, 40.0, 1.0 });
    CHECK (lim.latencySamples() == 402);  // the lookahead setting never changes it
    lim.prepare (96000.0, 512, 2);
    CHECK (lim.latencySamples() == 684);
}

TEST_CASE ("True-peak limiter is a pure delay below the ceiling", "[truepeak]")
{
    TruePeakLimiter lim;
    lim.prepare (48000.0, 512, 2);
    const int d = lim.latencySamples();
    Planar x (2, std::vector<float> (48000));
    for (int i = 0; i < 48000; ++i)
    {
        x[0][(std::size_t) i] = (float) (0.5 * std::sin (2.0 * std::numbers::pi * 1000.0 * i / 48000.0));
        x[1][(std::size_t) i] = (float) (0.3 * std::sin (2.0 * std::numbers::pi * 5000.0 * i / 48000.0));
    }
    auto y = x;
    run (lim, y, 512);
    double worst = 0.0;
    for (std::size_t ch = 0; ch < 2; ++ch)
        for (int i = 2000; i + d < 48000; ++i)
            worst = std::max (worst, std::abs ((double) y[ch][(std::size_t) (i + d)] - x[ch][(std::size_t) i]));
    CHECK (worst < 1e-5);
}

TEST_CASE ("True-peak ceiling holds on stress signals", "[truepeak][stress]")
{
    for (int rate : { 44100, 48000, 96000 })
        for (auto& [name, signal] : stressSignals (rate))
        {
            INFO (name << " at " << rate << " Hz");
            REQUIRE (truePeakDb (signal, rate) > 2.0);
            TruePeakLimiter lim;
            lim.prepare (rate, 512, 2);
            auto y = signal;
            run (lim, y, 512);
            CHECK (truePeakDb (y, rate) <= -1.0);
        }
}
