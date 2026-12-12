// Tests for the translation checks (issue #54), on signals whose answers are known.

#include <cirrus/core/Chain.h>
#include <cirrus/core/Translation.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using namespace cirrus::core;
using Catch::Approx;

namespace
{
constexpr double rate = 48000.0;
using Planar = std::vector<std::vector<float>>;

TranslationReading analyse (const Planar& x)
{
    TranslationAnalyzer a;
    a.prepare (rate, (int) x.size());
    std::vector<const float*> ptrs;
    for (const auto& ch : x)
        ptrs.push_back (ch.data());
    // In uneven blocks, as a host would deliver them.
    const int n = (int) x[0].size();
    for (int start = 0, step = 333; start < n; start += step, step = step == 333 ? 1024 : 333)
    {
        std::vector<const float*> at;
        for (auto* p : ptrs)
            at.push_back (p + start);
        a.process (at.data(), std::min (step, n - start));
    }
    return a.reading();
}

/** Seconds of stereo: left and right from f (channel, sample index). */
template <typename F>
Planar make (double seconds, F&& f)
{
    const auto n = (std::size_t) (seconds * rate);
    Planar x (2, std::vector<float> (n));
    for (std::size_t i = 0; i < n; ++i)
        for (int c = 0; c < 2; ++c)
            x[(std::size_t) c][i] = (float) f (c, (double) i);
    return x;
}

double sine (double f, double i, double phase = 0.0)
{
    return std::sin (2.0 * std::numbers::pi * f * i / rate + phase);
}

bool has (const std::vector<TranslationIssue>& issues, const std::string& id, Severity s)
{
    return std::any_of (issues.begin(), issues.end(), [&] (const TranslationIssue& i) { return i.id == id && i.severity == s; });
}

bool hasId (const std::vector<TranslationIssue>& issues, const std::string& id)
{
    return std::any_of (issues.begin(), issues.end(), [&] (const TranslationIssue& i) { return i.id == id; });
}
} // namespace

TEST_CASE ("A mono signal in stereo translates perfectly", "[translation]")
{
    const auto t = analyse (make (6.0, [] (int, double i) { return 0.3 * sine (60.0, i) + 0.2 * sine (1000.0, i); }));
    CHECK (t.stereo);
    CHECK (t.monoLossLu == Approx (0.0).margin (0.01));
    CHECK (t.worstShortTermLossLu == Approx (0.0).margin (0.01));
    CHECK (t.lowCorrelation == Approx (1.0).margin (1e-6));
    CHECK (t.sideToMidDb < -150.0);
    CHECK (translationIssues (t).empty());
}

TEST_CASE ("Decorrelated noise loses 3 LU in mono and reads as very wide", "[translation]")
{
    std::mt19937 rng (5);
    std::normal_distribution<double> n (0.0, 0.1);
    const auto t = analyse (make (10.0, [&] (int, double) { return n (rng); }));
    CHECK (t.monoLossLu == Approx (3.0).margin (0.15));
    CHECK (t.correlation == Approx (0.0).margin (0.02));
    CHECK (t.sideToMidDb == Approx (0.0).margin (0.1));
    const auto issues = translationIssues (t);
    CHECK_FALSE (hasId (issues, "mono_fold_down"));  // 3 LU is what decorrelation costs: under the threshold
    CHECK (has (issues, "stereo_width", Severity::problem));
}

TEST_CASE ("Out-of-phase bass is a problem; centred bass under wide highs is not", "[translation]")
{
    const auto antiphase = analyse (make (6.0, [] (int c, double i) { return (c == 0 ? 0.4 : -0.4) * sine (50.0, i) + 0.05 * sine (2000.0, i); }));
    CHECK (antiphase.lowCorrelation < -0.9);
    const auto issues = translationIssues (antiphase);
    CHECK (has (issues, "low_end_phase", Severity::problem));
    CHECK (has (issues, "mono_fold_down", Severity::problem));  // the bass cancels in mono
    CHECK (issues.front().severity == Severity::problem);

    std::mt19937 rng (9);
    std::normal_distribution<double> n (0.0, 0.03);
    const auto centred = analyse (make (6.0, [&] (int, double i) { return 0.4 * sine (50.0, i) + n (rng); }));
    CHECK (centred.lowCorrelation > 0.95);
    CHECK_FALSE (hasId (translationIssues (centred), "low_end_phase"));
}

TEST_CASE ("Bass with a quarter-cycle offset between sides is a wide low end", "[translation]")
{
    // 90 degrees between left and right: correlation 0, a warning but not out of phase.
    const auto t = analyse (make (6.0, [] (int c, double i) { return 0.4 * sine (60.0, i, c == 0 ? 0.0 : std::numbers::pi / 2.0); }));
    CHECK (t.lowCorrelation == Approx (0.0).margin (0.05));
    CHECK (has (translationIssues (t), "low_end_phase", Severity::warning));
}

TEST_CASE ("Quiet low end is not judged", "[translation]")
{
    const auto t = analyse (make (6.0, [] (int c, double i) { return (c == 0 ? 1e-4 : -1e-4) * sine (50.0, i) + 0.3 * sine (1000.0, i); }));
    CHECK (t.lowLevelDbfs < -50.0);
    CHECK_FALSE (hasId (translationIssues (t), "low_end_phase"));
}

TEST_CASE ("A short out-of-phase passage is caught by the worst 3 s", "[translation]")
{
    // 20 s of centred tone with 4 s where the right side is inverted.
    const auto t = analyse (make (20.0, [] (int c, double i)
    {
        const bool flipped = c == 1 && i > 8.0 * rate && i < 12.0 * rate;
        return (flipped ? -0.3 : 0.3) * sine (440.0, i);
    }));
    CHECK (t.monoLossLu < 3.5);  // overall the programme is mostly fine...
    CHECK (t.worstShortTermLossLu > 20.0);  // ...but that passage cancels
    CHECK (has (translationIssues (t), "mono_fold_down", Severity::warning));
}

TEST_CASE ("Every issue says how to address it", "[translation]")
{
    std::mt19937 rng (5);
    std::normal_distribution<double> n (0.0, 0.1);
    const auto issues = translationIssues (analyse (make (6.0, [&] (int c, double i) { return (c == 0 ? 0.4 : -0.4) * sine (50.0, i) + n (rng); })));
    REQUIRE (issues.size() == 3);
    for (const auto& i : issues)
    {
        INFO (i.id);
        CHECK_FALSE (i.title.empty());
        CHECK_FALSE (i.measured.empty());
        CHECK_FALSE (i.threshold.empty());
        REQUIRE (i.remedies.size() >= 2);
        CHECK (i.remedies[0].control == "mono");  // available now: Listen in mono
        CHECK (i.remedies[0].available);
        CHECK (i.remedies[1].module == "imaging");  // issue #36, M2
        CHECK_FALSE (i.remedies[1].available);
    }
}

TEST_CASE ("Mono material has nothing to check", "[translation]")
{
    Planar x (1, std::vector<float> (48000, 0.1f));
    const auto t = analyse (x);
    CHECK_FALSE (t.stereo);
    CHECK (translationIssues (t).empty());
}

TEST_CASE ("The chain measures its output and can be heard in mono", "[translation][chain]")
{
    Chain chain;
    ChainSettings off;
    off.limiterOn = false;
    chain.setSettings (off);
    chain.prepare ({ rate, 512, 2 });
    MonitorSettings mon;
    mon.mono = true;
    chain.setMonitor (mon);
    auto x = make (4.0, [] (int c, double i) { return (c == 0 ? 0.4 : -0.4) * sine (50.0, i); });
    for (std::size_t start = 0; start < x[0].size(); start += 512)
    {
        float* ptrs[2] { x[0].data() + start, x[1].data() + start };
        chain.process (ptrs, 2, 512);
    }
    // Analysed before the mono fold: the output really is out of phase...
    CHECK (chain.translation().lowCorrelation < -0.9);
    // ...and what is heard is the fold-down, which cancels.
    double peak = 0.0;
    for (std::size_t i = 0; i < x[0].size(); ++i)
    {
        CHECK (x[0][i] == x[1][i]);
        peak = std::max (peak, (double) std::abs (x[0][i]));
    }
    CHECK (peak < 1e-6);
}
