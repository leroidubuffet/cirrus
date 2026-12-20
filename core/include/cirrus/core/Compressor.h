#pragma once

#include "cirrus/core/Realtime.h"

#include <array>
#include <vector>

namespace cirrus::core
{
struct CompressorSettings
{
    double thresholdDb = -18.0;  ///< -60 to 0 dB
    double ratio = 2.0;          ///< 1 to 20
    double kneeDb = 6.0;         ///< 0 (hard) to 24 dB, centred on the threshold
    double attackMs = 30.0;      ///< 0.1 to 300 ms
    double releaseMs = 200.0;    ///< 5 to 5000 ms
    double adaptive = 1.0;       ///< 0 to 1: how much the slow detector holds the release on sustained compression
    double makeupDb = 0.0;       ///< -12 to 24 dB
    double mix = 1.0;            ///< 0 (dry) to 1 (fully compressed), for parallel compression
    double sidechainHz = 0.0;    ///< sidechain high-pass cutoff, 20 to 500 Hz; 0 (or under 20) is off
    double rmsMs = 5.0;          ///< RMS detector time constant, 1 to 100 ms; 0 (or under 1) is the peak detector
};

/** Wideband feed-forward compressor (issue #34).

    Log-domain gain computer with a soft knee, branching attack and release in
    dB, and a slow detector that holds the release on sustained compression
    (program-dependent release). The detector is RMS (the default) or peak,
    linked on the loudest channel, optionally through a second-order
    Butterworth high-pass; RMS is calibrated so a sine reads its peak level. The
    Python reference (reference/cirrus_ref/compressor.py) explains the design;
    tests compare this class against its golden outputs.

    No lookahead and no latency. Ratio 1, a threshold above the signal or mix 0
    return the input bit for bit. Changes to makeup and mix ramp over 20 ms;
    the detectors smooth changes to everything else.
*/
class Compressor
{
public:
    static constexpr double slowAttackMs = 300.0;
    static constexpr double releaseRatio = 4.0;  ///< slow release = releaseRatio * release
    static constexpr double floorDb = -200.0;
    static constexpr double tinyDb = 1e-9;       ///< detector values below this snap to 0
    static constexpr double tinySquare = 1e-30;  ///< and mean squares below this
    static constexpr double rampMs = 20.0;

    /** Allocates. Throws std::invalid_argument for a bad rate or channel count. */
    void prepare (double sampleRate, int numChannels);

    /** Clamps out-of-range values (see CompressorSettings). Safe between process() calls. */
    void setSettings (const CompressorSettings& settings) noexcept;
    const CompressorSettings& settings() const noexcept { return settings_; }

    /** Clears the detectors and filters and jumps makeup and mix to their settings. */
    void reset() noexcept;

    int latencySamples() const noexcept { return 0; }

    /** What the static curve takes off a level, in dB (0 or more). */
    static double reductionDb (double levelDb, double thresholdDb, double ratio, double kneeDb) noexcept;

    void process (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;
    /** The same in double precision, for audio that stays in double, such as crossover bands. */
    void process (double* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

    /** The deepest reduction during the last process() call, in dB (0 or less), for meters. */
    double gainReductionDb() const noexcept { return lastReductionDb_; }

private:
    template <typename Sample>
    void processSamples (Sample* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

    double sampleRate_ = 48000.0;
    int numChannels_ = 0;
    CompressorSettings settings_;
    double attack_ = 0.0, release_ = 0.0, slowAttack_ = 0.0, slowRelease_ = 0.0;
    bool filtered_ = false;
    std::array<double, 5> hp_ {};             // b0, b1, b2, a1, a2
    std::vector<std::array<double, 4>> z_;    // per channel: x1, x2, y1, y2
    std::vector<double> meanSquare_;          // per channel, RMS mode
    bool rms_ = true;
    double average_ = 0.0;
    double fast_ = 0.0, slow_ = 0.0;
    double makeup_ = 0.0, mix_ = 1.0;         // current values, ramping toward the settings
    double makeupStep_ = 0.0, mixStep_ = 0.0;
    int rampLength_ = 1, rampLeft_ = 0;
    double lastReductionDb_ = 0.0;
};
} // namespace cirrus::core
