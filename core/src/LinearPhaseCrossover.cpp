#include "cirrus/core/LinearPhaseCrossover.h"

#include "cirrus/core/Crossover.h"

#include <algorithm>
#include <cmath>

namespace cirrus::core
{
std::pair<int, int> LinearPhaseCrossover::layout (double sampleRate) noexcept
{
    const int scale = sampleRate <= 50000.0 ? 1 : sampleRate <= 100000.0 ? 2 : 4;
    return { 4096 * scale, 512 * scale };
}

void LinearPhaseCrossover::prepare (double sampleRate, int numChannels)
{
    sampleRate_ = sampleRate;
    numChannels_ = numChannels;
    std::tie (d_, p_) = layout (sampleRate);
    n_ = 2 * p_;
    k_ = (2 * d_ + 1 + p_ - 1) / p_;
    bins_ = p_ + 1;
    fft_.prepare (n_);

    const auto nch = (std::size_t) numChannels;
    kernels_.assign ((std::size_t) (maxFilters * k_ * bins_), {});
    nextKernels_.assign (kernels_.size(), {});
    fdl_.assign (nch * (std::size_t) (k_ * bins_), {});
    window_.assign (nch * (std::size_t) n_, 0.0);
    history_.assign (nch * (std::size_t) (d_ + p_), 0.0);
    lows_.assign ((std::size_t) maxFilters * nch * (std::size_t) p_, 0.0);
    out_.assign ((std::size_t) (maxFilters + 1) * nch * (std::size_t) p_, 0.0);
    work_.assign ((std::size_t) n_, {});
    accumulate_.assign ((std::size_t) bins_, {});
    nextLow_.assign ((std::size_t) p_, 0.0);
    g_.assign ((std::size_t) (2 * d_ + 1), 0.0);
    half_.assign ((std::size_t) (d_ + 1), 0.0);
    rampSteps_ = std::max (1, (int) std::lround (rampMs * sampleRate / 1000.0 / p_));
    reset();
}

void LinearPhaseCrossover::setBands (int numBands, const std::array<double, maxFilters>& frequencies) noexcept
{
    const auto previous = target_;
    target_ = frequencies;
    if (numBands != numBands_)
    {
        numBands_ = numBands;
        reset();
        return;
    }
    if (target_ == previous)
        return;  // the same frequencies again leave a glide under way alone
    bool moving = false;
    for (std::size_t f = 0; f < target_.size(); ++f)
    {
        ratio_[f] = std::pow (target_[f] / current_[f], 1.0 / rampSteps_);
        moving = moving || current_[f] != target_[f];
    }
    rampLeft_ = moving ? rampSteps_ : 0;
}

void LinearPhaseCrossover::reset() noexcept
{
    std::fill (fdl_.begin(), fdl_.end(), Complex {});
    std::fill (window_.begin(), window_.end(), 0.0);
    std::fill (history_.begin(), history_.end(), 0.0);
    std::fill (out_.begin(), out_.end(), 0.0);
    pos_ = fdlPos_ = historyPos_ = 0;
    current_ = target_;
    rampLeft_ = 0;
    crossfade_ = false;
    if (n_ > 0)
        for (int f = 0; f < maxFilters; ++f)
            design (current_[(std::size_t) f], kernels_.data() + kernelIndex (f, 0));
}

void LinearPhaseCrossover::design (double freq, Complex* out) noexcept
{
    // h = the autocorrelation of the Butterworth low-pass impulse response g, cut to 2d + 1
    // taps around its centre: multiband.linear_kernel, step for step.
    const auto lp = Biquad::lowpass (freq, sampleRate_);
    const int len = 2 * d_ + 1;
    Biquad::State s;
    for (int i = 0; i < len; ++i)
        g_[(std::size_t) i] = lp.run (i == 0 ? 1.0 : 0.0, s);
    Biquad::State r;
    for (int i = 0; i < len; ++i)
    {
        const double y = lp.run (g_[(std::size_t) (len - 1 - i)], r);
        if (i >= d_)
            half_[(std::size_t) (2 * d_ - i)] = y;  // half[m] = y[2d - m], m = 0 ... d
    }
    double sum = half_[0];
    for (int m = 1; m <= d_; ++m)
        sum += 2.0 * half_[(std::size_t) m];

    for (int k = 0; k < k_; ++k)
    {
        for (int i = 0; i < n_; ++i)
        {
            const int t = k * p_ + i;
            work_[(std::size_t) i] = i < p_ && t < len ? half_[(std::size_t) std::abs (t - d_)] / sum : 0.0;
        }
        fft_.forward (work_.data());
        std::copy (work_.begin(), work_.begin() + bins_, out + (std::size_t) (k * bins_));
    }
}

void LinearPhaseCrossover::convolve (const Complex* kernel, int channel, double* out) noexcept
{
    std::fill (accumulate_.begin(), accumulate_.end(), Complex {});
    for (int k = 0; k < k_; ++k)
    {
        const Complex* h = kernel + (std::size_t) (k * bins_);
        const Complex* x = fdl_.data() + fdlIndex (channel, (fdlPos_ - k + k_) % k_);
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

void LinearPhaseCrossover::processBlock() noexcept
{
    const int filters = numBands_ - 1;
    if (rampLeft_ > 0 && ! crossfade_ && filters > 0)
    {
        --rampLeft_;
        for (std::size_t f = 0; f < current_.size(); ++f)
            current_[f] = rampLeft_ == 0 ? target_[f] : current_[f] * ratio_[f];
        for (int f = 0; f < filters; ++f)
            design (current_[(std::size_t) f], nextKernels_.data() + kernelIndex (f, 0));
        crossfade_ = true;
    }

    const int ring = d_ + p_;
    fdlPos_ = (fdlPos_ + 1) % k_;
    for (int ch = 0; ch < numChannels_; ++ch)
    {
        double* win = window_.data() + (std::size_t) (ch * n_);
        for (int i = 0; i < n_; ++i)
            work_[(std::size_t) i] = win[i];
        fft_.forward (work_.data());
        std::copy (work_.begin(), work_.begin() + bins_, fdl_.begin() + (std::ptrdiff_t) fdlIndex (ch, fdlPos_));
        double* hist = history_.data() + (std::size_t) (ch * ring);
        for (int i = 0; i < p_; ++i)
            hist[(historyPos_ + i) % ring] = win[p_ + i];
        std::copy (win + p_, win + n_, win);  // the current block becomes the previous one
    }

    for (int f = 0; f < filters; ++f)
        for (int ch = 0; ch < numChannels_; ++ch)
        {
            double* low = lows_.data() + (std::size_t) ((f * numChannels_ + ch) * p_);
            convolve (kernels_.data() + kernelIndex (f, 0), ch, low);
            if (crossfade_)
            {
                double* next = nextLow_.data();
                convolve (nextKernels_.data() + kernelIndex (f, 0), ch, next);
                for (int i = 0; i < p_; ++i)
                {
                    const double w = (i + 1.0) / p_;
                    low[i] = (1.0 - w) * low[i] + w * next[i];
                }
            }
        }

    for (int ch = 0; ch < numChannels_; ++ch)
    {
        const double* hist = history_.data() + (std::size_t) (ch * ring);
        for (int b = 0; b < numBands_; ++b)
        {
            double* out = out_.data() + (std::size_t) ((b * numChannels_ + ch) * p_);
            const double* below = b == 0 ? nullptr : lows_.data() + (std::size_t) (((b - 1) * numChannels_ + ch) * p_);
            const double* above = b == filters ? nullptr : lows_.data() + (std::size_t) ((b * numChannels_ + ch) * p_);
            for (int i = 0; i < p_; ++i)
            {
                // The top edge of the top band is the input delayed by d.
                const double upper = above != nullptr ? above[i] : hist[(historyPos_ + i - d_ + ring) % ring];
                out[i] = upper - (below != nullptr ? below[i] : 0.0);
            }
        }
    }
    historyPos_ = (historyPos_ + p_) % ring;

    if (crossfade_)
    {
        std::swap (kernels_, nextKernels_);
        crossfade_ = false;
    }
}

void LinearPhaseCrossover::split (const double* const* input, int numChannels, int numSamples, double* const* const* bands) noexcept
{
    const int nch = std::min (numChannels, numChannels_);
    for (int i = 0; i < numSamples; ++i)
    {
        for (int ch = 0; ch < nch; ++ch)
        {
            window_[(std::size_t) (ch * n_ + p_ + pos_)] = input[ch][i];
            for (int b = 0; b < numBands_; ++b)
                bands[b][ch][i] = out_[(std::size_t) ((b * numChannels_ + ch) * p_ + pos_)];
        }
        if (++pos_ == p_)
        {
            processBlock();
            pos_ = 0;
        }
    }
}
} // namespace cirrus::core
