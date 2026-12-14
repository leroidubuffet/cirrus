#pragma once

// The delivery report (issue #23): pass or fail per platform target, exportable.

#include "Targets.h"

#include <cirrus/core/LoudnessMeter.h>
#include <cirrus/core/Translation.h>

#include <string>
#include <vector>

namespace cirrus::delivery
{
/** The master as delivered. */
struct Master
{
    std::string name;  ///< shown in the report, e.g. the file name
    double sampleRate = 48000.0;
    int bitsPerSample = 24;
    bool isFloat = false;
    std::vector<std::vector<float>> channels;
    std::vector<double> channelWeights;  ///< BS.1770 weights; empty means all 1
};

struct Measurement
{
    double integratedLufs = 0.0, truePeakDbtp = 0.0, samplePeakDbfs = 0.0, loudnessRangeLu = 0.0;
};

enum class Verdict
{
    pass,
    fail,
    advisory,  ///< flagged, but the platform still accepts it
    info,      ///< no verdict: what the platform will do
    skipped    ///< could not be checked here (e.g. no AAC encoder on this system)
};

const char* verdictName (Verdict) noexcept;

struct Check
{
    std::string id;        ///< stable key, e.g. "true_peak" or "codec_aac_256"
    std::string label;     ///< for people
    std::string measured;  ///< formatted reading, e.g. "-1.23 dBTP"
    std::string limit;     ///< formatted limit, e.g. "<= -1.00 dBTP"
    Verdict verdict = Verdict::info;
    Source source;
    std::string detail;  ///< anything else worth saying
};

struct TargetReport
{
    std::string id, name;
    std::vector<Check> checks;
    std::vector<std::string> notes;
    bool passed() const noexcept;
};

struct Report
{
    std::string master, cirrusVersion, cirrusChannel;  // label (0.1.0-beta.1) and channel
    int sampleRate = 0, channels = 0, bitsPerSample = 0;
    bool isFloat = false;
    double seconds = 0.0;
    Measurement measured;
    /** How the true peak was measured and how far it can be off (issue #50, docs/true-peak.md). */
    core::TruePeakMethod truePeakMethod;
    std::vector<TargetReport> targets;
    /** Translation checks (issue #54): advice, never a platform failure. */
    core::TranslationReading translation;
    std::vector<core::TranslationIssue> translationIssues;
    bool passed() const noexcept;
};

struct Options
{
    bool runCodecs = true;  ///< encode and decode for the codec checks; slow on long files
};

/** Measures the master and checks it against each target. Throws std::invalid_argument on bad input. */
Report analyse (const Master& master, const std::vector<const Target*>& targets, const Options& options = {});

std::string toJson (const Report&);
std::string toMarkdown (const Report&);
std::string toText (const Report&);
} // namespace cirrus::delivery
