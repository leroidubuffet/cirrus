#pragma once

#include "Commands.h"

namespace cirrus::cli
{
/** cirrus-cli conformance: EBU Tech 3341 and 3342 minimum-requirement tests (issue #16).

    Without --ebu-dir it synthesizes every case the two documents fully specify
    (3341 cases 1-6 and 9-23, 3342 cases 1-4) and checks the meter against the
    expected values and tolerances in their Table 1. With --ebu-dir it runs the
    same checks on the official EBU test files found in that folder, including the
    four authentic-programme cases that cannot be synthesized. The EBU files are
    licensed for internal R&D only and must never be committed or uploaded.
*/
int conformance (const Args& args);
} // namespace cirrus::cli
