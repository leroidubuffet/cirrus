#include "cirrus/core/Playback.h"

#include <algorithm>
#include <cmath>

namespace cirrus::core
{
double normalizationGainDb (double integratedLufs, double truePeakDbtp, const PlaybackNormalization& n) noexcept CIRRUS_NONBLOCKING
{
    if (! std::isfinite (integratedLufs))
        return 0.0;
    const double gain = n.referenceLufs - integratedLufs;
    if (gain <= 0.0)
        return gain;
    if (! n.raisesQuietTracks)
        return 0.0;
    const double room = std::isfinite (truePeakDbtp) ? std::max (0.0, -n.headroomDb - truePeakDbtp) : gain;
    return std::min (gain, room);
}
} // namespace cirrus::core
