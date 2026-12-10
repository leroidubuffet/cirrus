#pragma once

#include "cirrus/core/Realtime.h"

namespace cirrus::core
{

struct ProcessSpec
{
    double sampleRate = 48000.0;
    int maxBlockSize = 512;
    int numChannels = 2;
};

/** The full mastering chain. For now it passes audio through unchanged.

    Real-time rules: process() never allocates, locks or does I/O (ADR 0003).
*/
class Chain
{
public:
    /** Called off the audio thread before processing starts. May allocate. */
    void prepare (const ProcessSpec& spec);

    /** Clears internal state without reallocating. */
    void reset() noexcept;

    /** Processes audio in place. channels holds numChannels pointers to numSamples samples. */
    void process (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

    /** Constant latency of the chain in samples (ADR 0002). */
    [[nodiscard]] int latencySamples() const noexcept { return 0; }

    [[nodiscard]] const ProcessSpec& spec() const noexcept { return spec_; }

private:
    ProcessSpec spec_ {};
};

} // namespace cirrus::core
