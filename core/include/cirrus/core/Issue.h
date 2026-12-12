#pragma once

// An issue the Issues panel shows (issues #25 and #54), with the controls that address it.
// Plain values: evaluated off the audio thread.

#include <string>
#include <vector>

namespace cirrus::core
{
enum class Severity
{
    info,     ///< worth knowing, nothing is wrong: e.g. a platform will turn the master down
    warning,  ///< likely audible on some playback systems
    problem   ///< something will be lost, cancel or fail a delivery limit
};

const char* severityName (Severity) noexcept;  ///< "info", "warning", "problem"

/** A control that addresses an issue. Some live in modules that arrive later. */
struct Remedy
{
    std::string module;   ///< "limiter", "clipper", "monitor", "imaging"
    std::string control;  ///< stable id within the module, e.g. "ceiling" or "mono"
    std::string label;    ///< for people, e.g. "Listen in mono"
    bool available = true;  ///< false until the module ships (Imaging: issue #36, M2)
};

struct Issue
{
    std::string id;  ///< stable, e.g. "true_peak" or "low_end_phase"
    Severity severity = Severity::warning;
    std::string title, measured, threshold, explanation;
    std::vector<Remedy> remedies;
};

/** Problems first, then warnings, then info; stable within each. */
void sortBySeverity (std::vector<Issue>&);
} // namespace cirrus::core
