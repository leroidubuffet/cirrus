#include "cirrus/core/TruePeakLimiter.h"

namespace cirrus::core
{
void TruePeakLimiter::prepare (double sampleRate, int maxBlockSize, int numChannels, double maxLookaheadMs)
{
    const int factor = oversamplingFactor (sampleRate);
    main_.prepare (sampleRate * factor, numChannels, maxLookaheadMs, PeakDetection::truePeakInBlock, factor);
    block_.prepare (sampleRate, maxBlockSize, numChannels, OversamplingMode::linearPhase, main_.latencySamples());
    safety_.prepare (sampleRate, numChannels, safetyLookaheadMs, PeakDetection::truePeak8x);
    setSettings (main_.settings());
}

void TruePeakLimiter::setSettings (const LimiterSettings& settings) noexcept
{
    main_.setSettings (settings);
    const auto& s = main_.settings();
    safety_.setSettings ({ s.ceilingDb - safetyMarginDb, safetyLookaheadMs, safetyReleaseMs, 0.0 });
}

void TruePeakLimiter::reset() noexcept
{
    block_.reset();
    main_.reset();
    safety_.reset();
}

void TruePeakLimiter::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    block_.process (channels, numSamples, [this] (float* const* os, int c, int n) { main_.process (os, c, n); });
    safety_.process (channels, numChannels, numSamples);
}
} // namespace cirrus::core
