#pragma once

#include "cirrus/core/Fft.h"
#include "cirrus/core/Realtime.h"

#include <complex>
#include <vector>

namespace cirrus::core
{
/** Uniformly partitioned FFT convolution (overlap-save) of real signals with FIRs, shared by
    the linear-phase crossovers (#34) and the linear-phase EQ (#32).

    Input arrives in blocks of p samples per channel. Each FIR of up to `taps` taps is cut
    into k = ceil(taps / p) partitions, each kept as the spectrum (bins 0 to p) of a 2p point
    FFT. Each block, advance() transforms the last two input blocks of every channel into
    the frequency-domain delay line, and convolve() gives a FIR's output for the block: for
    an FIR h, out[i] = sum over t of h[t] x[n + i - t], with n the first sample of the block
    just pushed. All the work after prepare() allocates nothing.
*/
class PartitionedConvolution
{
public:
    using Complex = std::complex<double>;

    /** Allocates. p must be a power of two. */
    void prepare (int blockSize, int taps, int numChannels);
    void reset() noexcept;

    int blockSize() const noexcept { return p_; }
    /** Complex values in one FIR's spectra. */
    std::size_t kernelSize() const noexcept { return (std::size_t) k_ * (std::size_t) bins_; }

    /** Cuts taps[0 .. len) (len no more than the taps given to prepare) into the partition
        spectra at out, kernelSize() values. */
    void transformKernel (const double* taps, int len, Complex* out) noexcept CIRRUS_NONBLOCKING;

    /** Where the caller writes channel ch's next block, p samples. */
    double* input (int ch) noexcept { return window_.data() + (std::size_t) ch * (std::size_t) n_ + (std::size_t) p_; }

    /** Takes in the block now in input(): call once per block, before convolve(). */
    void advance() noexcept CIRRUS_NONBLOCKING;

    /** Channel ch through the FIR whose spectra are at kernel, for the block: p samples. */
    void convolve (const Complex* kernel, int ch, double* out) noexcept CIRRUS_NONBLOCKING;

private:
    std::size_t fdlIndex (int ch, int slot) const noexcept
    {
        return ((std::size_t) ch * (std::size_t) k_ + (std::size_t) slot) * (std::size_t) bins_;
    }

    int numChannels_ = 0, p_ = 0, n_ = 0, k_ = 0, bins_ = 0;
    Fft fft_;
    std::vector<Complex> fdl_;   // [channel][slot][bin]: input spectra, newest at fdlPos_
    int fdlPos_ = 0;
    std::vector<double> window_; // [channel][2p]: previous and current input block
    std::vector<Complex> work_, accumulate_;  // n and p + 1
};
} // namespace cirrus::core
