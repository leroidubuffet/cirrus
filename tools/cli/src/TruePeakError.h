#pragma once

#include "Commands.h"

namespace cirrus::cli
{
/** cirrus-cli truepeak-error: measures how far the true-peak meter can misread (issue #50).

    The worst case for any oversampling meter is an isolated peak that falls
    between its oversampled points. For each test frequency this places the exact
    peak (1.0, 0 dBFS) of a sinusoid at 32 positions per sample, runs the meter's
    own interpolation kernel (core::truePeakKernel) over it, and takes the highest
    interpolated value within a quarter period of the peak: the reading a lone peak
    would get. Under-read is the lowest such reading, over-read the highest.

    Measuring through the whole meter with a steady tone would hide the error,
    because a long tone has peaks at every position and one of them always lands
    near an oversampled point.
*/
int truePeakError (const Args& args);
} // namespace cirrus::cli
