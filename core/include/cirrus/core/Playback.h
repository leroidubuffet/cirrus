#pragma once

// How a streaming platform sets playback level (issues #23 and #24). The figures for each
// platform, with their sources, are in cirrus::delivery::targets().

#include "cirrus/core/Realtime.h"

namespace cirrus::core
{
struct PlaybackNormalization
{
    double referenceLufs = -14.0;   ///< the level the platform normalizes to
    bool raisesQuietTracks = true;  ///< whether tracks quieter than the reference are turned up
    double headroomDb = 1.0;        ///< when raising, the true peak is kept this far under 0 dBTP
};

/** The gain the platform applies to a track that measures integratedLufs and truePeakDbtp.
    Louder tracks are turned down to the reference. Quieter ones are turned up only if the
    platform does so, and no further than the headroom allows. 0 for silence. */
double normalizationGainDb (double integratedLufs, double truePeakDbtp, const PlaybackNormalization& n) noexcept CIRRUS_NONBLOCKING;
} // namespace cirrus::core
