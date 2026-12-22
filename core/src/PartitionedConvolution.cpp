#include "cirrus/core/PartitionedConvolution.h"

#include <algorithm>
#include <cmath>

namespace cirrus::core
{
void KernelTransform::prepare (int blockSize, int taps)
{
    p_ = blockSize;
    k_ = (taps + p_ - 1) / p_;
    fft_.prepare (2 * p_);
    work_.assign ((std::size_t) (2 * p_), {});
}

void KernelTransform::transform (const double* taps, int len, Complex* out) noexcept
{
    const int n = 2 * p_, bins = p_ + 1;
    for (int k = 0; k < k_; ++k)
    {
        for (int i = 0; i < n; ++i)
        {
            const int t = k * p_ + i;
            work_[(std::size_t) i] = i < p_ && t < len ? taps[t] : 0.0;
        }
        fft_.forward (work_.data());
        std::copy (work_.begin(), work_.begin() + bins, out + (std::size_t) (k * bins));
    }
}

void PartitionedConvolution::prepare (int blockSize, int taps, int numChannels, int maxJobs)
{
    numChannels_ = numChannels;
    p_ = blockSize;
    n_ = 2 * p_;
    k_ = (taps + p_ - 1) / p_;
    bins_ = p_ + 1;
    maxJobs_ = maxJobs;
    fft_.prepare (n_);
    fdl_.assign ((std::size_t) numChannels * kernelSize(), {});
    staging_.assign ((std::size_t) numChannels * (std::size_t) p_, 0.0);
    window_.assign ((std::size_t) numChannels * (std::size_t) n_, 0.0);
    work_.assign ((std::size_t) n_, {});
    accumulate_.assign ((std::size_t) maxJobs * (std::size_t) bins_, {});
    jobs_.assign ((std::size_t) maxJobs, {});
    // An FFT of n points against a partition product of p + 1 complex multiply-adds: about
    // 5 n log2(n) against 4 n operations.
    fftCost_ = std::max (1, (int) std::lround (1.25 * std::log2 ((double) n_)));
    reset();
}

void PartitionedConvolution::reset() noexcept
{
    std::fill (fdl_.begin(), fdl_.end(), Complex {});
    std::fill (staging_.begin(), staging_.end(), 0.0);
    std::fill (window_.begin(), window_.end(), 0.0);
    fdlPos_ = 0;
    jobCount_ = step_ = steps_ = 0;
    done_ = total_ = 0;
}

void PartitionedConvolution::begin (const Job* jobs, int count) noexcept
{
    finish();
    fdlPos_ = (fdlPos_ + 1) % k_;
    for (int ch = 0; ch < numChannels_; ++ch)
    {
        double* win = window_.data() + (std::size_t) ch * (std::size_t) n_;
        std::copy (win + p_, win + n_, win);  // the last block becomes the previous one
        std::copy (input (ch), input (ch) + p_, win + p_);
    }
    jobCount_ = std::min (count, maxJobs_);
    std::copy (jobs, jobs + jobCount_, jobs_.begin());
    step_ = 0;
    steps_ = numChannels_ + jobCount_ * (k_ + 1);
    done_ = 0;
    total_ = (long long) (numChannels_ + jobCount_) * fftCost_ + (long long) jobCount_ * k_;
}

void PartitionedConvolution::workUntil (int samples) noexcept
{
    // The work due by now, rounded up, so the last sample of the block finishes it.
    const long long due = (total_ * std::clamp (samples, 0, p_) + p_ - 1) / p_;
    while (step_ < steps_ && done_ < due)
        runStep();
}

void PartitionedConvolution::runStep() noexcept
{
    const int s = step_++;
    if (s < numChannels_)
    {
        // The input FFT of channel s, into the newest slot of its delay line.
        const double* win = window_.data() + (std::size_t) s * (std::size_t) n_;
        for (int i = 0; i < n_; ++i)
            work_[(std::size_t) i] = win[i];
        fft_.forward (work_.data());
        std::copy (work_.begin(), work_.begin() + bins_, fdl_.begin() + (std::ptrdiff_t) fdlIndex (s, fdlPos_));
        done_ += fftCost_;
        return;
    }
    const int j = (s - numChannels_) / (k_ + 1), k = (s - numChannels_) % (k_ + 1);
    const Job& job = jobs_[(std::size_t) j];
    Complex* acc = accumulate_.data() + (std::size_t) j * (std::size_t) bins_;
    if (k < k_)
    {
        // Partition k of the FIR against the input k blocks back.
        if (k == 0)
            std::fill (acc, acc + bins_, Complex {});
        const Complex* h = job.kernel + (std::size_t) (k * bins_);
        const Complex* x = fdl_.data() + fdlIndex (job.channel, (fdlPos_ - k + k_) % k_);
        for (int b = 0; b < bins_; ++b)
        {
            const double hr = h[b].real(), hi = h[b].imag(), xr = x[b].real(), xi = x[b].imag();
            acc[b] += Complex { hr * xr - hi * xi, hr * xi + hi * xr };
        }
        done_ += 1;
        return;
    }
    // The input is real, so the spectrum is conjugate symmetric.
    for (int b = 0; b < bins_; ++b)
        work_[(std::size_t) b] = acc[b];
    for (int b = 1; b < p_; ++b)
        work_[(std::size_t) (n_ - b)] = std::conj (acc[b]);
    fft_.inverse (work_.data());
    const double scale = 1.0 / n_;
    for (int i = 0; i < p_; ++i)
        job.out[i] = work_[(std::size_t) (p_ + i)].real() * scale;
    done_ += fftCost_;
}
} // namespace cirrus::core
