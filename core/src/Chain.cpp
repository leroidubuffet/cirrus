#include "cirrus/core/Chain.h"

namespace cirrus::core
{

void Chain::prepare (const ProcessSpec& spec)
{
    spec_ = spec;
    reset();
}

void Chain::reset() noexcept {}

void Chain::process (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING
{
    // Pass-through: the modules arrive in M1 and M2.
    (void) channels;
    (void) numChannels;
    (void) numSamples;
}

} // namespace cirrus::core
