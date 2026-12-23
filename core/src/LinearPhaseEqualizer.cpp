#include "cirrus/core/LinearPhaseEqualizer.h"

#include "cirrus/core/Equalizer.h"
#include "cirrus/core/LinearPhaseCrossover.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace cirrus::core
{
/** Bands to partition spectra: everything design needs, apart from the audio state. */
struct LinearPhaseEqualizer::Designer
{
    void prepare (double sampleRate, int d, int p, int entries)
    {
        sampleRate_ = sampleRate;
        d_ = d;
        m_ = 4 * d;
        entries_ = entries;
        const int bins = 2 * d + 1, taps = 2 * d + 1;
        fft_.prepare (m_);
        transform_.prepare (p, taps);
        phi_.resize ((std::size_t) bins);
        for (int b = 0; b < bins; ++b)
        {
            const double s = std::sin (std::numbers::pi * b / (bins - 1) / 2.0);
            phi_[(std::size_t) b] = s * s;
        }
        h_.assign ((std::size_t) bins, 0.0);
        a_.assign (4 * (std::size_t) bins, 0.0);
        z_.assign ((std::size_t) m_, {});
        taps_.assign ((std::size_t) taps, 0.0);
        taps2_.assign ((std::size_t) taps, 0.0);
    }

    std::size_t kernelSize() const noexcept { return transform_.kernelSize(); }

    void design (const Bands& bands, Set& set) noexcept CIRRUS_NONBLOCKING;

    double sampleRate_ = 48000.0;
    int d_ = 0, m_ = 0, entries_ = 1;
    Fft fft_;
    KernelTransform transform_;
    std::vector<double> phi_, h_;          // 2d + 1 bins; phi = sin^2(w / 2)
    std::vector<double> a_;                // [4][2d + 1]: the product
    std::array<bool, 4> touched_ {};
    std::vector<Complex> z_;               // m
    std::vector<double> taps_, taps2_;     // 2d + 1
};

struct LinearPhaseEqualizer::Task final : BackgroundTask
{
    ~Task() override { leavePool(); }
    void run() noexcept override { designer.design (bands, set); }

    Designer designer;
    Bands bands {};  // the job: written by the audio thread before post()
    Set set;         // the result
};

void LinearPhaseEqualizer::Designer::design (const Bands& bands, Set& set) noexcept
{
    // eq.linear_response and eq.linear_kernels, step for step.
    const int bins = 2 * d_ + 1;
    const auto n = (std::size_t) bins;
    const int size = entries_ == 4 ? 2 : 1;
    touched_ = {};
    double* a[4] = { a_.data(), a_.data() + n, a_.data() + 2 * n, a_.data() + 3 * n };
    // An untouched entry holds exactly 1 on the diagonal and 0 off it.
    const auto touch = [&] (int e)
    {
        if (! touched_[(std::size_t) e])
        {
            std::fill (a[e], a[e] + n, e == 0 || e == 3 ? 1.0 : 0.0);
            touched_[(std::size_t) e] = true;
        }
    };

    for (const auto& band : bands)
    {
        if (! band.active)
            continue;
        const auto s = Equalizer::design (band.kind, band.freq, band.gain, band.q, sampleRate_);
        // eq.magnitude: the phi = sin^2(w / 2) form, which keeps a zero at DC exact.
        const double n0 = (s.b0 + s.b1 + s.b2) * (s.b0 + s.b1 + s.b2), n1 = (s.b0 - s.b1 + s.b2) * (s.b0 - s.b1 + s.b2);
        const double d0 = (1.0 + s.a1 + s.a2) * (1.0 + s.a1 + s.a2), d1 = (1.0 - s.a1 + s.a2) * (1.0 - s.a1 + s.a2);
        for (std::size_t b = 0; b < n; ++b)
        {
            const double phi = phi_[b], both = phi * (1.0 - phi);
            const double num = n0 * (1.0 - phi) + n1 * phi - 16.0 * s.b0 * s.b2 * both;
            const double den = d0 * (1.0 - phi) + d1 * phi - 16.0 * s.a2 * both;
            h_[b] = std::sqrt (std::max (num / den, 0.0));  // rounding can take a zero just below 0
        }
        const auto place = band.placement;
        if (size == 1)
        {
            if (place == EqPlacement::stereo || place == EqPlacement::left || place == EqPlacement::mid)
            {
                touch (0);
                for (std::size_t b = 0; b < n; ++b)
                    a[0][b] = h_[b] * a[0][b];
            }
            continue;
        }
        if (place == EqPlacement::stereo || place == EqPlacement::left || place == EqPlacement::right)
        {
            // Rows scaled: row 0 for stereo and left, row 1 for stereo and right; an untouched
            // off-diagonal 0 stays 0.
            for (int i = 0; i < 2; ++i)
            {
                if ((i == 0 && place == EqPlacement::right) || (i == 1 && place == EqPlacement::left))
                    continue;
                for (int j = 0; j < 2; ++j)
                {
                    const int e = i * 2 + j;
                    if (! touched_[(std::size_t) e] && i != j)
                        continue;
                    touch (e);
                    for (std::size_t b = 0; b < n; ++b)
                        a[e][b] = h_[b] * a[e][b];
                }
            }
            continue;
        }
        for (int e = 0; e < 4; ++e)
            touch (e);
        const bool mid = place == EqPlacement::mid;
        for (std::size_t b = 0; b < n; ++b)
        {
            const double h = h_[b];
            const double p = mid ? (h + 1.0) / 2.0 : (1.0 + h) / 2.0;
            const double q = mid ? (h - 1.0) / 2.0 : (1.0 - h) / 2.0;
            const double e00 = a[0][b], e01 = a[1][b], e10 = a[2][b], e11 = a[3][b];
            a[0][b] = p * e00 + q * e10;
            a[1][b] = p * e01 + q * e11;
            a[2][b] = q * e00 + p * e10;
            a[3][b] = q * e01 + p * e11;
        }
    }

    // Two real, even spectra per inverse FFT: z = A + i B gives a + i b.
    int pending = -1;
    const auto taps = 2 * d_ + 1;
    const auto flush = [&] (int e1, int e2)
    {
        for (int b = 0; b < bins; ++b)
            z_[(std::size_t) b] = { a[e1][b], e2 >= 0 ? a[e2][b] : 0.0 };
        for (int b = 1; b < bins - 1; ++b)
            z_[(std::size_t) (m_ - b)] = z_[(std::size_t) b];
        fft_.inverse (z_.data());
        const double scale = 1.0 / m_;
        for (int t = 0; t < taps; ++t)
        {
            const auto& v = z_[(std::size_t) ((t - d_ + m_) % m_)];
            taps_[(std::size_t) t] = v.real() * scale;
            taps2_[(std::size_t) t] = v.imag() * scale;
        }
        transform_.transform (taps_.data(), taps, set.spectra.data() + (std::size_t) e1 * kernelSize());
        if (e2 >= 0)
            transform_.transform (taps2_.data(), taps, set.spectra.data() + (std::size_t) e2 * kernelSize());
    };
    for (int e = 0; e < entries_; ++e)
    {
        const bool diagonal = e == 0 || e == 3;
        if (! touched_[(std::size_t) e])
        {
            set.entry[(std::size_t) e] = diagonal ? Entry::identity : Entry::zero;
            continue;
        }
        set.entry[(std::size_t) e] = Entry::fir;
        if (pending < 0)
            pending = e;
        else
        {
            flush (pending, e);
            pending = -1;
        }
    }
    if (pending >= 0)
        flush (pending, -1);
}

LinearPhaseEqualizer::LinearPhaseEqualizer() : task_ (std::make_unique<Task>()) {}
LinearPhaseEqualizer::~LinearPhaseEqualizer() = default;
LinearPhaseEqualizer::LinearPhaseEqualizer (LinearPhaseEqualizer&&) noexcept = default;
LinearPhaseEqualizer& LinearPhaseEqualizer::operator= (LinearPhaseEqualizer&&) noexcept = default;

void LinearPhaseEqualizer::prepare (double sampleRate, int numChannels, DesignMode mode)
{
    task_->leavePool();  // no worker may touch what is reallocated below
    mode_ = mode;
    numChannels_ = numChannels;
    entries_ = numChannels > 1 ? 4 : 1;
    std::tie (d_, p_) = LinearPhaseCrossover::layout (sampleRate);
    const int taps = 2 * d_ + 1;
    // Per entry, the old filters' job and, while fading, the new ones'.
    conv_.prepare (p_, taps, numChannels, 2 * entries_);
    task_->designer.prepare (sampleRate, d_, p_, entries_);

    for (auto* set : { &current_, &next_, &task_->set })
    {
        set->spectra.assign ((std::size_t) entries_ * conv_.kernelSize(), {});
        set->entry = { Entry::identity, Entry::zero, Entry::zero, Entry::identity };
    }
    history_.assign ((std::size_t) numChannels * (std::size_t) (d_ + p_), 0.0);
    parts_.assign ((std::size_t) entries_ * 2 * (std::size_t) p_, 0.0);
    out_.assign ((std::size_t) numChannels * (std::size_t) p_, 0.0);
    if (mode == DesignMode::background)
        task_->joinPool();
}

void LinearPhaseEqualizer::reset (const Bands& bands) noexcept
{
    conv_.reset();
    std::fill (history_.begin(), history_.end(), 0.0);
    std::fill (out_.begin(), out_.end(), 0.0);
    historyPos_ = 0;
    if (fading_)
        std::swap (current_, next_);  // the newer filters, at once: the output starts over anyway
    fading_ = started_ = false;
    if (p_ == 0)
        return;
    if (mode_ == DesignMode::synchronous)
        task_->designer.design (bands, current_);
    else
    {
        wanted_ = bands;
        pending_ = true;
    }
}

void LinearPhaseEqualizer::waitForDesign() const noexcept
{
    task_->waitUntilDone();
}

void LinearPhaseEqualizer::fill (const Set& set, int e, int j, double* out, PartitionedConvolution::Job* jobs, int& count) noexcept
{
    switch (set.entry[(std::size_t) e])
    {
        case Entry::zero:
            std::fill (out, out + p_, 0.0);
            break;
        case Entry::identity:
        {
            // The input delayed by d, the FIRs' centre.
            const int ring = d_ + p_;
            const double* hist = history_.data() + (std::size_t) j * (std::size_t) ring;
            for (int i = 0; i < p_; ++i)
                out[i] = hist[(historyPos_ + i - d_ + ring) % ring];
            break;
        }
        case Entry::fir:
            jobs[count++] = { set.spectra.data() + (std::size_t) e * conv_.kernelSize(), j, out };
            break;
    }
}

void LinearPhaseEqualizer::beginBlock() noexcept
{
    const int ring = d_ + p_;
    for (int ch = 0; ch < numChannels_; ++ch)
    {
        const double* in = conv_.input (ch);
        double* hist = history_.data() + (std::size_t) ch * (std::size_t) ring;
        for (int i = 0; i < p_; ++i)
            hist[(historyPos_ + i) % ring] = in[i];
    }

    std::array<PartitionedConvolution::Job, 8> jobs {};
    int count = 0;
    const int size = entries_ == 4 ? 2 : 1;
    for (int e = 0; e < entries_; ++e)
    {
        const int j = e % size;
        const auto old = current_.entry[(std::size_t) e];
        // A copied or skipped entry that stays so is not crossfaded, which keeps it exact.
        fade_[(std::size_t) e] = fading_ && ! (old != Entry::fir && next_.entry[(std::size_t) e] == old);
        skip_[(std::size_t) e] = ! fade_[(std::size_t) e] && old == Entry::zero;
        if (skip_[(std::size_t) e])
            continue;
        double* part = parts_.data() + (std::size_t) (2 * e) * (std::size_t) p_;
        fill (current_, e, j, part, jobs.data(), count);
        if (fade_[(std::size_t) e])
            fill (next_, e, j, part + p_, jobs.data(), count);
    }
    conv_.begin (jobs.data(), count);
    historyPos_ = (historyPos_ + p_) % ring;
    started_ = true;
}

void LinearPhaseEqualizer::combine() noexcept
{
    const int size = entries_ == 4 ? 2 : 1;
    for (int i = 0; i < size; ++i)
    {
        double* out = out_.data() + (std::size_t) i * (std::size_t) p_;
        std::fill (out, out + p_, 0.0);
        if (! started_)
            continue;
        for (int j = 0; j < size; ++j)
        {
            const int e = i * size + j;
            if (skip_[(std::size_t) e])
                continue;
            double* part = parts_.data() + (std::size_t) (2 * e) * (std::size_t) p_;
            if (fade_[(std::size_t) e])
            {
                const double* next = part + p_;
                for (int k = 0; k < p_; ++k)
                {
                    const double w = (k + 1.0) / p_;
                    part[k] = (1.0 - w) * part[k] + w * next[k];
                }
            }
            for (int k = 0; k < p_; ++k)
                out[k] += part[k];
        }
    }
}

void LinearPhaseEqualizer::endBlock (const Bands& bands, bool changed) noexcept
{
    // The previous block: its work finished, mixed into the output.
    conv_.finish();
    combine();
    if (fading_)
    {
        std::swap (current_, next_);
        fading_ = false;
    }

    // Whether this block fades to new filters.
    if (mode_ == DesignMode::synchronous)
    {
        if (changed)
        {
            task_->designer.design (bands, next_);
            fading_ = true;
        }
    }
    else
    {
        if (changed)
        {
            wanted_ = bands;
            pending_ = true;
        }
        if (task_->done())
        {
            std::swap (next_, task_->set);
            task_->collect();
            fading_ = true;
        }
        if (pending_ && ! task_->busy())
        {
            task_->bands = wanted_;
            task_->post();
            pending_ = false;
        }
    }
    beginBlock();
}
} // namespace cirrus::core
