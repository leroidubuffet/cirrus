// The Issues panel's live delivery issues (issue #25).

#include <cirrus/delivery/LiveIssues.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>

using namespace cirrus;
using namespace cirrus::delivery;

namespace
{
const Target& spotify() { return *findTarget ("spotify"); }
const Target& apple() { return *findTarget ("apple-music"); }

LiveReading reading (double lufs, double tp)
{
    LiveReading r;
    r.integratedLufs = lufs;
    r.truePeakDbtp = tp;
    r.seconds = 30.0;
    r.translation.stereo = true;
    return r;
}

const core::Issue* find (const std::vector<core::Issue>& issues, const std::string& id)
{
    auto it = std::find_if (issues.begin(), issues.end(), [&] (const core::Issue& i) { return i.id == id; });
    return it == issues.end() ? nullptr : &*it;
}

bool links (const core::Issue& i, const std::string& module, const std::string& control)
{
    return std::any_of (i.remedies.begin(), i.remedies.end(), [&] (const core::Remedy& r) { return r.module == module && r.control == control; });
}
} // namespace

TEST_CASE ("A master at the platform level with headroom raises nothing", "[delivery][live]")
{
    CHECK (liveIssues (spotify(), reading (-14.0, -1.5)).empty());
    CHECK (liveIssues (apple(), reading (-16.0, -1.5)).empty());
}

TEST_CASE ("Nothing measured yet: only the settings are judged", "[delivery][live]")
{
    LiveReading r;
    CHECK (liveIssues (spotify(), r).empty());
    r.limiterOn = false;
    const auto issues = liveIssues (spotify(), r);
    REQUIRE (issues.size() == 1);
    CHECK (issues[0].id == "ceiling_above_limit");
    CHECK (links (issues[0], "limiter", "on"));
}

TEST_CASE ("Peaks over the limit are a problem that links to the ceiling", "[delivery][live]")
{
    const auto issues = liveIssues (apple(), reading (-16.0, -0.4));
    const auto* i = find (issues, "true_peak");
    REQUIRE (i != nullptr);
    CHECK (i->severity == core::Severity::problem);
    CHECK (links (*i, "limiter", "ceiling"));
    CHECK (issues.front().id == "true_peak");
}

TEST_CASE ("Spotify's lower limit applies to loud masters", "[delivery][live]")
{
    CHECK (applicableTruePeakLimit (spotify(), -14.0) == -1.0);
    CHECK (applicableTruePeakLimit (spotify(), -9.0) == -2.0);
    CHECK (applicableTruePeakLimit (apple(), -9.0) == -1.0);

    // -1.5 dBTP is fine at -14 LUFS but over the limit at -9 LUFS.
    const auto loud = liveIssues (spotify(), reading (-9.0, -1.5));
    const auto* i = find (loud, "true_peak");
    REQUIRE (i != nullptr);
    CHECK (i->threshold.find ("-2.0 dBTP") != std::string::npos);
    CHECK (i->threshold.find ("above -14 LUFS") != std::string::npos);

    // A -1 dBTP ceiling on a loud master is above the limit even before a peak gets there.
    auto r = reading (-9.0, -2.5);
    r.ceilingDbtp = -1.0;
    CHECK (find (liveIssues (spotify(), r), "ceiling_above_limit") != nullptr);
}

TEST_CASE ("Loud masters are told what normalization will do", "[delivery][live]")
{
    auto r = reading (-9.0, -2.5);
    r.ceilingDbtp = -2.5;
    const auto issues = liveIssues (spotify(), r);
    const auto* i = find (issues, "turned_down");
    REQUIRE (i != nullptr);
    CHECK (i->severity == core::Severity::info);
    CHECK (i->title == "Spotify will turn this down 5.0 dB");
    CHECK (links (*i, "monitor", "platform"));
    CHECK (find (issues, "true_peak") == nullptr);
}

TEST_CASE ("Quiet masters are told when they stay quiet", "[delivery][live]")
{
    // Spotify raises -20 LUFS with -5 dBTP only to -16 LUFS: peaks may reach -1 dBTP (Spotify's own example).
    const auto spot = liveIssues (spotify(), reading (-20.0, -5.0));
    const auto* i = find (spot, "quieter_than_others");
    REQUIRE (i != nullptr);
    CHECK (i->title.find ("2.0 dB quieter") == 0);
    CHECK (links (*i, "clipper", "drive"));
    // With room to raise it fully, Spotify plays it at -14 LUFS: no issue.
    CHECK (find (liveIssues (spotify(), reading (-20.0, -8.0)), "quieter_than_others") == nullptr);
    // Apple Music never raises.
    const auto appleIssues = liveIssues (apple(), reading (-20.0, -8.0));
    const auto* a = find (appleIssues, "quieter_than_others");
    REQUIRE (a != nullptr);
    CHECK (a->title.find ("4.0 dB quieter") == 0);
}

TEST_CASE ("Translation issues join once there is enough audio", "[delivery][live]")
{
    auto r = reading (-14.0, -1.5);
    r.translation.sideToMidDb = 0.5;  // more side than mid
    r.translation.correlation = -0.1;
    r.seconds = minSecondsForTranslation - 1.0;
    CHECK (find (liveIssues (spotify(), r), "stereo_width") == nullptr);
    r.seconds = minSecondsForTranslation;
    const auto issues = liveIssues (spotify(), r);
    REQUIRE (find (issues, "stereo_width") != nullptr);
    CHECK (links (*find (issues, "stereo_width"), "monitor", "mono"));
}

TEST_CASE ("Issues are ordered problems, warnings, info", "[delivery][live]")
{
    auto r = reading (-9.0, -0.5);
    r.translation.sideToMidDb = -2.0;  // a width warning
    const auto issues = liveIssues (spotify(), r);
    REQUIRE (issues.size() >= 3);
    for (std::size_t k = 1; k < issues.size(); ++k)
        CHECK ((int) issues[k - 1].severity >= (int) issues[k].severity);
    CHECK (issues.back().severity == core::Severity::info);
}
