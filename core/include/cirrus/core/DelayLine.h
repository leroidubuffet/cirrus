#pragma once

#include "cirrus/core/Realtime.h"

#include <vector>

namespace cirrus::core
{
/** A fixed delay of whole samples on several channels, for latency compensation.
    Input and output may be the same buffers. */
class DelayLine
{
public:
    /** Allocates. delaySamples >= 0. */
    void prepare (int numChannels, int delaySamples);
    void reset() noexcept;
    int delaySamples() const noexcept { return delay_; }

    /** out[c][i] = in[c][i - delay]; numChannels at most the prepared count. */
    void process (const float* const* in, float* const* out, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

private:
    int delay_ = 0, position_ = 0;
    std::vector<std::vector<float>> buffers_;  // one ring of length delay_ per channel
};
} // namespace cirrus::core
