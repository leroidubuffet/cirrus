#pragma once

#include "cirrus/core/Realtime.h"

#include <vector>

namespace cirrus::core
{
struct LimiterSettings
{
    double ceilingDb = -1.0;   ///< sample-peak ceiling, -24 to 0 dBFS
    double lookaheadMs = 5.0;  ///< 1 ms to the maximum given to prepare()
    double releaseMs = 40.0;   ///< fast-stage release, 1 to 2000 ms
    double adaptive = 1.0;     ///< 0 to 1: how much the slow stage takes over on sustained overload
};

/** Two-stage lookahead limiter (issue #19).

    Per-sample required gain, sliding minimum over the lookahead, a slow stage
    for adaptive release and a fast stage with the set release, then two
    cascaded box filters no longer than the hold. The audio is delayed so the
    gain is already down when a peak arrives, and the output never exceeds
    the ceiling. The Python reference (reference/cirrus_ref/limiter.py)
    explains the design; tests compare this class against its golden outputs.

    Latency is the maximum lookahead given to prepare(), whatever the lookahead
    setting, so changing the setting never changes reported latency
    (ADR 0002). Prepared with a maximum of 0 ms, the limiter has no lookahead
    and no latency.

    The detector here is the sample peak at the rate the limiter runs at. True-peak
    detection at 8x is issue #20.
*/
class Limiter
{
public:
    static constexpr double defaultMaxLookaheadMs = 5.0;
    static constexpr double slowAttackMs = 400.0;
    static constexpr double slowReleaseMs = 500.0;

    /** Allocates. Throws std::invalid_argument for a bad rate, channel count or maximum lookahead. */
    void prepare (double sampleRate, int numChannels, double maxLookaheadMs = defaultMaxLookaheadMs);

    /** Clamps out-of-range values (see LimiterSettings). Safe between process() calls. */
    void setSettings (const LimiterSettings& settings) noexcept;
    const LimiterSettings& settings() const noexcept { return settings_; }

    void reset() noexcept;

    int latencySamples() const noexcept { return maxLookahead_; }
    int lookaheadSamples() const noexcept { return lookahead_; }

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
    static int toSamples (double ms, double sampleRate) noexcept;

    double sampleRate_ = 48000.0;
    int numChannels_ = 0;
    int maxLookahead_ = 0;  // D
    int lookahead_ = 0;     // L
    LimiterSettings settings_;
    double ceiling_ = 1.0, attack_ = 0.0, slowRelease_ = 0.0, release_ = 0.0;

    // Ring of required gains, D + 1 long; and of smoothed gains, D + 1 long.
    std::vector<double> required_, smoothed_;
    // Monotonic deque for the sliding minimum: indices into the running sample count.
    std::vector<long long> dequeIndex_;
    std::vector<double> dequeValue_;
    int dequeHead_ = 0, dequeSize_ = 0;
    long long n_ = 0;

    double slow_ = 1.0, fast_ = 1.0;
    Box box1_, box2_;

    std::vector<std::vector<float>> audio_;  // per channel, D + 1 long
    double lastReductionDb_ = 0.0;
};
} // namespace cirrus::core
