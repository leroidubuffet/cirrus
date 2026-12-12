#include "cirrus/core/Issue.h"

#include <algorithm>

namespace cirrus::core
{
const char* severityName (Severity s) noexcept
{
    switch (s)
    {
        case Severity::info: return "info";
        case Severity::warning: return "warning";
        case Severity::problem: return "problem";
    }
    return "warning";
}

void sortBySeverity (std::vector<Issue>& issues)
{
    std::stable_sort (issues.begin(), issues.end(), [] (const Issue& a, const Issue& b) { return (int) a.severity > (int) b.severity; });
}
} // namespace cirrus::core
