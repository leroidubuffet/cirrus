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

/** Frequencies to partition spectra. */
struct LinearPhaseCrossover::Designer
{
    void prepare (double sampleRate, int d, int p)
    {
        sampleRate_ = sampleRate;
        d_ = d;
        transform_.prepare (p, 2 * d + 1);
        g_.assign ((std::size_t) (2 * d + 1), 0.0);
        half_.assign ((std::size_t) (d + 1), 0.0);
    }

    /** The low-pass at freq into its partition spectra at out. */
    void design (double freq, Complex* out) noexcept CIRRUS_NONBLOCKING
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
        transform_.transform (g_.data(), len, out);
    }

    /** Every filter, into kernels. */
    void designAll (const std::array<double, maxFilters>& freqs, std::vector<Complex>& kernels, int filters) noexcept CIRRUS_NONBLOCKING
    {
        for (int f = 0; f < filters; ++f)
            design (freqs[(std::size_t) f], kernels.data() + (std::size_t) f * transform_.kernelSize());
    }

    double sampleRate_ = 48000.0;
    int d_ = 0;
    KernelTransform transform_;
    std::vector<double> g_, half_;  // 2d + 1 and d + 1
};

struct LinearPhaseCrossover::Task final : BackgroundTask
{
    ~Task() override { leavePool(); }
    void run() noexcept override { designer.designAll (freqs, kernels, maxFilters); }

    Designer designer;
    std::array<double, maxFilters> freqs {};  // the job: written by the audio thread before post()
    std::vector<Complex> kernels;             // the result
};

LinearPhaseCrossover::LinearPhaseCrossover() : task_ (std::make_unique<Task>()) {}
LinearPhaseCrossover::~LinearPhaseCrossover() = default;
LinearPhaseCrossover::LinearPhaseCrossover (LinearPhaseCrossover&&) noexcept = default;
LinearPhaseCrossover& LinearPhaseCrossover::operator= (LinearPhaseCrossover&&) noexcept = default;

void LinearPhaseCrossover::prepare (double sampleRate, int numChannels, DesignMode mode)
{
    task_->leavePool();  // no worker may touch what is reallocated below
    mode_ = mode;
    numChannels_ = numChannels;
    std::tie (d_, p_) = layout (sampleRate);
    // Per filter and channel, the old filter's job and, while fading, the new one's.
    conv_.prepare (p_, 2 * d_ + 1, numChannels, 2 * maxFilters * numChannels);
    task_->designer.prepare (sampleRate, d_, p_);

    const auto nch = (std::size_t) numChannels;
    kernels_.assign ((std::size_t) maxFilters * conv_.kernelSize(), {});
    nextKernels_.assign (kernels_.size(), {});
    task_->kernels.assign (kernels_.size(), {});
    history_.assign (nch * (std::size_t) (d_ + p_), 0.0);
    lows_.assign ((std::size_t) maxFilters * nch * (std::size_t) p_, 0.0);
    nextLows_.assign (lows_.size(), 0.0);
    delayed_.assign (nch * (std::size_t) p_, 0.0);
    out_.assign ((std::size_t) (maxFilters + 1) * nch * (std::size_t) p_, 0.0);
    rampSteps_ = std::max (1, (int) std::lround (rampMs * sampleRate / 1000.0 / p_));
    // Designed here once, whatever the mode, so the filters are never left undesigned.
    current_ = target_;
    task_->designer.designAll (current_, kernels_, maxFilters);
    reset();
    if (mode == DesignMode::background)
        task_->joinPool();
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
    rampLeft_ = 0;
    if (fading_)
        std::swap (kernels_, nextKernels_);  // the newer filters, at once: the output starts over anyway
    fading_ = started_ = false;
    if (p_ == 0)
        return;
    const bool moved = current_ != target_;
    current_ = target_;
    if (mode_ == DesignMode::synchronous)
        task_->designer.designAll (current_, kernels_, maxFilters);
    else if (moved)
        pending_ = true;  // the output is silent for the latency, long enough for a worker
}

void LinearPhaseCrossover::waitForDesign() const noexcept
{
    task_->waitUntilDone();
}

void LinearPhaseCrossover::beginBlock() noexcept
{
    const int filters = numBands_ - 1;
    const int ring = d_ + p_;
    for (int ch = 0; ch < numChannels_; ++ch)
    {
        const double* in = conv_.input (ch);
        double* hist = history_.data() + (std::size_t) (ch * ring);
        for (int i = 0; i < p_; ++i)
            hist[(historyPos_ + i) % ring] = in[i];
        // The top edge of the top band is the input delayed by d.
        double* delayed = delayed_.data() + (std::size_t) (ch * p_);
        for (int i = 0; i < p_; ++i)
            delayed[i] = hist[(historyPos_ + i - d_ + ring) % ring];
    }
    historyPos_ = (historyPos_ + p_) % ring;

    std::array<PartitionedConvolution::Job, 2 * maxFilters * 64> jobs {};
    int count = 0;
    for (int f = 0; f < filters; ++f)
        for (int ch = 0; ch < numChannels_; ++ch)
        {
            jobs[(std::size_t) count++] = { kernels_.data() + kernelIndex (f), ch, lows_.data() + bufferIndex (f, ch) };
            if (fading_)
                jobs[(std::size_t) count++] = { nextKernels_.data() + kernelIndex (f), ch, nextLows_.data() + bufferIndex (f, ch) };
        }
    conv_.begin (jobs.data(), count);
    blockFilters_ = filters;
    started_ = true;
}

void LinearPhaseCrossover::combine() noexcept
{
    if (! started_)
    {
        std::fill (out_.begin(), out_.end(), 0.0);
        return;
    }
    const int filters = blockFilters_;
    if (fading_)
        for (int f = 0; f < filters; ++f)
            for (int ch = 0; ch < numChannels_; ++ch)
            {
                double* low = lows_.data() + bufferIndex (f, ch);
                const double* next = nextLows_.data() + bufferIndex (f, ch);
                for (int i = 0; i < p_; ++i)
                {
                    const double w = (i + 1.0) / p_;
                    low[i] = (1.0 - w) * low[i] + w * next[i];
                }
            }
    for (int ch = 0; ch < numChannels_; ++ch)
    {
        const double* delayed = delayed_.data() + (std::size_t) (ch * p_);
        for (int b = 0; b <= filters; ++b)
        {
            double* out = out_.data() + (std::size_t) ((b * numChannels_ + ch) * p_);
            const double* below = b == 0 ? nullptr : lows_.data() + bufferIndex (b - 1, ch);
            const double* above = b == filters ? delayed : lows_.data() + bufferIndex (b, ch);
            for (int i = 0; i < p_; ++i)
                out[i] = above[i] - (below != nullptr ? below[i] : 0.0);
        }
    }
}

void LinearPhaseCrossover::endBlock() noexcept
{
    // The previous block: its work finished, mixed into the output.
    conv_.finish();
    combine();
    if (fading_)
    {
        std::swap (kernels_, nextKernels_);
        fading_ = false;
    }

    // Whether this block fades to new filters.
    const int filters = numBands_ - 1;
    const bool step = rampLeft_ > 0 && filters > 0;
    if (step)
    {
        --rampLeft_;
        for (std::size_t f = 0; f < current_.size(); ++f)
            current_[f] = rampLeft_ == 0 ? target_[f] : current_[f] * ratio_[f];
    }
    if (mode_ == DesignMode::synchronous)
    {
        if (step)
        {
            task_->designer.designAll (current_, nextKernels_, filters);
            fading_ = true;
        }
    }
    else
    {
        pending_ = pending_ || step;
        if (task_->done())
        {
            std::swap (nextKernels_, task_->kernels);
            task_->collect();
            fading_ = true;
        }
        if (pending_ && ! task_->busy())
        {
            task_->freqs = current_;
            task_->post();
            pending_ = false;
        }
    }
    beginBlock();
}

void LinearPhaseCrossover::split (const double* const* input, int numChannels, int numSamples, double* const* const* bands) noexcept
{
    const int nch = std::min (numChannels, numChannels_);
    for (int start = 0; start < numSamples;)
    {
        const int n = std::min (numSamples - start, p_ - pos_);
        for (int ch = 0; ch < nch; ++ch)
        {
            double* in = conv_.input (ch) + pos_;
            for (int i = 0; i < n; ++i)
                in[i] = input[ch][start + i];
            for (int b = 0; b < numBands_; ++b)
            {
                const double* out = out_.data() + (std::size_t) ((b * numChannels_ + ch) * p_ + pos_);
                for (int i = 0; i < n; ++i)
                    bands[b][ch][start + i] = out[i];
            }
        }
        start += n;
        pos_ += n;
        if (pos_ < p_)
            conv_.workUntil (pos_);  // the previous block's convolution, a slice at a time
        else
        {
            endBlock();
            pos_ = 0;
        }
    }
}
} // namespace cirrus::core
