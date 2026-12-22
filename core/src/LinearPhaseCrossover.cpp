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
    conv_.prepare (p_, 2 * d_ + 1, numChannels);

    const auto nch = (std::size_t) numChannels;
    kernels_.assign ((std::size_t) maxFilters * conv_.kernelSize(), {});
    nextKernels_.assign (kernels_.size(), {});
    history_.assign (nch * (std::size_t) (d_ + p_), 0.0);
    lows_.assign ((std::size_t) maxFilters * nch * (std::size_t) p_, 0.0);
    out_.assign ((std::size_t) (maxFilters + 1) * nch * (std::size_t) p_, 0.0);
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
    conv_.reset();
    std::fill (history_.begin(), history_.end(), 0.0);
    std::fill (out_.begin(), out_.end(), 0.0);
    pos_ = historyPos_ = 0;
    current_ = target_;
    rampLeft_ = 0;
    crossfade_ = false;
    if (p_ > 0)
        for (int f = 0; f < maxFilters; ++f)
            design (current_[(std::size_t) f], kernels_.data() + kernelIndex (f));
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
    for (int t = 0; t < len; ++t)  // g_ is free again: it takes the taps
        g_[(std::size_t) t] = half_[(std::size_t) std::abs (t - d_)] / sum;
    conv_.transformKernel (g_.data(), len, out);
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
            design (current_[(std::size_t) f], nextKernels_.data() + kernelIndex (f));
        crossfade_ = true;
    }

    const int ring = d_ + p_;
    for (int ch = 0; ch < numChannels_; ++ch)
    {
        const double* in = conv_.input (ch);
        double* hist = history_.data() + (std::size_t) (ch * ring);
        for (int i = 0; i < p_; ++i)
            hist[(historyPos_ + i) % ring] = in[i];
    }
    conv_.advance();

    for (int f = 0; f < filters; ++f)
        for (int ch = 0; ch < numChannels_; ++ch)
        {
            double* low = lows_.data() + (std::size_t) ((f * numChannels_ + ch) * p_);
            conv_.convolve (kernels_.data() + kernelIndex (f), ch, low);
            if (crossfade_)
            {
                double* next = nextLow_.data();
                conv_.convolve (nextKernels_.data() + kernelIndex (f), ch, next);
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
            conv_.input (ch)[pos_] = input[ch][i];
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
