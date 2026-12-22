#pragma once

#include "Commands.h"

namespace cirrus::cli
{
/** Performance budgets of the M1 gate (issue #30, docs/performance.md). */
namespace budget
{
    /** Shares of one core at 44.1 and 48 kHz. The issue's first figure was 1% for the limiter;
        docs/performance.md explains these measured, restated budgets. */
    inline constexpr double limiterCpuPercent = 1.5;  ///< the delivery limiter module alone
    inline constexpr double chainCpuPercent = 3.0;    ///< the default chain, meters and translation included
    /** The callback deadline at 64 samples and 48 kHz. */
    inline constexpr double deadlineMs = 64.0 / 48.0;
    /** "Well under" the deadline: a quarter of it. A host runs many plugins in one callback. */
    inline constexpr double worstCallbackMs = deadlineMs / 4.0;
    /** Creating, restoring and preparing an instance (tests/plugin/PerformanceTests.cpp). */
    inline constexpr double loadMs = 200.0;
} // namespace budget

/** bench: the M1 performance gate (issue #30). Measures the limiter's and the chain's share of a
    core at each rate, the worst callback at 64 samples and 48 kHz, and the worst callback of
    each linear-phase engine at 64 samples, 44.1 and 48 kHz, while its settings move (#92). --check fails over budget;
    --margin X multiplies the budgets, for shared machines such as CI runners. */
int bench (const Args& args);
} // namespace cirrus::cli
