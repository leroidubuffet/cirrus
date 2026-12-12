#pragma once

// The Issues panel's delivery issues (issue #25): what the plugin can tell, while the music
// plays, about a master against the destination the user chose. The file report
// (cirrus-cli deliver, Report.h) adds what needs the whole file, such as codec round trips.
// Thresholds and wording: docs/issues-panel.md.

#include "Targets.h"

#include <cirrus/core/Issue.h>
#include <cirrus/core/Translation.h>

#include <cmath>
#include <vector>

namespace cirrus::delivery
{
/** What the plugin has measured on its output since the meters were reset. */
struct LiveReading
{
    double integratedLufs = -HUGE_VAL;  ///< -inf until the gate has something to measure
    double truePeakDbtp = -HUGE_VAL;
    double seconds = 0.0;               ///< audio measured
    bool limiterOn = true;
    double ceilingDbtp = -1.0;          ///< the limiter's ceiling setting
    core::TranslationReading translation;
};

/** Below this much audio the translation checks are not judged: too little to be fair. */
inline constexpr double minSecondsForTranslation = 10.0;
/** A platform level change smaller than this is not reported. */
inline constexpr double minNormalizationDb = 0.5;

/** The issues for that destination, worst first. Allocates: not for the audio thread. */
std::vector<core::Issue> liveIssues (const Target& destination, const LiveReading&);

/** The true-peak limit that applies to a master this loud (Spotify: -2 dBTP above -14 LUFS). */
double applicableTruePeakLimit (const Target&, double integratedLufs) noexcept;
} // namespace cirrus::delivery
