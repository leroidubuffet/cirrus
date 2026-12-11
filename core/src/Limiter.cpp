#include "cirrus/core/Limiter.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace cirrus::core
{
int Limiter::toSamples (double ms, double sampleRate) noexcept
{
    return (int) std::floor (ms * sampleRate / 1000.0 + 0.5);  // matches limiter.lookahead_samples
}

void Limiter::Box::fill (int newLength, double value) noexcept
{
    length = std::max (1, newLength);
    std::fill (ring.begin(), ring.begin() + length, value);
    pos = 0;
    sum = value * length;
}

double Limiter::Box::push (double x) noexcept
{
    sum += x - ring[(std::size_t) pos];
    ring[(std::size_t) pos] = x;
    if (++pos == length)
    {
        // Once per pass, recompute the sum so rounding cannot accumulate.
        pos = 0;
        sum = 0.0;
        for (int i = 0; i < length; ++i)
            sum += ring[(std::size_t) i];
    }
    return sum / length;
}

void Limiter::prepare (double sampleRate, int numChannels, double maxLookaheadMs)
{
    if (! (sampleRate > 0.0))
        throw std::invalid_argument ("Limiter: sample rate must be positive");
    if (numChannels < 1 || numChannels > 64)
        throw std::invalid_argument ("Limiter: unsupported channel count");
    if (! (maxLookaheadMs >= 0.0 && maxLookaheadMs <= 50.0))
        throw std::invalid_argument ("Limiter: maximum lookahead must be 0 to 50 ms");

    sampleRate_ = sampleRate;
    numChannels_ = numChannels;
    maxLookahead_ = toSamples (maxLookaheadMs, sampleRate);

    const auto ring = (std::size_t) maxLookahead_ + 1;
    required_.assign (ring, 1.0);
    smoothed_.assign (ring, 1.0);
    dequeIndex_.assign (ring, 0);
    dequeValue_.assign (ring, 1.0);
    box1_.ring.assign (ring + 1, 1.0);
    box2_.ring.assign (ring + 1, 1.0);
    audio_.assign ((std::size_t) numChannels, std::vector<float> (ring, 0.0f));

    setSettings (settings_);
    reset();
}

void Limiter::setSettings (const LimiterSettings& s) noexcept
{
    const double maxMs = maxLookahead_ * 1000.0 / sampleRate_;
    settings_.ceilingDb = std::clamp (s.ceilingDb, -24.0, 0.0);
    settings_.lookaheadMs = maxLookahead_ == 0 ? 0.0 : std::clamp (s.lookaheadMs, 1.0, std::max (1.0, maxMs));
    settings_.releaseMs = std::clamp (s.releaseMs, 1.0, 2000.0);
    settings_.adaptive = std::clamp (s.adaptive, 0.0, 1.0);

    ceiling_ = std::pow (10.0, settings_.ceilingDb / 20.0);
    attack_ = std::exp (-1000.0 / (slowAttackMs * sampleRate_));
    slowRelease_ = std::exp (-1000.0 / (slowReleaseMs * sampleRate_));
    release_ = std::exp (-1000.0 / (settings_.releaseMs * sampleRate_));

    const int lookahead = std::min (toSamples (settings_.lookaheadMs, sampleRate_), maxLookahead_);
    if (lookahead != lookahead_ || box1_.length + box2_.length != lookahead + 2)
    {
        lookahead_ = lookahead;
        rebuildGainPath();
    }
}

void Limiter::rebuildGainPath() noexcept
{
    if (required_.empty())
        return;
    // Refill the boxes with the current gain so a lookahead change does not jump.
    const double current = std::min (slow_ * fast_, 1.0);
    const int b1 = (lookahead_ + 3) / 2;
    box1_.fill (b1, current);
    box2_.fill (lookahead_ + 2 - b1, current);

    // Rebuild the sliding minimum from the stored required gains.
    const auto ring = (long long) required_.size();
    dequeHead_ = dequeSize_ = 0;
    for (long long k = std::max (0LL, n_ - lookahead_); k < n_; ++k)
    {
        const double v = required_[(std::size_t) (k % ring)];
        while (dequeSize_ > 0 && dequeValue_[(std::size_t) ((dequeHead_ + dequeSize_ - 1) % ring)] >= v)
            --dequeSize_;
        const auto at = (std::size_t) ((dequeHead_ + dequeSize_) % ring);
        dequeIndex_[at] = k;
        dequeValue_[at] = v;
        ++dequeSize_;
    }
}

void Limiter::reset() noexcept
{
    std::fill (required_.begin(), required_.end(), 1.0);
    std::fill (smoothed_.begin(), smoothed_.end(), 1.0);
    for (auto& a : audio_)
        std::fill (a.begin(), a.end(), 0.0f);
    dequeHead_ = dequeSize_ = 0;
    n_ = 0;
    slow_ = fast_ = 1.0;
    lastReductionDb_ = 0.0;
    rebuildGainPath();
}

void Limiter::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    const int nch = std::min (numChannels, numChannels_);
    const auto ring = (long long) required_.size();  // D + 1
    const double adaptive = settings_.adaptive;
    double deepest = 1.0;

    for (int i = 0; i < numSamples; ++i)
    {
        // 1. Required gain from the linked sample peak.
        double peak = 0.0;
        bool finite = true;
        for (int ch = 0; ch < nch; ++ch)
        {
            const float v = channels[ch][i];
            finite = finite && std::isfinite (v);
            peak = std::max (peak, (double) std::abs (v));
        }
        const double r = ! finite ? 0.0 : peak <= ceiling_ ? 1.0 : ceiling_ / peak;
        const auto slot = (std::size_t) (n_ % ring);
        required_[slot] = r;

        // 2. Hold: minimum of the last L + 1 required gains (monotonic deque).
        while (dequeSize_ > 0 && dequeValue_[(std::size_t) ((dequeHead_ + dequeSize_ - 1) % ring)] >= r)
            --dequeSize_;
        {
            const auto at = (std::size_t) ((dequeHead_ + dequeSize_) % ring);
            dequeIndex_[at] = n_;
            dequeValue_[at] = r;
            ++dequeSize_;
        }
        while (dequeIndex_[(std::size_t) dequeHead_] < n_ - lookahead_)
        {
            dequeHead_ = (int) ((dequeHead_ + 1) % ring);
            --dequeSize_;
        }
        const double h = dequeValue_[(std::size_t) dequeHead_];

        // 3 and 4. Slow and fast stages.
        const double target = 1.0 - adaptive * (1.0 - h);
        slow_ = target + (slow_ - target) * (target < slow_ ? attack_ : slowRelease_);
        const double f = std::min (1.0, h / slow_);
        fast_ = f < fast_ ? f : f + (fast_ - f) * release_;

        // 5. Box smoothing, then the gain delay that keeps latency at D.
        smoothed_[slot] = box2_.push (box1_.push (slow_ * fast_));
        const auto delayedSlot = (std::size_t) ((n_ + ring - maxLookahead_) % ring);  // n - D
        const auto gainSlot = (std::size_t) ((n_ + ring - (maxLookahead_ - lookahead_)) % ring);
        // 6. Guarantee: never above the requirement of the sample it is applied to.
        const double g = std::min (smoothed_[gainSlot], required_[delayedSlot]);
        deepest = std::min (deepest, g);

        for (int ch = 0; ch < nch; ++ch)
        {
            auto& a = audio_[(std::size_t) ch];
            a[slot] = channels[ch][i];
            const float delayed = a[delayedSlot];
            channels[ch][i] = std::isfinite (delayed) ? (float) (delayed * g) : 0.0f;
        }
        ++n_;
    }
    lastReductionDb_ = deepest > 0.0 ? 20.0 * std::log10 (deepest) : -200.0;
}
} // namespace cirrus::core
