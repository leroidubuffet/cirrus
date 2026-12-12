#pragma once

#include "Commands.h"

namespace cirrus::cli
{
/** truepeak-gate: the M1 gate (issue #28). Runs the stress suite through the true-peak limiter at
    44.1, 48 and 96 kHz, fails if any output reads over the ceiling, and reports how far each
    limited output goes over after the platforms' codecs. */
int truePeakGate (const Args& args);
} // namespace cirrus::cli
