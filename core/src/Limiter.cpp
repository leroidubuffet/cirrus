#include "cirrus/core/Limiter.h"

#include "cirrus/core/LoudnessMeter.h"
#include "cirrus/core/OversampledBlock.h"

#include <algorithm>
#include <cmath>
#include <limits>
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

void Limiter::prepare (double sampleRate, int numChannels, double maxLookaheadMs, PeakDetection detection, int blockFactor)
{
    if (! (sampleRate > 0.0))
        throw std::invalid_argument ("Limiter: sample rate must be positive");
    if (numChannels < 1 || numChannels > 64)
        throw std::invalid_argument ("Limiter: unsupported channel count");
    if (! (maxLookaheadMs >= 0.0 && maxLookaheadMs <= 50.0))
        throw std::invalid_argument ("Limiter: maximum lookahead must be 0 to 50 ms");
    if (blockFactor != 1 && blockFactor != 2 && blockFactor != 4)
        throw std::invalid_argument ("Limiter: block factor must be 1, 2 or 4");

    sampleRate_ = sampleRate;
    numChannels_ = numChannels;
    maxLookahead_ = toSamples (maxLookaheadMs, sampleRate);
    detection_ = detection;

    // Detector tables (reference/cirrus_ref/true_peak.py). A kernel g of length 2c + 1 with
    // g[c] = 1; the point at a + j/F is the sum over d of g[F d + j + c] x[a - d].
    phaseTaps_.clear();
    factor_ = 1;
    detectorDelay_ = 0;
    span_ = 1;
    centreTap_ = 0;
    if (detection != PeakDetection::samplePeak)
    {
        std::vector<double> g;
        if (detection == PeakDetection::truePeakInBlock)
        {
            factor_ = 2;
            g = halfbandKernel (0.25 - 0.1375 / blockFactor);
            for (auto& v : g)
                v *= 2.0;
        }
        else
        {
            factor_ = 8;
            g = truePeakKernel (8);
        }
        const int c = ((int) g.size() - 1) / 2;
        detectorDelay_ = (factor_ - 1 + c) / factor_;
        const int dHi = (c - 1) / factor_;
        span_ = detectorDelay_ + dHi + 1;
        centreTap_ = dHi;  // position of x[a] in the window, oldest first
        // Tap-major, so all phases advance together: each phase still sums its taps oldest
        // first, so the points are bit-identical to a phase-by-phase sum, but the phases are
        // independent and vectorize. Unused phases are zero.
        stride_ = factor_ == 2 ? 1 : 8;
        phaseTaps_.assign ((std::size_t) (span_ * stride_), 0.0);
        for (int j = 1; j < factor_; ++j)
            for (int i = 0; i < span_; ++i)
            {
                const int d = dHi - i;
                const int k = factor_ * d + j + c;
                if (k >= 0 && k < (int) g.size())
                    phaseTaps_[(std::size_t) (i * stride_ + (j - 1))] = g[(std::size_t) k];
            }
    }

    const auto ring = (std::size_t) maxLookahead_ + 1;
    required_.assign (ring, 1.0);
    smoothed_.assign (ring, 1.0);
    dequeIndex_.assign (ring, 0);
    dequeValue_.assign (ring, 1.0);
    box1_.ring.assign (ring + 1, 1.0);
    box2_.ring.assign (ring + 1, 1.0);
    tails_.assign ((std::size_t) numChannels, std::vector<double> ((std::size_t) (span_ - 1), 0.0));
    line_.assign ((std::size_t) (span_ - 1 + chunk), 0.0);
    segment_.assign ((std::size_t) chunk, 0.0);
    centre_.assign ((std::size_t) chunk, 0.0);
    finite_.assign ((std::size_t) chunk, 1);
    audio_.assign ((std::size_t) numChannels, std::vector<float> (ring + (std::size_t) detectorDelay_, 0.0f));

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
    for (long long k = std::max (0LL, core_ - lookahead_); k < core_; ++k)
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
    for (auto& t : tails_)
        std::fill (t.begin(), t.end(), 0.0);
    segmentPrevious_ = 0.0;
    lastNonFinite_ = -1000000000LL;
    dequeHead_ = dequeSize_ = 0;
    core_ = n_ = 0;
    corePos_ = audioPos_ = 0;
    slow_ = fast_ = 1.0;
    lastReductionDb_ = 0.0;
    rebuildGainPath();
}

double Limiter::gainFor (double peak) noexcept
{
    const int ring = (int) required_.size();  // D + 1
    const auto wrap = [ring] (int i) noexcept { return i >= ring ? i - ring : i; };  // for 0 <= i < 2 ring

    // 1. Required gain.
    const double r = ! std::isfinite (peak) ? 0.0 : peak <= ceiling_ ? 1.0 : ceiling_ / peak;
    const int slot = corePos_;
    required_[(std::size_t) slot] = r;

    // 2. Hold: minimum of the last L + 1 required gains (monotonic deque). Entries leave the
    // window before the new one enters, so the deque never holds more than L + 1 <= D + 1.
    while (dequeSize_ > 0 && dequeIndex_[(std::size_t) dequeHead_] < core_ - lookahead_)
    {
        dequeHead_ = wrap (dequeHead_ + 1);
        --dequeSize_;
    }
    while (dequeSize_ > 0 && dequeValue_[(std::size_t) wrap (dequeHead_ + dequeSize_ - 1)] >= r)
        --dequeSize_;
    {
        const auto at = (std::size_t) wrap (dequeHead_ + dequeSize_);
        dequeIndex_[at] = core_;
        dequeValue_[at] = r;
        ++dequeSize_;
    }
    const double h = dequeValue_[(std::size_t) dequeHead_];

    // 3 and 4. Slow and fast stages.
    const double target = 1.0 - settings_.adaptive * (1.0 - h);
    slow_ = target + (slow_ - target) * (target < slow_ ? attack_ : slowRelease_);
    const double f = std::min (1.0, h / slow_);
    fast_ = f < fast_ ? f : f + (fast_ - f) * release_;

    // 5. Box smoothing, then the gain delay that keeps latency at D.
    smoothed_[(std::size_t) slot] = box2_.push (box1_.push (slow_ * fast_));
    const auto delayedSlot = (std::size_t) wrap (slot + 1);  // core - D, as ring = D + 1
    const auto gainSlot = (std::size_t) wrap (slot + ring - (maxLookahead_ - lookahead_));
    ++core_;
    corePos_ = wrap (slot + 1);
    // 6. Guarantee: never above the requirement of the sample it is applied to.
    return std::min (smoothed_[gainSlot], required_[delayedSlot]);
}

namespace
{
    /** peak[i] = max (peak[i], the largest |point| among `phases` phases), where phase p's point
        for sample i is the sum over k = 0, 1, ... of taps[k * P + p] * line[i + k]. G samples at
        a time, every point summed in that order. */
    template <int P, int G>
    void detectorPeaks (const double* taps, int span, int phases, const double* line, int n, double* peak) noexcept
    {
        int i = 0;
        for (; i + G <= n; i += G)
        {
            double a[P][G] {};
            const double* t = taps;
            for (int k = 0; k < span; ++k, t += P)
                for (int p = 0; p < P; ++p)
                {
                    const double c = t[p];
                    for (int s = 0; s < G; ++s)
                        a[p][s] += c * line[i + s + k];
                }
            for (int s = 0; s < G; ++s)
                for (int p = 0; p < phases; ++p)
                    peak[i + s] = std::max (peak[i + s], std::abs (a[p][s]));
        }
        for (; i < n; ++i)
        {
            double a[P] {};
            const double* t = taps;
            for (int k = 0; k < span; ++k, t += P)
                for (int p = 0; p < P; ++p)
                    a[p] += t[p] * line[i + k];
            for (int p = 0; p < phases; ++p)
                peak[i] = std::max (peak[i], std::abs (a[p]));
        }
    }
} // namespace

void Limiter::detect (const float* const* channels, int nch, int n) noexcept
{
    // Each sample's window, oldest first, is line[i .. i + span): the tail, then the chunk.
    std::fill (segment_.begin(), segment_.begin() + n, 0.0);
    std::fill (centre_.begin(), centre_.begin() + n, 0.0);
    std::fill (finite_.begin(), finite_.begin() + n, (unsigned char) 1);
    const int phases = factor_ - 1;
    double* line = line_.data();
    for (int ch = 0; ch < nch; ++ch)
    {
        auto& tail = tails_[(std::size_t) ch];
        std::copy (tail.begin(), tail.end(), line);
        for (int i = 0; i < n; ++i)
        {
            const float v = channels[ch][i];
            const bool ok = std::isfinite (v);
            finite_[(std::size_t) i] &= (unsigned char) ok;
            line[span_ - 1 + i] = ok ? (double) v : 0.0;
        }
        for (int i = 0; i < n; ++i)
            centre_[(std::size_t) i] = std::max (centre_[(std::size_t) i], std::abs (line[i + centreTap_]));
        if (stride_ == 1)
            detectorPeaks<1, 8> (phaseTaps_.data(), span_, phases, line, n, segment_.data());
        else
            detectorPeaks<8, 4> (phaseTaps_.data(), span_, phases, line, n, segment_.data());
        std::copy (line + n, line + n + (span_ - 1), tail.begin());
    }
}

void Limiter::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    lastReductionDb_ = 0.0;
    float* piece[64];
    const int nch = std::min (numChannels, numChannels_);
    for (int start = 0; start < numSamples; start += chunk)
    {
        for (int ch = 0; ch < nch; ++ch)
            piece[ch] = channels[ch] + start;
        processChunk (piece, nch, std::min (chunk, numSamples - start));
    }
}

void Limiter::processChunk (float* const* channels, int nch, int numSamples) noexcept
{
    const bool interpolating = detection_ != PeakDetection::samplePeak;
    const int audioRing = audio_.empty() ? 1 : (int) audio_[0].size();  // D + delay + 1
    double deepest = 1.0;
    if (interpolating)
        detect (channels, nch, numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        const auto audioSlot = (std::size_t) audioPos_;
        double peak = 0.0;
        bool finite = true;
        for (int ch = 0; ch < nch; ++ch)
        {
            const float v = channels[ch][i];
            audio_[(std::size_t) ch][audioSlot] = v;
            if (interpolating)
                continue;
            finite = finite && std::isfinite (v);
            peak = std::max (peak, (double) std::abs (v));
        }
        if (interpolating)
            finite = finite_[(std::size_t) i] != 0;
        if (! finite)
            lastNonFinite_ = n_;

        if (interpolating)
        {
            // Points between a and a + 1, where a = n - delay.
            const double segment = segment_[(std::size_t) i];
            const double previous = segmentPrevious_;
            segmentPrevious_ = segment;
            if (n_ < detectorDelay_)
            {
                for (int ch = 0; ch < nch; ++ch)
                    channels[ch][i] = 0.0f;
                ++n_;
                audioPos_ = audioPos_ + 1 == audioRing ? 0 : audioPos_ + 1;
                continue;
            }
            peak = std::max ({ centre_[(std::size_t) i], segment, previous });
            if (n_ - lastNonFinite_ <= span_)
                peak = std::numeric_limits<double>::infinity();
        }
        else if (! finite)
            peak = std::numeric_limits<double>::infinity();

        const double g = gainFor (peak);
        deepest = std::min (deepest, g);

        // n - delay - D, as the ring is D + delay + 1 long.
        const auto delayedSlot = (std::size_t) (audioPos_ + 1 == audioRing ? 0 : audioPos_ + 1);
        for (int ch = 0; ch < nch; ++ch)
        {
            const float delayed = audio_[(std::size_t) ch][delayedSlot];
            channels[ch][i] = std::isfinite (delayed) ? (float) (delayed * g) : 0.0f;
        }
        ++n_;
        audioPos_ = (int) delayedSlot;
    }
    lastReductionDb_ = std::min (lastReductionDb_, deepest > 0.0 ? 20.0 * std::log10 (deepest) : -200.0);
}
} // namespace cirrus::core
