#include "cirrus/core/DelayLine.h"

#include <algorithm>
#include <stdexcept>

namespace cirrus::core
{
void DelayLine::prepare (int numChannels, int delaySamples)
{
    if (numChannels < 1 || delaySamples < 0)
        throw std::invalid_argument ("DelayLine: at least one channel and a non-negative delay");
    delay_ = delaySamples;
    buffers_.assign ((std::size_t) numChannels, std::vector<float> ((std::size_t) delaySamples, 0.0f));
    position_ = 0;
}

void DelayLine::reset() noexcept
{
    for (auto& b : buffers_)
        std::fill (b.begin(), b.end(), 0.0f);
    position_ = 0;
}

void DelayLine::process (const float* const* in, float* const* out, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING
{
    if (delay_ == 0)
    {
        for (int c = 0; c < numChannels; ++c)
            if (out[c] != in[c])
                std::copy (in[c], in[c] + numSamples, out[c]);
        return;
    }
    int pos = position_;
    for (int c = 0; c < numChannels; ++c)
    {
        auto& ring = buffers_[(std::size_t) c];
        pos = position_;
        for (int i = 0; i < numSamples; ++i)
        {
            const float x = in[c][i];
            out[c][i] = ring[(std::size_t) pos];
            ring[(std::size_t) pos] = x;
            if (++pos == delay_)
                pos = 0;
        }
    }
    position_ = pos;
}
} // namespace cirrus::core
