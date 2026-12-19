#pragma once

#include "Commands.h"

namespace cirrus::cli
{
/** cirrus-cli aliasing: the worst alias each nonlinear core module makes (issues #14 and #39).

    The method is the Python reference's (reference/cirrus_ref/aliasing.py): a sine
    at a bin-centred frequency, 7 dB over a -1 dBFS ceiling (amplitude 2.0), goes
    through the module at 48 kHz; after 8192 samples of settling, the output spectrum
    (Kaiser window, beta 20) is searched from 20 Hz to 20 kHz for the strongest
    component that is not a harmonic of the sine. The figure is in dB relative to the
    fundamental. Before measuring, the analysis checks itself on a sine plus a known
    -80 dB component and refuses to report if it does not read it back.

    --check fails (exit 1) when a module is worse than its limit in docs/metrics.md.
*/
int aliasing (const Args& args);
} // namespace cirrus::cli
