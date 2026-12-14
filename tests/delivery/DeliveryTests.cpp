// Tests for the delivery report and platform targets (issue #23).

#include <cirrus/core/Version.h>
#include <cirrus/delivery/Report.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <string>

using namespace cirrus::delivery;
using Catch::Approx;

namespace
{
/** A 997 Hz sine at the given peak level, on every channel. */
Master sine (double peakDb, int channels = 2, double rate = 48000.0, double seconds = 5.0, int bits = 24, bool isFloat = false)
{
    Master m;
    m.name = "sine.wav";
    m.sampleRate = rate;
    m.bitsPerSample = bits;
    m.isFloat = isFloat;
    const auto n = (std::size_t) (rate * seconds);
    const double a = std::pow (10.0, peakDb / 20.0);
    m.channels.assign ((std::size_t) channels, std::vector<float> (n));
    for (std::size_t i = 0; i < n; ++i)
        for (auto& ch : m.channels)
            ch[i] = (float) (a * std::sin (2.0 * std::numbers::pi * 997.0 * (double) i / rate));
    return m;
}

const Check& check (const TargetReport& t, const std::string& id)
{
    const auto it = std::find_if (t.checks.begin(), t.checks.end(), [&] (const Check& c) { return c.id == id; });
    REQUIRE (it != t.checks.end());
    return *it;
}

bool hasCheck (const TargetReport& t, const std::string& id)
{
    return std::any_of (t.checks.begin(), t.checks.end(), [&] (const Check& c) { return c.id == id; });
}

Options noCodecs()
{
    Options o;
    o.runCodecs = false;
    return o;
}
} // namespace

TEST_CASE ("Targets cite their sources", "[delivery]")
{
    std::set<std::string> ids;
    for (const auto& t : targets())
    {
        INFO (t.id);
        CHECK (ids.insert (t.id).second);
        CHECK (findTarget (t.id) == &t);
        // The ceilings and the format rules are the platforms' own published figures.
        CHECK (t.maxTruePeakDbtp.source.basis == Basis::official);
        CHECK_FALSE (t.maxTruePeakDbtp.source.url.empty());
        if (t.maxIntegratedLufs)
            CHECK (t.maxIntegratedLufs->source.basis == Basis::official);
        if (t.bitsPerSample > 0 || ! t.sampleRates.empty())
            REQUIRE (t.formatSource.has_value());
        for (const auto& c : t.codecs)
        {
            CHECK_FALSE (c.source.citation.empty());
            CHECK_FALSE (c.source.url.empty());
        }
    }
    CHECK (findTarget ("spotify") != nullptr);
    CHECK (findTarget ("apple-music") != nullptr);
    CHECK (findTarget ("apple-atmos") != nullptr);
    CHECK (findTarget ("nope") == nullptr);

    // Apple's Sound Check level is not published by Apple, so it must be labelled as third-party.
    REQUIRE (findTarget ("apple-music")->normalization.has_value());
    CHECK (findTarget ("apple-music")->normalization->source.basis == Basis::thirdParty);
}

TEST_CASE ("A quiet master passes and is raised only as far as Spotify's headroom allows", "[delivery]")
{
    // A quiet sine with sparse clicks: low loudness, high true peak, so the headroom decides.
    auto m = sine (-30.0);
    for (auto& ch : m.channels)
        for (std::size_t i = 100; i < ch.size(); i += 4800)
            ch[i] = 0.7f;
    const auto r = analyse (m, { findTarget ("spotify") }, noCodecs());
    REQUIRE (r.targets.size() == 1);
    REQUIRE (r.measured.integratedLufs < -14.0);
    const auto& t = r.targets[0];
    CHECK (t.passed());
    CHECK (check (t, "true_peak").verdict == Verdict::pass);
    CHECK (check (t, "true_peak").limit == "<= -1.00 dBTP");

    // Spotify's rule: raise toward -14 LUFS, but keep the true peak at -1 dBTP or under.
    const double gain = std::min (-14.0 - r.measured.integratedLufs, -1.0 - r.measured.truePeakDbtp);
    REQUIRE (gain > 0.0);
    const auto& level = check (t, "playback_level");
    CHECK (level.verdict == Verdict::info);
    char want[32];
    std::snprintf (want, sizeof (want), "%+.2f dB", gain);
    CHECK (level.measured.find (want) != std::string::npos);
    CHECK (level.detail.find ("raised only as far as") != std::string::npos);
}

TEST_CASE ("A master louder than -14 LUFS gets Spotify's lower ceiling", "[delivery]")
{
    // A sine peaking at -1.5 dBFS reads about -4.5 LUFS: louder than -14, under -1 dBTP, over -2 dBTP.
    const auto r = analyse (sine (-1.5), { findTarget ("spotify"), findTarget ("apple-music") }, noCodecs());
    REQUIRE (r.measured.integratedLufs > -14.0);
    const auto& spotify = r.targets[0];
    CHECK_FALSE (spotify.passed());
    CHECK (check (spotify, "true_peak").limit == "<= -2.00 dBTP");
    CHECK (check (spotify, "true_peak").verdict == Verdict::fail);
    CHECK (check (spotify, "true_peak").detail.find ("louder than") != std::string::npos);
    CHECK (r.targets[1].passed());  // Apple's ceiling is -1 dBTP whatever the loudness
    CHECK_FALSE (r.passed());
}

TEST_CASE ("Word length: advisory for Apple Music, required for Atmos", "[delivery]")
{
    const auto r = analyse (sine (-20.0, 6, 48000.0, 5.0, 32, true), { findTarget ("apple-music"), findTarget ("apple-atmos") }, noCodecs());
    const auto& apple = r.targets[0];
    CHECK (check (apple, "word_length").verdict == Verdict::advisory);
    CHECK (apple.passed());
    const auto& atmos = r.targets[1];
    CHECK (check (atmos, "word_length").verdict == Verdict::fail);
    CHECK_FALSE (atmos.passed());

    const auto pcm = analyse (sine (-20.0, 6, 48000.0, 5.0, 24, false), { findTarget ("apple-atmos") }, noCodecs());
    CHECK (check (pcm.targets[0], "word_length").verdict == Verdict::pass);
}

TEST_CASE ("Atmos checks loudness, rate and channels", "[delivery]")
{
    const auto* atmos = findTarget ("apple-atmos");
    // Six channels at weight 1 add about 7.8 dB: a -28 dBFS sine reads about -23 LUFS.
    CHECK (analyse (sine (-28.0, 6), { atmos }, noCodecs()).targets[0].passed());

    // Too loud: integrated over -18 LKFS while the true peak is fine.
    const auto loud = analyse (sine (-6.0, 6), { atmos }, noCodecs());
    CHECK (loud.measured.integratedLufs > -18.0);
    CHECK (check (loud.targets[0], "integrated").verdict == Verdict::fail);
    CHECK (check (loud.targets[0], "true_peak").verdict == Verdict::pass);

    // 44.1 kHz is not an Atmos rate, and stereo is not an immersive render.
    CHECK (check (analyse (sine (-28.0, 6, 44100.0), { atmos }, noCodecs()).targets[0], "sample_rate").verdict == Verdict::fail);
    CHECK (check (analyse (sine (-20.0, 2), { atmos }, noCodecs()).targets[0], "channels").verdict == Verdict::fail);
}

TEST_CASE ("Codec checks run each encode once and catch clipping", "[delivery]")
{
    SECTION ("skipped when turned off")
    {
        const auto r = analyse (sine (-12.0), { findTarget ("spotify") }, noCodecs());
        CHECK (check (r.targets[0], "codec_vorbis_320").verdict == Verdict::skipped);
        CHECK (r.targets[0].passed());  // skipped is not a failure
    }
    SECTION ("a full-scale square wave clips in the encode")
    {
        Master m = sine (0.0, 2, 48000.0, 3.0);
        for (auto& ch : m.channels)
            for (auto& v : ch)
                v = v >= 0.0f ? 0.999f : -0.999f;
        const auto r = analyse (m, { findTarget ("spotify") });
        const auto& vorbis = check (r.targets[0], "codec_vorbis_320");
        CHECK (vorbis.verdict == Verdict::fail);
        CHECK (vorbis.detail.find ("libVorbis") != std::string::npos);
    }
    SECTION ("a quiet sine does not")
    {
        const auto r = analyse (sine (-12.0, 2, 48000.0, 3.0), { findTarget ("spotify") });
        CHECK (check (r.targets[0], "codec_vorbis_320").verdict == Verdict::pass);
        const auto& aac = check (r.targets[0], "codec_aac_256");
        CHECK ((aac.verdict == Verdict::pass || aac.verdict == Verdict::skipped));
    }
}

TEST_CASE ("Reports export to JSON and Markdown", "[delivery]")
{
    const auto r = analyse (sine (-1.5), { findTarget ("spotify"), findTarget ("apple-music") }, noCodecs());
    const auto json = toJson (r);
    CHECK (json.find ("\"master\": \"sine.wav\"") != std::string::npos);
    // The build that wrote it, with its channel (#26).
    CHECK (json.find ("\"cirrus_version\": \"" + std::string (cirrus::core::versionLabel()) + "\"") != std::string::npos);
    CHECK (json.find ("\"cirrus_channel\": \"" + std::string (cirrus::core::channelName (cirrus::core::channel())) + "\"") != std::string::npos);
    CHECK (json.find ("\"passed\": false") != std::string::npos);
    CHECK (json.find ("\"basis\": \"third-party\"") != std::string::npos);
    CHECK (json.find ("\"verdict\": \"fail\"") != std::string::npos);
    CHECK (std::count (json.begin(), json.end(), '{') == std::count (json.begin(), json.end(), '}'));
    CHECK (std::count (json.begin(), json.end(), '[') == std::count (json.begin(), json.end(), ']'));

    const auto md = toMarkdown (r);
    CHECK (md.find ("# Delivery report: sine.wav") != std::string::npos);
    CHECK (md.find ("| Spotify | **Fail** |") != std::string::npos);
    CHECK (md.find ("| Apple Music | **Pass** |") != std::string::npos);
    CHECK (md.find ("## Sources") != std::string::npos);
    CHECK (md.find ("support.spotify.com") != std::string::npos);
    CHECK (toText (r).find ("Spotify: FAIL") != std::string::npos);
}

TEST_CASE ("Reports say how the true peak was measured", "[delivery][truepeak]")
{
    // Issue #50: the method and its published error travel with every report.
    const auto r = analyse (sine (-1.5), { findTarget ("spotify") }, noCodecs());
    CHECK (r.truePeakMethod.oversampling == 4);
    CHECK (r.truePeakMethod.maxUnderReadDb == cirrus::core::truePeakMethod (48000.0).maxUnderReadDb);

    const auto json = toJson (r);
    CHECK (json.find ("\"true_peak_method\": {\"standard\": \"ITU-R BS.1770-5 Annex 2\", \"oversampling\": 4") != std::string::npos);
    CHECK (json.find ("\"max_under_read_db\": 0.48") != std::string::npos);
    CHECK (json.find ("\"max_over_read_db\": 0.01") != std::string::npos);
    CHECK (std::count (json.begin(), json.end(), '{') == std::count (json.begin(), json.end(), '}'));

    CHECK (toMarkdown (r).find ("_True peak after ITU-R BS.1770-5 Annex 2, oversampled 4x.") != std::string::npos);
    CHECK (toText (r).find ("True peak: 4x oversampled (BS.1770-5); can read up to 0.48 dB low up to 20.0 kHz") != std::string::npos);
}

TEST_CASE ("The report includes translation checks without failing any platform", "[delivery]")
{
    // Out-of-phase sides: a translation problem, but every platform limit is met.
    auto m = sine (-20.0);
    for (auto& v : m.channels[1])
        v = -v;
    const auto r = analyse (m, { findTarget ("spotify") }, noCodecs());
    REQUIRE (r.translation.stereo);
    CHECK (r.translation.correlation < -0.99);
    REQUIRE_FALSE (r.translationIssues.empty());
    CHECK (r.translationIssues.front().severity == cirrus::core::Severity::problem);
    CHECK (r.passed());
    CHECK (toJson (r).find ("\"id\": \"mono_fold_down\"") != std::string::npos);
    CHECK (toMarkdown (r).find ("## Translation") != std::string::npos);
    CHECK (toMarkdown (r).find ("Imaging: width (coming in M2)") != std::string::npos);
    CHECK (toText (r).find ("Listen in mono") != std::string::npos);
}

TEST_CASE ("Bad input is rejected", "[delivery]")
{
    CHECK_THROWS_AS (analyse (Master {}, { findTarget ("spotify") }), std::invalid_argument);
    CHECK_THROWS_AS (analyse (sine (-12.0), { nullptr }), std::invalid_argument);
    auto ragged = sine (-12.0);
    ragged.channels[1].pop_back();
    CHECK_THROWS_AS (analyse (ragged, { findTarget ("spotify") }), std::invalid_argument);
}
