#include "cirrus/core/PartitionedConvolution.h"

#include <algorithm>

namespace cirrus::core
{
void PartitionedConvolution::prepare (int blockSize, int taps, int numChannels)
{
    numChannels_ = numChannels;
    p_ = blockSize;
    n_ = 2 * p_;
    k_ = (taps + p_ - 1) / p_;
    bins_ = p_ + 1;
    fft_.prepare (n_);
    fdl_.assign ((std::size_t) numChannels * kernelSize(), {});
    window_.assign ((std::size_t) numChannels * (std::size_t) n_, 0.0);
    work_.assign ((std::size_t) n_, {});
    accumulate_.assign ((std::size_t) bins_, {});
    reset();
}

void PartitionedConvolution::reset() noexcept
{
    std::fill (fdl_.begin(), fdl_.end(), Complex {});
    std::fill (window_.begin(), window_.end(), 0.0);
    fdlPos_ = 0;
}

void PartitionedConvolution::transformKernel (const double* taps, int len, Complex* out) noexcept
{
    for (int k = 0; k < k_; ++k)
    {
        for (int i = 0; i < n_; ++i)
        {
            const int t = k * p_ + i;
            work_[(std::size_t) i] = i < p_ && t < len ? taps[t] : 0.0;
        }
        fft_.forward (work_.data());
        std::copy (work_.begin(), work_.begin() + bins_, out + (std::size_t) (k * bins_));
    }
}

void PartitionedConvolution::advance() noexcept
{
    fdlPos_ = (fdlPos_ + 1) % k_;
    for (int ch = 0; ch < numChannels_; ++ch)
    {
        double* win = window_.data() + (std::size_t) ch * (std::size_t) n_;
        for (int i = 0; i < n_; ++i)
            work_[(std::size_t) i] = win[i];
        fft_.forward (work_.data());
        std::copy (work_.begin(), work_.begin() + bins_, fdl_.begin() + (std::ptrdiff_t) fdlIndex (ch, fdlPos_));
        std::copy (win + p_, win + n_, win);  // the current block becomes the previous one
    }
}

void PartitionedConvolution::convolve (const Complex* kernel, int ch, double* out) noexcept
{
    std::fill (accumulate_.begin(), accumulate_.end(), Complex {});
    for (int k = 0; k < k_; ++k)
    {
        const Complex* h = kernel + (std::size_t) (k * bins_);
        const Complex* x = fdl_.data() + fdlIndex (ch, (fdlPos_ - k + k_) % k_);
        for (int b = 0; b < bins_; ++b)
        {
            const double hr = h[b].real(), hi = h[b].imag(), xr = x[b].real(), xi = x[b].imag();
            accumulate_[(std::size_t) b] += Complex { hr * xr - hi * xi, hr * xi + hi * xr };
        }
    }
    // The input is real, so the spectrum is conjugate symmetric.
    for (int b = 0; b < bins_; ++b)
        work_[(std::size_t) b] = accumulate_[(std::size_t) b];
    for (int b = 1; b < p_; ++b)
        work_[(std::size_t) (n_ - b)] = std::conj (accumulate_[(std::size_t) b]);
    fft_.inverse (work_.data());
    const double scale = 1.0 / n_;
    for (int i = 0; i < p_; ++i)
        out[i] = work_[(std::size_t) (p_ + i)].real() * scale;
}
} // namespace cirrus::core
