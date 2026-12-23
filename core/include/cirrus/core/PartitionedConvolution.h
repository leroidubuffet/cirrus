#pragma once

#include "cirrus/core/Fft.h"
#include "cirrus/core/Realtime.h"

#include <complex>
#include <vector>

namespace cirrus::core
{
/** A FIR cut into the partition spectra PartitionedConvolution runs: k = ceil(taps / p)
    partitions, each the spectrum (bins 0 to p) of a 2p point FFT. Owns its own scratch, so
    a worker can design kernels while the audio thread convolves. */
class KernelTransform
{
public:
    using Complex = std::complex<double>;

    /** Allocates. p must be a power of two. */
    void prepare (int blockSize, int taps);
    /** Complex values in one FIR's spectra. */
    std::size_t kernelSize() const noexcept { return (std::size_t) k_ * (std::size_t) (p_ + 1); }

    /** Cuts taps[0 .. len) (len no more than the taps given to prepare) into the partition
        spectra at out, kernelSize() values. */
    void transform (const double* taps, int len, Complex* out) noexcept CIRRUS_NONBLOCKING;

private:
    int p_ = 0, k_ = 0;
    Fft fft_;
    std::vector<Complex> work_;  // 2p
};

/** Uniformly partitioned FFT convolution (overlap-save) of real signals with FIRs, shared by
    the linear-phase crossovers (#34) and the linear-phase EQ (#32).

    Input arrives in blocks of p samples per channel. Each block, begin() takes in the block
    just written to input() with a list of jobs, each a FIR (spectra from KernelTransform)
    applied to one channel. The work (an FFT of the block per channel, the partition
    products and an inverse FFT per job) is not done at once: workUntil() does the share
    due after a given number of the next block's samples, so the cost spreads evenly over
    the callbacks of the next block (ADR 0003, point 7), and finish() does the rest. A job's
    output is ready after finish(): for a FIR h, out[i] = sum over t of h[t] x[n + i - t],
    with n the first sample of the block begun. All the work after prepare() allocates
    nothing.
*/
class PartitionedConvolution
{
public:
    using Complex = std::complex<double>;

    struct Job
    {
        const Complex* kernel = nullptr;  ///< kernelSize() values
        int channel = 0;
        double* out = nullptr;            ///< p samples, written by the job's last step
    };

    /** Allocates. p must be a power of two. Up to maxJobs jobs per block. */
    void prepare (int blockSize, int taps, int numChannels, int maxJobs);
    /** Clears the input history and drops the jobs of the block under way. */
    void reset() noexcept;

    int blockSize() const noexcept { return p_; }
    std::size_t kernelSize() const noexcept { return (std::size_t) k_ * (std::size_t) bins_; }

    /** Where the caller writes channel ch's next block, p samples. */
    double* input (int ch) noexcept { return staging_.data() + (std::size_t) ch * (std::size_t) p_; }

    /** Takes in the block now in input() and the jobs to run on it (copied; at most maxJobs).
        The previous block's work must be finished. */
    void begin (const Job* jobs, int count) noexcept CIRRUS_NONBLOCKING;

    /** Does the block's work up to the share due once `samples` (0 to p) of the next block
        have arrived. */
    void workUntil (int samples) noexcept CIRRUS_NONBLOCKING;

    /** Does whatever work is left: every job's output is then ready. */
    void finish() noexcept CIRRUS_NONBLOCKING { workUntil (p_); }

private:
    std::size_t fdlIndex (int ch, int slot) const noexcept
    {
        return ((std::size_t) ch * (std::size_t) k_ + (std::size_t) slot) * (std::size_t) bins_;
    }
    /** Runs the next step of the block and counts its cost. */
    void runStep() noexcept CIRRUS_NONBLOCKING;

    int numChannels_ = 0, p_ = 0, n_ = 0, k_ = 0, bins_ = 0, maxJobs_ = 0;
    Fft fft_;
    std::vector<Complex> fdl_;      // [channel][slot][bin]: input spectra, newest at fdlPos_
    int fdlPos_ = 0;
    std::vector<double> staging_;   // [channel][p]: the block being written
    std::vector<double> window_;    // [channel][2p]: previous and current input block
    std::vector<Complex> work_;     // n
    std::vector<Complex> accumulate_;  // [job][bins]
    std::vector<Job> jobs_;

    // The block's schedule: first an FFT per channel, then per job k partition products and
    // an inverse FFT. Costs in partition products; an FFT counts fftCost_.
    int jobCount_ = 0;
    int step_ = 0, steps_ = 0;
    long long done_ = 0, total_ = 0;
    int fftCost_ = 1;
};
} // namespace cirrus::core
