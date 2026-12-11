#include "cirrus/codec/Codec.h"

#include <stdexcept>

// Platforms without a system AAC encoder (Linux): AAC is reported as unavailable.
namespace cirrus::codec
{
bool aacAvailable() noexcept
{
    return false;
}

Result aacRoundTrip (const std::vector<std::vector<float>>&, int, int)
{
    throw std::runtime_error ("AAC: no system encoder on this platform");
}
} // namespace cirrus::codec
