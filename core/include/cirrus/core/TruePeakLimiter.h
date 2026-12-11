#pragma once

#include "cirrus/core/Limiter.h"
#include "cirrus/core/OversampledBlock.h"
#include "cirrus/core/Realtime.h"

namespace cirrus::core
{
/** The delivery limiter: a true-peak (dBTP) ceiling (issue #20).

    1. Up through the linear-phase oversampled block (ADR 0001).
    2. The main two-stage limiter at the oversampled rate, detecting on its
       samples plus one halfband-interpolated point between each pair: 8x the
       base rate at 44.1 and 48 kHz, at least 352.8 kHz at every rate.
    3. Down.
    4. The measuring safety stage: the same limiter at the base rate, 1 ms
       lookahead, 10 ms release, no slow stage, detecting with the true-peak
       meter's own kernel at 8x. Its even phases are the 4x meter's, so the
       output never reads above the ceiling on Cirrus's BS.1770 meter. It aims
       safetyMarginDb under the ceiling to absorb its own gain ramps.

    The Python reference is reference/cirrus_ref/true_peak.py; docs/true-peak-limiting.md
    records the stress results.
*/
class TruePeakLimiter
{
public:
    static constexpr double safetyLookaheadMs = 1.0;
    static constexpr double safetyReleaseMs = 10.0;
    static constexpr double safetyMarginDb = 0.002;

    /** Allocates. Throws std::invalid_argument as OversampledBlock and Limiter do. */
    void prepare (double sampleRate, int maxBlockSize, int numChannels,
                  double maxLookaheadMs = Limiter::defaultMaxLookaheadMs);

    /** ceilingDb is in dBTP. Clamped as LimiterSettings describes. */
    void setSettings (const LimiterSettings& settings) noexcept;
    const LimiterSettings& settings() const noexcept { return main_.settings(); }

    void reset() noexcept;

    /** Constant for a given rate and maximum lookahead: 402 samples at 48 kHz, 379 at 44.1 kHz. */
    int latencySamples() const noexcept { return block_.latencySamples() + safety_.latencySamples(); }

    /** In place; numSamples at most maxBlockSize. */
    void process (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

    /** Deepest reduction in the last block, main and safety stages together, in dB. */
    double gainReductionDb() const noexcept { return main_.gainReductionDb() + safety_.gainReductionDb(); }
    double safetyReductionDb() const noexcept { return safety_.gainReductionDb(); }

private:
    OversampledBlock block_;
    Limiter main_, safety_;
};
} // namespace cirrus::core
