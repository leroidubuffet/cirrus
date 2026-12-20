#pragma once

#include "cirrus/core/Fft.h"
#include "cirrus/core/Realtime.h"

#include <array>
#include <complex>
#include <utility>
#include <vector>

namespace cirrus::core
{
/** Linear-phase crossovers with the Linkwitz-Riley magnitudes (issue #34).

    Crossover uses this in its linear phase mode. Each crossover is a
    symmetric FIR of 2D + 1 taps whose response is the LR4 low-pass
    magnitude with zero phase; the band above it is the delayed input minus
    that, which has the LR4 high-pass magnitude. The bands sum to the input
    delayed by D, exactly. The Python reference (multiband.linear_kernel and
    split_linear) explains the design.

    The FIRs run as uniformly partitioned FFT convolutions (overlap-save) in
    blocks of P samples, so the latency is D + P whatever the settings: about
    100 ms at every rate (layout()). The work happens once per P samples.
    Frequency changes step over 20 ms, one step per block, each crossfaded
    across its block from the old filters to the new.
*/
class LinearPhaseCrossover
{
public:
    static constexpr int maxFilters = 3;
    static constexpr double rampMs = 20.0;

    /** (D, P) for a sample rate, as multiband.linear_layout. */
    static std::pair<int, int> layout (double sampleRate) noexcept;

    /** Allocates. The caller (Crossover) has checked the rate and channel count. */
    void prepare (double sampleRate, int numChannels);

    /** Frequencies already clamped by Crossover. Changing numBands clears the state. */
    void setBands (int numBands, const std::array<double, maxFilters>& frequencies) noexcept;

    void reset() noexcept;

    int latencySamples() const noexcept { return d_ + p_; }

    /** As Crossover::split, with every band delayed by latencySamples(). */
    void split (const double* const* input, int numChannels, int numSamples, double* const* const* bands) noexcept CIRRUS_NONBLOCKING;

private:
    using Complex = std::complex<double>;

    void processBlock() noexcept CIRRUS_NONBLOCKING;
    /** Designs the low-pass at freq into the partition spectra at out (k_ blocks of p_ + 1 bins). */
    void design (double freq, Complex* out) noexcept CIRRUS_NONBLOCKING;
    /** One filter's output for the block: the last p_ samples of the overlap-save result. */
    void convolve (const Complex* kernel, int channel, double* out) noexcept CIRRUS_NONBLOCKING;

    std::size_t kernelIndex (int filter, int partition) const noexcept
    {
        return ((std::size_t) filter * (std::size_t) k_ + (std::size_t) partition) * (std::size_t) bins_;
    }
    std::size_t fdlIndex (int channel, int slot) const noexcept
    {
        return ((std::size_t) channel * (std::size_t) k_ + (std::size_t) slot) * (std::size_t) bins_;
    }

    double sampleRate_ = 48000.0;
    int numChannels_ = 0, numBands_ = 1;
    int d_ = 0, p_ = 0, n_ = 0, k_ = 0, bins_ = 0;
    Fft fft_;

    std::array<double, maxFilters> target_ { 150.0, 2500.0, 8000.0 }, current_ = target_, ratio_ { 1.0, 1.0, 1.0 };
    int rampSteps_ = 1, rampLeft_ = 0;
    bool crossfade_ = false;

    std::vector<Complex> kernels_, nextKernels_;  // [filter][partition][bin], bins 0 ... p
    std::vector<Complex> fdl_;                    // [channel][slot][bin]: input spectra, newest at fdlPos_
    int fdlPos_ = 0;
    std::vector<double> window_;                  // [channel][2p]: previous and current input block
    std::vector<double> history_;                 // [channel][d + p]: input ring, for the delayed top band
    int historyPos_ = 0;
    std::vector<double> lows_;                    // [filter][channel][p]: this block's low-pass outputs
    std::vector<double> out_;                     // [band][channel][p]: bands being output
    int pos_ = 0;

    std::vector<Complex> work_, accumulate_;  // n and p + 1
    std::vector<double> nextLow_;             // p: a filter's output with the next kernels, while crossfading
    std::vector<double> g_, half_;                              // design scratch: 2d + 1 and d + 1
};
} // namespace cirrus::core
