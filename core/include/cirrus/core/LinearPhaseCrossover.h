#pragma once

#include "cirrus/core/PartitionedConvolution.h"
#include "cirrus/core/Realtime.h"
#include "cirrus/core/WorkerPool.h"

#include <array>
#include <complex>
#include <memory>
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
    blocks of P samples. A block's convolution is spread over the callbacks of
    the next block (issue #92), so the latency is D + 2P whatever the settings:
    about 107 ms at 48 kHz (layout()). Frequency changes step over 20 ms, one
    step per block, each crossfaded across its block from the old filters to
    the new. The filters are designed at the block where they change
    (DesignMode::synchronous) or on the WorkerPool (DesignMode::background),
    where a step lands a few milliseconds later.
*/
class LinearPhaseCrossover
{
public:
    static constexpr int maxFilters = 3;
    static constexpr double rampMs = 20.0;

    /** (D, P) for a sample rate, as multiband.linear_layout. */
    static std::pair<int, int> layout (double sampleRate) noexcept;
    /** D + 2P, as multiband.linear_latency. */
    static int latency (double sampleRate) noexcept
    {
        const auto [d, p] = layout (sampleRate);
        return d + 2 * p;
    }

    LinearPhaseCrossover();
    ~LinearPhaseCrossover();
    LinearPhaseCrossover (LinearPhaseCrossover&&) noexcept;
    LinearPhaseCrossover& operator= (LinearPhaseCrossover&&) noexcept;

    /** Allocates. The caller (Crossover) has checked the rate and channel count. In
        background mode the crossover joins the WorkerPool. */
    void prepare (double sampleRate, int numChannels, DesignMode mode);

    /** Frequencies already clamped by Crossover. Changing numBands clears the state. */
    void setBands (int numBands, const std::array<double, maxFilters>& frequencies) noexcept;

    void reset() noexcept;

    int latencySamples() const noexcept { return d_ + 2 * p_; }

    /** As Crossover::split, with every band delayed by latencySamples(). */
    void split (const double* const* input, int numChannels, int numSamples, double* const* const* bands) noexcept CIRRUS_NONBLOCKING;

    /** For tests and tools: waits until no worker is designing for this crossover. */
    void waitForDesign() const noexcept;

private:
    using Complex = PartitionedConvolution::Complex;
    struct Designer;
    struct Task;

    /** At the end of each input block: the previous block into out_, then the new block's work. */
    void endBlock() noexcept CIRRUS_NONBLOCKING;
    void beginBlock() noexcept CIRRUS_NONBLOCKING;
    void combine() noexcept CIRRUS_NONBLOCKING;

    std::size_t kernelIndex (int filter) const noexcept { return (std::size_t) filter * conv_.kernelSize(); }
    std::size_t bufferIndex (int filter, int ch) const noexcept { return (std::size_t) ((filter * numChannels_ + ch) * p_); }

    DesignMode mode_ = DesignMode::synchronous;
    int numChannels_ = 0, numBands_ = 1;
    int d_ = 0, p_ = 0;
    PartitionedConvolution conv_;
    std::unique_ptr<Task> task_;  // the designer, and the kernels a worker fills

    std::array<double, maxFilters> target_ { 150.0, 2500.0, 8000.0 }, current_ = target_, ratio_ { 1.0, 1.0, 1.0 };
    int rampSteps_ = 1, rampLeft_ = 0;
    bool fading_ = false, started_ = false;  // fading_: the block under way crossfades
    int blockFilters_ = 0;                   // filters in the block under way
    bool pending_ = false;                   // background: current_ waits for a free worker

    std::vector<Complex> kernels_, nextKernels_;  // [filter][partition][bin], bins 0 ... p
    std::vector<double> history_;                 // [channel][d + p]: input ring, for the delayed top band
    int historyPos_ = 0;
    std::vector<double> lows_, nextLows_;         // [filter][channel][p]: the block's low-pass outputs, old and new filters
    std::vector<double> delayed_;                 // [channel][p]: the block's input delayed by d
    std::vector<double> out_;                     // [band][channel][p]: bands being output
    int pos_ = 0;
};
} // namespace cirrus::core
