#include "cirrus/core/OversampledBlock.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace cirrus::core
{
namespace
{
    /** dot[i] = sum over j of taps[j] * x[i - j], for i in [0, n). Eight outputs at a time, each
        summed in the same order as a one-output loop, so results are bit-identical to it; the
        eight sums are independent, so the multiply-adds overlap and vectorize (issue #30). */
    inline void firDots (const double* taps, int numTaps, const double* x, int n, double* dot) noexcept
    {
        constexpr int G = 8;
        int i = 0;
        for (; i + G <= n; i += G)
        {
            double a[G] {};
            const double* p = x + i;
            for (int j = 0; j < numTaps; ++j, --p)
            {
                const double t = taps[j];
                for (int s = 0; s < G; ++s)
                    a[s] += t * p[s];
            }
            for (int s = 0; s < G; ++s)
                dot[i + s] = a[s];
        }
        for (; i < n; ++i)
        {
            double acc = 0.0;
            for (int j = 0; j < numTaps; ++j)
                acc += taps[j] * x[i - j];
            dot[i] = acc;
        }
    }

    // Must match reference/cirrus_ref/oversampling.py.
    constexpr double passband = 0.45;  // of the base rate
    constexpr double stopband = 0.55;  // of the base rate, stage 1
    constexpr double firDesignAttenuationDb = 122.0;
    constexpr double iirAttenuationDb = 120.0;

    double stageTransition (int stage)  // stage counts from 1
    {
        if (stage == 1)
            return (stopband - passband) / 4.0;
        return 0.25 - passband / double (1 << stage);
    }

    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        const double q = x * x / 4.0;
        for (int k = 1; k < 500; ++k)
        {
            term *= q / (double (k) * double (k));
            sum += term;
            if (term < sum * 1e-17)
                break;
        }
        return sum;
    }

    /** Kaiser-windowed halfband with unity DC gain and 4k + 3 taps. */
    std::vector<double> firHalfband (double transition)
    {
        const double a = firDesignAttenuationDb;
        const double dw = 2.0 * std::numbers::pi * 2.0 * transition;
        int n = (int) std::ceil ((a - 8.0) / (2.285 * dw)) + 1;
        while (n % 4 != 3)
            ++n;
        const double beta = 0.1102 * (a - 8.7);
        const double half = (n - 1) / 2.0;
        std::vector<double> h ((std::size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double k = i - half;
            const double x = k / 2.0;
            const double sinc = x == 0.0 ? 1.0 : std::sin (std::numbers::pi * x) / (std::numbers::pi * x);
            const double r = k / half;
            h[(std::size_t) i] = 0.5 * sinc * besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (beta);
        }
        return h;
    }

    /** Polyphase allpass halfband coefficients (Valenzuela and Constantinides). */
    std::vector<double> iirHalfband (double transition)
    {
        double k = std::tan ((1.0 - 2.0 * transition) * std::numbers::pi / 4.0);
        k *= k;
        const double kk = std::pow (1.0 - k * k, 0.25);
        const double e = 0.5 * (1.0 - kk) / (1.0 + kk);
        const double e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));

        double a = std::pow (10.0, -iirAttenuationDb / 10.0);
        a = a / (1.0 - a);
        int order = (int) std::ceil (std::log (a * a / 16.0) / std::log (q));
        if (order % 2 == 0)
            ++order;
        order = std::max (order, 3);

        std::vector<double> coefs;
        for (int index = 0; index < (order - 1) / 2; ++index)
        {
            const int c = index + 1;
            double num = 0.0, sign = 1.0;
            for (int j = 0;; ++j, sign = -sign)
            {
                const double term = std::pow (q, j * (j + 1)) * std::sin ((2 * j + 1) * c * std::numbers::pi / order) * sign;
                num += term;
                if (std::abs (term) < 1e-100)
                    break;
            }
            double den = 0.0;
            sign = -1.0;
            for (int j = 1;; ++j, sign = -sign)
            {
                const double term = std::pow (q, j * j) * std::cos (2 * j * c * std::numbers::pi / order) * sign;
                den += term;
                if (std::abs (term) < 1e-100)
                    break;
            }
            const double ww = num * std::pow (q, 0.25) / (den + 0.5);
            const double w2 = ww * ww;
            const double x = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
            coefs.push_back ((1.0 - x) / (1.0 + x));
        }
        return coefs;
    }

    /** Cascade of first-order allpass sections (c + z^-1) / (1 + c z^-1); state holds x1, y1 per section. */
    inline double allpassChain (const std::vector<double>& coefs, double* state, double x) noexcept CIRRUS_NONBLOCKING
    {
        for (std::size_t i = 0; i < coefs.size(); ++i)
        {
            double& x1 = state[2 * i];
            double& y1 = state[2 * i + 1];
            const double y = coefs[i] * (x - y1) + x1;
            x1 = x;
            y1 = y;
            x = y;
        }
        return x;
    }
} // namespace

std::vector<double> halfbandKernel (double transition)
{
    return firHalfband (transition);
}

int oversamplingFactor (double sampleRate) noexcept
{
    if (sampleRate < 88200.0)
        return 4;
    if (sampleRate < 176400.0)
        return 2;
    return 1;
}

void OversampledBlock::prepare (double sampleRate, int maxBlockSize, int numChannels, OversamplingMode mode,
                                int innerLatency)
{
    if (! (sampleRate > 0.0))
        throw std::invalid_argument ("OversampledBlock: sample rate must be positive");
    if (maxBlockSize < 1)
        throw std::invalid_argument ("OversampledBlock: block size must be at least 1");
    if (numChannels < 1 || numChannels > maxChannels)
        throw std::invalid_argument ("OversampledBlock: unsupported channel count");
    if (innerLatency < 0)
        throw std::invalid_argument ("OversampledBlock: inner latency cannot be negative");

    sampleRate_ = sampleRate;
    maxBlockSize_ = maxBlockSize;
    numChannels_ = numChannels;
    mode_ = mode;
    factor_ = oversamplingFactor (sampleRate);
    stages_ = factor_ == 4 ? 2 : factor_ == 2 ? 1 : 0;

    fir_.assign ((std::size_t) stages_, {});
    iirA_.assign ((std::size_t) stages_, {});
    iirB_.assign ((std::size_t) stages_, {});
    int delay = 0;  // top-rate samples
    int longestHistory = 0;
    for (int s = 0; s < stages_; ++s)
    {
        const auto h = firHalfband (stageTransition (s + 1));
        auto& f = fir_[(std::size_t) s];
        f.halfDelay = ((int) h.size() - 3) / 4;
        for (std::size_t i = 0; i < h.size(); i += 2)
            f.evenTaps.push_back (h[i]);
        delay += ((int) h.size() - 1) * (1 << (stages_ - s - 1));
        longestHistory = std::max (longestHistory, (int) f.evenTaps.size());

        const auto c = iirHalfband (stageTransition (s + 1));
        for (std::size_t i = 0; i < c.size(); ++i)
            (i % 2 == 0 ? iirA_ : iirB_)[(std::size_t) s].push_back (c[i]);
    }

    delay += innerLatency;
    if (mode == OversamplingMode::linearPhase)
    {
        padLength_ = (factor_ - delay % factor_) % factor_;
        latency_ = (delay + padLength_) / factor_;
    }
    else
    {
        padLength_ = 0;
        latency_ = factor_ == 1 ? innerLatency : 0;
    }

    const auto osLength = (std::size_t) (maxBlockSize * factor_);
    channels_.assign ((std::size_t) numChannels, {});
    for (auto& c : channels_)
    {
        c.upHistory.resize ((std::size_t) stages_);
        c.downEvenHistory.resize ((std::size_t) stages_);
        c.downOddHistory.resize ((std::size_t) stages_);
        c.upA.resize ((std::size_t) stages_);
        c.upB.resize ((std::size_t) stages_);
        c.downA.resize ((std::size_t) stages_);
        c.downB.resize ((std::size_t) stages_);
        c.downOddDelay.assign ((std::size_t) stages_, 0.0);
        for (int s = 0; s < stages_; ++s)
        {
            const auto& f = fir_[(std::size_t) s];
            c.upHistory[(std::size_t) s].assign (f.evenTaps.size() - 1, 0.0);
            c.downEvenHistory[(std::size_t) s].assign (f.evenTaps.size() - 1, 0.0);
            c.downOddHistory[(std::size_t) s].assign ((std::size_t) f.halfDelay + 1, 0.0);
            c.upA[(std::size_t) s].assign (2 * iirA_[(std::size_t) s].size(), 0.0);
            c.upB[(std::size_t) s].assign (2 * iirB_[(std::size_t) s].size(), 0.0);
            c.downA[(std::size_t) s].assign (2 * iirA_[(std::size_t) s].size(), 0.0);
            c.downB[(std::size_t) s].assign (2 * iirB_[(std::size_t) s].size(), 0.0);
        }
        c.pad.assign ((std::size_t) std::max (padLength_, 1), 0.0f);
        c.padPos = 0;
    }

    osBuffers_.assign ((std::size_t) numChannels, std::vector<float> (osLength, 0.0f));
    osPointers_.clear();
    for (auto& b : osBuffers_)
        osPointers_.push_back (b.data());
    workA_.assign (osLength, 0.0);
    workB_.assign (osLength, 0.0);
    scratch_.assign (2 * ((std::size_t) longestHistory + osLength), 0.0);
    dots_.assign ((std::size_t) osLength, 0.0);
}

void OversampledBlock::reset() noexcept
{
    for (auto& c : channels_)
    {
        for (auto* group : { &c.upHistory, &c.downEvenHistory, &c.downOddHistory, &c.upA, &c.upB, &c.downA, &c.downB })
            for (auto& v : *group)
                std::fill (v.begin(), v.end(), 0.0);
        std::fill (c.downOddDelay.begin(), c.downOddDelay.end(), 0.0);
        std::fill (c.pad.begin(), c.pad.end(), 0.0f);
        c.padPos = 0;
    }
}

void OversampledBlock::upStage (int s, ChannelState& c, const double* in, int n, double* out) noexcept
{
    const auto si = (std::size_t) s;
    if (mode_ == OversamplingMode::lowLatency)
    {
        for (int i = 0; i < n; ++i)
        {
            out[2 * i] = allpassChain (iirA_[si], c.upA[si].data(), in[i]);
            out[2 * i + 1] = allpassChain (iirB_[si], c.upB[si].data(), in[i]);
        }
        return;
    }

    // Zero-stuffed input filtered by 2h: even outputs use the even taps, odd outputs are
    // the input delayed by k (the centre tap, 0.5, times 2).
    const auto& f = fir_[si];
    auto& hist = c.upHistory[si];
    const int h = (int) hist.size();  // 2k + 1
    double* w = scratch_.data();
    std::copy (hist.begin(), hist.end(), w);
    std::copy (in, in + n, w + h);
    double* dot = dots_.data();
    firDots (f.evenTaps.data(), (int) f.evenTaps.size(), w + h, n, dot);
    for (int i = 0; i < n; ++i)
    {
        out[2 * i] = 2.0 * dot[i];
        out[2 * i + 1] = w[h + i - f.halfDelay];
    }
    std::copy (w + n, w + n + h, hist.begin());
}

void OversampledBlock::downStage (int s, ChannelState& c, const double* in, int n, double* out) noexcept
{
    const auto si = (std::size_t) s;
    if (mode_ == OversamplingMode::lowLatency)
    {
        double& bPrev = c.downOddDelay[si];
        for (int i = 0; i < n; ++i)
        {
            const double a = allpassChain (iirA_[si], c.downA[si].data(), in[2 * i]);
            const double b = allpassChain (iirB_[si], c.downB[si].data(), in[2 * i + 1]);
            out[i] = 0.5 * (a + bPrev);
            bPrev = b;
        }
        return;
    }

    // Filter with h and keep even samples: even taps on the even stream, plus the centre
    // tap (0.5) on the odd stream k + 1 samples back.
    const auto& f = fir_[si];
    auto& histE = c.downEvenHistory[si];
    auto& histO = c.downOddHistory[si];
    const int he = (int) histE.size(), ho = (int) histO.size();
    double* we = scratch_.data();
    double* wo = scratch_.data() + scratch_.size() / 2;
    std::copy (histE.begin(), histE.end(), we);
    std::copy (histO.begin(), histO.end(), wo);
    for (int i = 0; i < n; ++i)
    {
        we[he + i] = in[2 * i];
        wo[ho + i] = in[2 * i + 1];
    }
    double* dot = dots_.data();
    firDots (f.evenTaps.data(), (int) f.evenTaps.size(), we + he, n, dot);
    for (int i = 0; i < n; ++i)
        out[i] = dot[i] + 0.5 * wo[i];  // wo[i] is odd sample i - k - 1
    std::copy (we + n, we + n + he, histE.begin());
    std::copy (wo + n, wo + n + ho, histO.begin());
}

int OversampledBlock::upsample (const float* const* input, int numSamples) noexcept
{
    const int n = std::min (numSamples, maxBlockSize_);
    for (int ch = 0; ch < numChannels_; ++ch)
    {
        auto& c = channels_[(std::size_t) ch];
        float* os = osBuffers_[(std::size_t) ch].data();
        if (stages_ == 0)
        {
            std::copy (input[ch], input[ch] + n, os);
            continue;
        }
        double* cur = workA_.data();
        double* next = workB_.data();
        for (int i = 0; i < n; ++i)
            cur[i] = input[ch][i];
        int len = n;
        for (int s = 0; s < stages_; ++s)
        {
            upStage (s, c, cur, len, next);
            std::swap (cur, next);
            len *= 2;
        }
        for (int i = 0; i < len; ++i)
            os[i] = (float) cur[i];
    }
    return n * factor_;
}

void OversampledBlock::downsample (float* const* output, int numSamples) noexcept
{
    const int n = std::min (numSamples, maxBlockSize_);
    for (int ch = 0; ch < numChannels_; ++ch)
    {
        auto& c = channels_[(std::size_t) ch];
        const float* os = osBuffers_[(std::size_t) ch].data();
        if (stages_ == 0)
        {
            std::copy (os, os + n, output[ch]);
            continue;
        }
        double* cur = workA_.data();
        double* next = workB_.data();
        int len = n * factor_;
        for (int i = 0; i < len; ++i)
        {
            float v = os[i];
            if (padLength_ > 0)
            {
                const float delayed = c.pad[(std::size_t) c.padPos];
                c.pad[(std::size_t) c.padPos] = v;
                c.padPos = (c.padPos + 1) % padLength_;
                v = delayed;
            }
            cur[i] = v;
        }
        for (int s = stages_ - 1; s >= 0; --s)
        {
            len /= 2;
            downStage (s, c, cur, len, next);
            std::swap (cur, next);
        }
        for (int i = 0; i < n; ++i)
            output[ch][i] = (float) cur[i];
    }
}
} // namespace cirrus::core
