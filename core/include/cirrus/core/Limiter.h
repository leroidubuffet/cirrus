#pragma once

#include "cirrus/core/Realtime.h"

#include <vector>

namespace cirrus::core
{
struct LimiterSettings
{
    double ceilingDb = -1.0;   ///< -24 to 0 dB, of whatever the detector measures
    double lookaheadMs = 5.0;  ///< 1 ms to the maximum given to prepare()
    double releaseMs = 40.0;   ///< fast-stage release, 1 to 2000 ms
    double adaptive = 1.0;     ///< 0 to 1: how much the slow stage takes over on sustained overload
};

/** What the limiter measures (issue #20). */
enum class PeakDetection
{
    samplePeak,      ///< |x| at the rate the limiter runs at
    truePeakInBlock, ///< inside the oversampled block: plus one halfband-interpolated point between samples
    truePeak8x       ///< at the base rate: plus the 7 points between samples of the 8x meter kernel
};

/** Two-stage lookahead limiter (issues #19 and #20).

    Per-sample required gain, sliding minimum over the lookahead, a slow stage
    for adaptive release and a fast stage with the set release, then two
    cascaded box filters no longer than the hold. The audio is delayed so the
    gain is already down when a peak arrives, and no detected peak exceeds the
    ceiling. The Python references (reference/cirrus_ref/limiter.py and
    true_peak.py) explain the design; tests compare this class against their
    golden outputs.

    The interpolating detectors need a few samples of future input, so they add
    a fixed delay. Latency is the maximum lookahead given to prepare() plus that
    delay, whatever the lookahead setting, so changing the setting never changes
    reported latency (ADR 0002). Prepared with a maximum of 0 ms and sample-peak
    detection, the limiter has no latency.
*/
class Limiter
{
public:
    static constexpr double defaultMaxLookaheadMs = 5.0;
    static constexpr double slowAttackMs = 400.0;
    static constexpr double slowReleaseMs = 500.0;

    /** Allocates. Throws std::invalid_argument for a bad rate, channel count, maximum lookahead
        or block factor. blockFactor is the oversampled block's factor when detection is
        truePeakInBlock (the limiter then runs at sampleRate = base rate * blockFactor). */
    void prepare (double sampleRate, int numChannels, double maxLookaheadMs = defaultMaxLookaheadMs,
                  PeakDetection detection = PeakDetection::samplePeak, int blockFactor = 1);

    /** Clamps out-of-range values (see LimiterSettings). Safe between process() calls. */
    void setSettings (const LimiterSettings& settings) noexcept;
    const LimiterSettings& settings() const noexcept { return settings_; }

    void reset() noexcept;

    int latencySamples() const noexcept { return maxLookahead_ + detectorDelay_; }
    int lookaheadSamples() const noexcept { return lookahead_; }
    int detectorDelay() const noexcept { return detectorDelay_; }

    /** Processes in place. A non-finite input sample is output as 0. */
    void process (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

    /** Deepest gain reduction during the last process() call, in dB (0 or negative). */
    double gainReductionDb() const noexcept { return lastReductionDb_; }

private:
    struct Box
    {
        std::vector<double> ring;
        int length = 1, pos = 0;
        double sum = 1.0;
        void fill (int newLength, double value) noexcept;
        double push (double x) noexcept;
    };

    void rebuildGainPath() noexcept;
    double gainFor (double peak) noexcept CIRRUS_NONBLOCKING;
    static int toSamples (double ms, double sampleRate) noexcept;

    double sampleRate_ = 48000.0;
    int numChannels_ = 0;
    int maxLookahead_ = 0;  // D
    int lookahead_ = 0;     // L
    LimiterSettings settings_;
    double ceiling_ = 1.0, attack_ = 0.0, slowRelease_ = 0.0, release_ = 0.0;

    // Gain path, indexed by core steps (input samples minus the detector delay).
    std::vector<double> required_, smoothed_;  // rings, D + 1 long
    std::vector<long long> dequeIndex_;
    std::vector<double> dequeValue_;
    int dequeHead_ = 0, dequeSize_ = 0;
    long long core_ = 0;
    int corePos_ = 0;   // core_ % ring, kept by wrapping: no division per sample (#30)
    int audioPos_ = 0;  // n_ % audio ring
    double slow_ = 1.0, fast_ = 1.0;
    Box box1_, box2_;

    // Interpolating detector.
    PeakDetection detection_ = PeakDetection::samplePeak;
    int factor_ = 1, detectorDelay_ = 0, span_ = 1, centreTap_ = 0;  // span: input samples a point can depend on
    // The detector's points are computed a chunk at a time, before the gain path runs over
    // them: several samples and phases at once, each point summed in the same order as a
    // point-by-point loop, so the results are bit-identical but the work vectorizes (#30).
    static constexpr int chunk = 256;
    int stride_ = 1;                             // phases padded: 1 for one phase, else 8
    std::vector<double> phaseTaps_;              // span * stride: tap k of phase j at k * stride + j
    std::vector<std::vector<double>> tails_;     // per channel, the last span - 1 inputs, oldest first
    std::vector<double> line_, segment_, centre_;  // scratch for one chunk
    std::vector<unsigned char> finite_;
    void detect (const float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;
    void processChunk (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;
    long long lastNonFinite_ = -1000000000LL;
    double segmentPrevious_ = 0.0;

    long long n_ = 0;                           // input samples seen
    std::vector<std::vector<float>> audio_;     // per channel, D + delay + 1 long
    double lastReductionDb_ = 0.0;
};
} // namespace cirrus::core
