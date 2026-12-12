#include "cirrus/delivery/LiveIssues.h"

#include <cirrus/core/Playback.h>

#include <cmath>
#include <cstdio>
#include <string>

namespace cirrus::delivery
{
namespace
{
    std::string format (const char* fmt, double a)
    {
        char buf[160];
        std::snprintf (buf, sizeof (buf), fmt, a);
        return buf;
    }

    core::Remedy ceiling() { return { "limiter", "ceiling", "Limiter ceiling", true }; }
    core::Remedy limiterOn() { return { "limiter", "on", "Turn the limiter on", true }; }
    core::Remedy preview (const Target& t) { return { "monitor", "platform", "Hear it at " + t.name + "'s level", true }; }
    core::Remedy drive() { return { "clipper", "drive", "Clipper drive", true }; }
} // namespace

double applicableTruePeakLimit (const Target& t, double integratedLufs) noexcept
{
    if (t.loudTruePeakDbtp && std::isfinite (integratedLufs) && integratedLufs > t.loudAboveLufs)
        return t.loudTruePeakDbtp->value;
    return t.maxTruePeakDbtp.value;
}

std::vector<core::Issue> liveIssues (const Target& t, const LiveReading& r)
{
    std::vector<core::Issue> issues;
    const bool measured = std::isfinite (r.integratedLufs);
    const double limit = applicableTruePeakLimit (t, r.integratedLufs);
    const bool loudLimit = t.loudTruePeakDbtp && limit == t.loudTruePeakDbtp->value;
    const std::string limitText = format ("%.1f dBTP", limit) + (loudLimit ? " (" + t.name + format ("'s limit above %.0f LUFS)", t.loudAboveLufs) : "");

    // True peak: over the limit is a problem; a setting that allows it is a warning.
    if (std::isfinite (r.truePeakDbtp) && r.truePeakDbtp > limit)
    {
        core::Issue i;
        i.id = "true_peak";
        i.severity = core::Severity::problem;
        i.title = "Peaks over " + t.name + "'s limit";
        i.measured = format ("true peak %.1f dBTP", r.truePeakDbtp);
        i.threshold = "at most " + limitText;
        i.explanation = "Peaks above the limit can clip when " + t.name + " encodes the master for streaming.";
        i.remedies = r.limiterOn ? std::vector { ceiling() } : std::vector { limiterOn(), ceiling() };
        issues.push_back (std::move (i));
    }
    else if (! r.limiterOn || r.ceilingDbtp > limit + 1e-6)
    {
        core::Issue i;
        i.id = "ceiling_above_limit";
        i.severity = core::Severity::warning;
        i.title = r.limiterOn ? "Ceiling above " + t.name + "'s limit" : "Limiter off";
        i.measured = r.limiterOn ? format ("ceiling %.1f dBTP", r.ceilingDbtp) : "nothing holds the peaks";
        i.threshold = "at most " + limitText;
        i.explanation = "Nothing has gone over yet, but louder passages could.";
        i.remedies = r.limiterOn ? std::vector { ceiling() } : std::vector { limiterOn(), ceiling() };
        issues.push_back (std::move (i));
    }

    if (measured && t.maxIntegratedLufs && r.integratedLufs > t.maxIntegratedLufs->value)
    {
        core::Issue i;
        i.id = "too_loud";
        i.severity = core::Severity::problem;
        i.title = "Louder than " + t.name + " allows";
        i.measured = format ("%.1f LUFS integrated", r.integratedLufs);
        i.threshold = format ("at most %.1f LUFS", t.maxIntegratedLufs->value);
        i.explanation = t.name + " rejects deliveries louder than this.";
        i.remedies = { drive(), ceiling() };
        issues.push_back (std::move (i));
    }

    // What the platform's normalization will do: information, never a failure.
    if (measured && t.normalization)
    {
        const auto& n = t.normalization->playback;
        const double gain = core::normalizationGainDb (r.integratedLufs, r.truePeakDbtp, n);
        if (gain < -minNormalizationDb)
        {
            core::Issue i;
            i.id = "turned_down";
            i.severity = core::Severity::info;
            i.title = t.name + format (" will turn this down %.1f dB", -gain);
            i.measured = format ("%.1f LUFS integrated", r.integratedLufs);
            i.threshold = t.name + format (" plays music at %.0f LUFS", n.referenceLufs);
            i.explanation = "Louder than the platform's level gains nothing on " + t.name + ": it is turned down, and the "
                            "extra limiting stays. Listen at the platform's level to compare fairly.";
            i.remedies = { preview (t) };
            issues.push_back (std::move (i));
        }
        else if (const double shortfall = (n.referenceLufs - r.integratedLufs) - gain; shortfall > minNormalizationDb)
        {
            core::Issue i;
            i.id = "quieter_than_others";
            i.severity = core::Severity::info;
            i.title = format ("%.1f dB quieter than other music on ", shortfall) + t.name;
            i.measured = format ("%.1f LUFS integrated", r.integratedLufs) + (n.raisesQuietTracks ? format (", true peak %.1f dBTP", r.truePeakDbtp) : "");
            i.threshold = format ("%.0f LUFS", n.referenceLufs);
            i.explanation = n.raisesQuietTracks ? t.name + " raises quiet tracks only as far as their peaks allow, so this one stays quieter."
                                                : t.name + " does not raise quiet tracks.";
            i.remedies = { preview (t), drive() };
            issues.push_back (std::move (i));
        }
    }

    if (r.seconds >= minSecondsForTranslation)
        for (auto& i : core::translationIssues (r.translation))
            issues.push_back (std::move (i));

    core::sortBySeverity (issues);
    return issues;
}
} // namespace cirrus::delivery
