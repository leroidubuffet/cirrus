#pragma once

#include "cirrus/core/Realtime.h"

#include <vector>

namespace cirrus::core
{
struct ClipperSettings
{
    double ceilingDb = -1.0;  ///< output never exceeds this, in the oversampled domain
    double knee = 0.0;        ///< 0 hard clip ... 1 softest; the curve bends from ceiling * (1 - knee)
    double driveDb = 0.0;     ///< gain before the shape
};

/** Hard and soft clipper with first-order antiderivative antialiasing (issue #18).

    Runs inside OversampledBlock, on oversampled audio. The Python reference
    (reference/cirrus_ref/clipper.py) defines the shape, the ADAA and the droop
    compensation; tests compare this class against its golden outputs.

    In short: drive, then a fixed 6-tap linear-phase FIR that cancels the
    high-frequency droop ADAA's sample averaging would cause (flat within 0.001 dB
    to 20 kHz), then the shape through ADAA, with a midpoint fallback when
    successive samples are within 1e-6. Output never exceeds the ceiling.
    Delay: latencyOversampled samples at the oversampled rate; pass it to
    OversampledBlock::prepare as innerLatency.
*/
class Clipper
{
public:
    static constexpr int latencyOversampled = 3;

    /** Allocates per-channel state. */
    void prepare (int numChannels);

    /** Takes effect from the next process() call. Out-of-range values are clamped:
        ceiling to [-60, 0] dB, knee to [0, 1], drive to [-24, 36] dB. */
    void setSettings (const ClipperSettings& settings) noexcept;
    const ClipperSettings& settings() const noexcept { return settings_; }

    void reset() noexcept;

    /** Processes oversampled audio in place. */
    void process (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

private:
    struct ChannelState
    {
        double fir[5] {};   // last five compensated-filter inputs, newest first
        double prev = 0.0;  // previous shape input, for ADAA
    };

    double shape (double x) const noexcept CIRRUS_NONBLOCKING;
    double antiderivative (double x) const noexcept CIRRUS_NONBLOCKING;

    ClipperSettings settings_;
    double ceiling_ = 0.0, knee_ = 0.0, drive_ = 1.0;
    double a_ = 0.0, b_ = 0.0, fAtB_ = 0.0;  // knee start, knee end, F(b)
    std::vector<ChannelState> channels_;
};
} // namespace cirrus::core
