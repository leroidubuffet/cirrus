#pragma once

#include "cirrus/core/Realtime.h"

#include <vector>

namespace cirrus::core
{
/** Filters for the up and down conversion (ADR 0001, ADR 0002). */
enum class OversamplingMode
{
    linearPhase,  ///< FIR halfbands; reports an exact latency. Standard and render modes.
    lowLatency    ///< IIR allpass halfbands; minimum phase, reports 0 latency. Zero-latency mode.
};

/** The Kaiser-windowed FIR halfband the linear-phase block uses: unity DC gain, 4k + 3 taps,
    at least 120 dB of stopband attenuation. transition is the half-width of the transition
    band around 0.25, in cycles per sample at the output rate. */
std::vector<double> halfbandKernel (double transition);

/** 4x below 88.2 kHz, 2x below 176.4 kHz, 1x above (ADR 0001). */
int oversamplingFactor (double sampleRate) noexcept;

/** The shared oversampled block: one up and down conversion for the nonlinear modules
    (colour, clipper, limiter), so their latency and filter error do not stack.

    The Python reference (reference/cirrus_ref/oversampling.py) defines the filters and
    sample alignment; tests compare this class against its golden outputs. Both modes
    pass up to 0.45 fs flat and reach at least 120 dB of stopband attenuation, so
    nothing above 0.55 fs folds back below 0.45 fs.

    Usage, on the audio thread:

        block.process (channels, numSamples, [&] (float* const* os, int numChannels, int numOsSamples)
        {
            // nonlinear processing at block.oversampledRate()
        });

    or upsample(), work on oversampledChannels(), then downsample(). In-place use
    (the same buffers in and out) is fine: upsample() copies the input first.
*/
class OversampledBlock
{
public:
    static constexpr int maxChannels = 8;

    /** Allocates. Throws std::invalid_argument for a bad rate, block size or channel count.
        innerLatency is the delay, in oversampled samples, of the processing run inside the
        block (Clipper::latencyOversampled, for example). In linearPhase mode the block pads
        so the total stays a whole number of base-rate samples, and reports it. */
    void prepare (double sampleRate, int maxBlockSize, int numChannels, OversamplingMode mode, int innerLatency = 0);

    /** Clears all filter state. */
    void reset() noexcept;

    int factor() const noexcept { return factor_; }
    double oversampledRate() const noexcept { return sampleRate_ * factor_; }
    OversamplingMode mode() const noexcept { return mode_; }
    int numChannels() const noexcept { return numChannels_; }

    /** Latency in base-rate samples, including innerLatency. Exact in linearPhase mode (the round
        trip is a pure delay of this many samples in the passband). In lowLatency mode it is 0, or
        innerLatency at 1x where that delay is whole samples. */
    int latencySamples() const noexcept { return latency_; }

    /** Converts numSamples (at most maxBlockSize) base-rate samples per channel up into the
        internal buffer and returns the number of oversampled frames, numSamples * factor(). */
    int upsample (const float* const* input, int numSamples) noexcept CIRRUS_NONBLOCKING;

    /** The oversampled audio written by upsample(), one pointer per channel. */
    float* const* oversampledChannels() noexcept { return osPointers_.data(); }

    /** Converts the internal buffer (numSamples * factor() frames) back down into output. */
    void downsample (float* const* output, int numSamples) noexcept CIRRUS_NONBLOCKING;

    /** upsample(), fn (oversampledChannels(), numChannels(), numSamples * factor()), downsample(). */
    template <typename Fn>
    void process (float* const* io, int numSamples, Fn&& fn) noexcept
    {
        const int n = upsample (io, numSamples);
        fn (oversampledChannels(), numChannels_, n);
        downsample (io, numSamples);
    }

private:
    struct FirStage
    {
        std::vector<double> evenTaps;  // h[0], h[2], ... ; the centre tap is 0.5
        int halfDelay = 0;             // k, where the kernel has 4k + 3 taps
    };

    struct ChannelState
    {
        // Per stage: FIR histories, or IIR allpass states (x1, y1 per section).
        std::vector<std::vector<double>> upHistory, downEvenHistory, downOddHistory;
        std::vector<std::vector<double>> upA, upB, downA, downB;
        std::vector<double> downOddDelay;  // IIR: B(odd)[n - 1]
        std::vector<float> pad;            // top-rate delay that rounds latency to whole samples
        int padPos = 0;
    };

    void upStage (int stage, ChannelState& c, const double* in, int n, double* out) noexcept CIRRUS_NONBLOCKING;
    void downStage (int stage, ChannelState& c, const double* in, int n, double* out) noexcept CIRRUS_NONBLOCKING;

    double sampleRate_ = 48000.0;
    int maxBlockSize_ = 0;
    int numChannels_ = 0;
    int factor_ = 1;
    int stages_ = 0;
    int latency_ = 0;
    int padLength_ = 0;
    OversamplingMode mode_ = OversamplingMode::linearPhase;

    std::vector<FirStage> fir_;
    std::vector<std::vector<double>> iirA_, iirB_;  // per stage: even- and odd-indexed coefficients

    std::vector<ChannelState> channels_;
    std::vector<std::vector<float>> osBuffers_;
    std::vector<float*> osPointers_;
    std::vector<double> workA_, workB_, scratch_;  // stage buffers, maxBlockSize * factor long
    std::vector<double> dots_;                     // one stage's FIR sums, osLength long
};
} // namespace cirrus::core
