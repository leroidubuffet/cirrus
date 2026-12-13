#include "cirrus/core/LoudnessMeter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace cirrus::core
{
namespace
{
    // Must match reference/cirrus_ref/loudness.py.
    constexpr double shelfHz = 1681.974450955533;
    constexpr double shelfGainDb = 3.999843853973347;
    constexpr double shelfQ = 0.7071752369554196;
    constexpr double shelfVbExponent = 0.4996667741545416;
    constexpr double highpassHz = 38.13547087602444;
    constexpr double highpassQ = 0.5003270373238773;

    constexpr double absoluteGateLufs = -70.0;
    constexpr double relativeGateLu = -10.0;
    constexpr double lraRelativeGateLu = -20.0;
    constexpr double lraLowPercentile = 0.10;
    constexpr double lraHighPercentile = 0.95;
    constexpr int hopsPerSecond = 100;      // 10 ms hops
    constexpr int momentaryHops = 40;       // 400 ms
    constexpr int shortTermHops = 300;      // 3 s
    constexpr int blockStrideHops = 10;     // gating blocks every 100 ms
    constexpr int tapsPerPhase = 48;
    constexpr double kaiserBeta = 8.0;

    constexpr double binWidthLu = 0.01;
    constexpr int numBins = 10000;  // -70 to +30 LUFS

    constexpr double negInf = -std::numeric_limits<double>::infinity();

    double energyToLufs (double z) noexcept { return z > 0.0 ? -0.691 + 10.0 * std::log10 (z) : negInf; }
    double lufsToEnergy (double lufs) noexcept { return std::pow (10.0, (lufs + 0.691) / 10.0); }
    double amplitudeToDb (double a) noexcept { return a > 0.0 ? 20.0 * std::log10 (a) : negInf; }
    double binCentre (int bin) noexcept { return absoluteGateLufs + (bin + 0.5) * binWidthLu; }

    /** Modified Bessel function of the first kind, order 0 (for the Kaiser window). */
    double besselI0 (double x) noexcept
    {
        double sum = 1.0, term = 1.0;
        const double q = x * x / 4.0;
        for (int k = 1; k < 200; ++k)
        {
            term *= q / (double (k) * double (k));
            sum += term;
            if (term < sum * 1e-17)
                break;
        }
        return sum;
    }

    double sinc (double x) noexcept
    {
        if (x == 0.0)
            return 1.0;
        const double px = std::numbers::pi * x;
        return std::sin (px) / px;
    }

    /** Index into a percentile of n sorted values, by nearest rank. */
    std::uint64_t nearestRank (double p, std::uint64_t n) noexcept
    {
        return (std::uint64_t) std::floor (p * double (n - 1) + 0.5);
    }

    inline double biquad (const BiquadCoefficients& c, double x, double& z1, double& z2) noexcept CIRRUS_NONBLOCKING
    {
        // Transposed direct form II, as scipy.signal.lfilter uses.
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
} // namespace

std::array<BiquadCoefficients, 2> kWeightingCoefficients (double sampleRate) noexcept
{
    std::array<BiquadCoefficients, 2> out {};

    double k = std::tan (std::numbers::pi * shelfHz / sampleRate);
    const double vh = std::pow (10.0, shelfGainDb / 20.0);
    const double vb = std::pow (vh, shelfVbExponent);
    double a0 = 1.0 + k / shelfQ + k * k;
    out[0] = { (vh + vb * k / shelfQ + k * k) / a0,
               2.0 * (k * k - vh) / a0,
               (vh - vb * k / shelfQ + k * k) / a0,
               2.0 * (k * k - 1.0) / a0,
               (1.0 - k / shelfQ + k * k) / a0 };

    k = std::tan (std::numbers::pi * highpassHz / sampleRate);
    a0 = 1.0 + k / highpassQ + k * k;
    out[1] = { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / highpassQ + k * k) / a0 };
    return out;
}

int truePeakOversampling (double) noexcept
{
    // BS.1770-5 allows less at higher rates, but 2x at 96 kHz misses EBU Tech 3341
    // cases 21 and 23 by 0.15 dB, so Cirrus keeps 4x everywhere.
    return 4;
}

std::vector<double> truePeakKernel (int factor)
{
    // Kaiser-windowed sinc centred on a sample, so phase 0 passes the input unchanged.
    const int length = tapsPerPhase * factor + 1;
    const double centre = (length - 1) / 2.0;
    const double i0Beta = besselI0 (kaiserBeta);
    std::vector<double> h ((std::size_t) length);
    for (int n = 0; n < length; ++n)
    {
        const double r = (n - centre) / centre;
        const double window = besselI0 (kaiserBeta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0Beta;
        h[(std::size_t) n] = sinc ((n - centre) / factor) * window;
    }
    return h;
}

TruePeakMethod truePeakMethod (double sampleRate) noexcept
{
    TruePeakMethod m;
    m.oversampling = truePeakOversampling (sampleRate);
    m.tapsPerPhase = tapsPerPhase;
    m.kernelLength = tapsPerPhase * m.oversampling + 1;
    m.kaiserBeta = kaiserBeta;
    m.bandHz = std::min (20000.0, 0.45 * sampleRate);
    m.maxUnderReadDb = -20.0 * std::log10 (std::cos (std::numbers::pi * m.bandHz / (m.oversampling * sampleRate))) + 0.01;
    return m;
}

std::string describe (const TruePeakMethod& m)
{
    char s[640];
    std::snprintf (s, sizeof (s),
                   "True peak after ITU-R BS.1770-5 Annex 2, oversampled %dx. Reconstruction filter: Kaiser-windowed sinc, "
                   "beta %g, %d taps (%d per phase), linear phase. The reading is the highest of the samples and the %d points "
                   "the filter places between each pair. An isolated peak up to %.1f kHz can read up to %.2f dB low, and never "
                   "more than %.2f dB high. CI measures these figures on every change; docs/true-peak.md explains them.",
                   m.oversampling, m.kaiserBeta, m.kernelLength, m.tapsPerPhase, m.oversampling - 1, m.bandHz / 1000.0,
                   m.maxUnderReadDb, m.maxOverReadDb);
    return s;
}

void LoudnessMeter::prepare (double sampleRate, int numChannels, bool measureTruePeak)
{
    const auto hop = (long long) std::llround (sampleRate / hopsPerSecond);
    if (! (sampleRate > 0.0) || double (hop) * hopsPerSecond != sampleRate)
        throw std::invalid_argument ("LoudnessMeter: sample rate must be a whole multiple of 100 Hz");
    if (numChannels < 1 || numChannels > maxChannels)
        throw std::invalid_argument ("LoudnessMeter: unsupported channel count");

    sampleRate_ = sampleRate;
    numChannels_ = numChannels;
    hopLength_ = (int) hop;
    kw_ = kWeightingCoefficients (sampleRate);

    // Phase p uses taps p, p + factor, ...; phase 0 is the input itself and is not computed.
    // Tap-major: each phase sums its taps in the same order as a phase-by-phase loop, so the
    // readings are bit-identical, but the phases are independent and vectorize.
    factor_ = measureTruePeak ? truePeakOversampling (sampleRate) : 1;
    tapsPerPhase_ = factor_ > 1 ? tapsPerPhase : 0;
    phaseTaps_.assign ((std::size_t) (phaseStride * tapsPerPhase_), 0.0);
    if (factor_ > 1)
    {
        const auto kernel = truePeakKernel (factor_);
        for (int p = 1; p < factor_; ++p)
            for (int m = 0; m < tapsPerPhase; ++m)
                phaseTaps_[(std::size_t) (m * phaseStride + (p - 1))] = kernel[(std::size_t) (p + factor_ * m)];
    }

    channels_.assign ((std::size_t) numChannels, ChannelState {});
    for (auto& c : channels_)
        c.tail.assign ((std::size_t) std::max (0, tapsPerPhase_ - 1), 0.0);
    window_.assign ((std::size_t) (std::max (0, tapsPerPhase_ - 1) + hopLength_), 0.0);

    binEdgeEnergy_.resize (numBins + 1);
    for (int i = 0; i <= numBins; ++i)
        binEdgeEnergy_[(std::size_t) i] = lufsToEnergy (absoluteGateLufs + i * binWidthLu);
    blockCount_.assign (numBins, 0);
    blockEnergy_.assign (numBins, 0.0);
    shortTermCount_.assign (numBins, 0);

    reset();
}

void LoudnessMeter::setChannelWeight (int channel, double weight) noexcept
{
    if (channel >= 0 && channel < numChannels_)
        channels_[(std::size_t) channel].weight = weight;
}

void LoudnessMeter::reset() noexcept CIRRUS_NONBLOCKING
{
    for (auto& c : channels_)
    {
        c.s1z1 = c.s1z2 = c.s2z1 = c.s2z2 = 0.0;
        std::fill (c.tail.begin(), c.tail.end(), 0.0);
    }
    hopPos_ = 0;
    hopEnergy_ = hopTruePeak_ = hopSamplePeak_ = 0.0;
    energyRing_.fill (0.0);
    peakRing_.fill (0.0);
    ringPos_ = 0;
    hopsCompleted_ = 0;
    integratedHop_ = -1;
    momentaryEnergy_ = shortTermEnergy_ = shortTermPeak_ = 0.0;
    truePeak_ = samplePeak_ = 0.0;
    std::fill (blockCount_.begin(), blockCount_.end(), 0);
    std::fill (blockEnergy_.begin(), blockEnergy_.end(), 0.0);
    std::fill (shortTermCount_.begin(), shortTermCount_.end(), 0);
    blockEnergySum_ = shortTermEnergySum_ = 0.0;
    blockCountSum_ = shortTermCountSum_ = 0;
}

double LoudnessMeter::interpolatedPeak (ChannelState& c, const float* in, int n) noexcept CIRRUS_NONBLOCKING
{
    // The window is the tail, oldest first, then the new input: x[i - m] is w[T - 1 + i - m].
    // Each point sums its taps m = 0, 1, ... as a one-point loop does, so readings are
    // bit-identical to it; four samples and their phases run at once, independently.
    const int T = tapsPerPhase_;
    double* w = window_.data();
    std::copy (c.tail.begin(), c.tail.end(), w);
    for (int i = 0; i < n; ++i)
        w[T - 1 + i] = in[i];
    const int phases = factor_ - 1;
    double peak = 0.0;
    int i = 0;
    for (; i + 4 <= n; i += 4)
    {
        double a[4][phaseStride] {};
        const double* x = w + T - 1 + i;
        const double* t = phaseTaps_.data();
        for (int m = 0; m < T; ++m, t += phaseStride)
            for (int s = 0; s < 4; ++s)
                for (int p = 0; p < phaseStride; ++p)
                    a[s][p] += t[p] * x[s - m];
        for (int s = 0; s < 4; ++s)
            for (int p = 0; p < phases; ++p)
                peak = std::max (peak, std::abs (a[s][p]));
    }
    for (; i < n; ++i)
    {
        double a[phaseStride] {};
        const double* x = w + T - 1 + i;
        const double* t = phaseTaps_.data();
        for (int m = 0; m < T; ++m, t += phaseStride)
            for (int p = 0; p < phaseStride; ++p)
                a[p] += t[p] * x[-m];
        for (int p = 0; p < phases; ++p)
            peak = std::max (peak, std::abs (a[p]));
    }
    std::copy (w + n, w + n + (T - 1), c.tail.begin());
    return peak;
}

void LoudnessMeter::process (const float* const* channels, int numSamples) noexcept CIRRUS_NONBLOCKING
{
    int done = 0;
    while (done < numSamples)
    {
        const int n = std::min (numSamples - done, hopLength_ - hopPos_);

        for (int ch = 0; ch < numChannels_; ++ch)
        {
            auto& c = channels_[(std::size_t) ch];
            const float* in = channels[ch] + done;
            double energy = 0.0, truePeak = hopTruePeak_, samplePeak = hopSamplePeak_;
            for (int i = 0; i < n; ++i)
            {
                const double x = in[i];
                const double y = biquad (kw_[1], biquad (kw_[0], x, c.s1z1, c.s1z2), c.s2z1, c.s2z2);
                energy += y * y;
                const double ax = x < 0.0 ? -x : x;
                samplePeak = ax > samplePeak ? ax : samplePeak;
            }
            truePeak = samplePeak > truePeak ? samplePeak : truePeak;
            if (tapsPerPhase_ > 0)
                truePeak = std::max (truePeak, interpolatedPeak (c, in, n));

            hopEnergy_ += c.weight * energy;
            hopTruePeak_ = truePeak;
            hopSamplePeak_ = samplePeak;
        }

        hopPos_ += n;
        done += n;
        if (hopPos_ == hopLength_)
            finishHop();
    }
}

double LoudnessMeter::sumLastHops (const double* ring, int count) const noexcept CIRRUS_NONBLOCKING
{
    double sum = 0.0;
    for (int k = 1; k <= count; ++k)
        sum += ring[(ringPos_ - k + ringSize) % ringSize];
    return sum;
}

int LoudnessMeter::binForEnergy (double energy) const noexcept CIRRUS_NONBLOCKING
{
    // Largest bin whose lower edge is at or below energy; callers have already applied the absolute gate.
    int lo = 0, hi = numBins - 1;
    while (lo < hi)
    {
        const int mid = (lo + hi + 1) / 2;
        if (binEdgeEnergy_[(std::size_t) mid] <= energy)
            lo = mid;
        else
            hi = mid - 1;
    }
    return lo;
}

void LoudnessMeter::finishHop() noexcept CIRRUS_NONBLOCKING
{
    energyRing_[(std::size_t) ringPos_] = hopEnergy_;
    peakRing_[(std::size_t) ringPos_] = hopTruePeak_;
    ringPos_ = (ringPos_ + 1) % ringSize;
    ++hopsCompleted_;

    truePeak_ = std::max (truePeak_, hopTruePeak_);
    samplePeak_ = std::max (samplePeak_, hopSamplePeak_);
    hopEnergy_ = hopTruePeak_ = hopSamplePeak_ = 0.0;
    hopPos_ = 0;

    const double absoluteGateEnergy = binEdgeEnergy_[0];
    const bool onBlock = hopsCompleted_ % blockStrideHops == 0;

    if (hopsCompleted_ >= momentaryHops)
    {
        momentaryEnergy_ = sumLastHops (energyRing_.data(), momentaryHops) / (momentaryHops * double (hopLength_));
        // BS.1770 keeps gating blocks strictly above the absolute gate.
        if (onBlock && momentaryEnergy_ > absoluteGateEnergy)
        {
            const auto bin = (std::size_t) binForEnergy (momentaryEnergy_);
            ++blockCount_[bin];
            blockEnergy_[bin] += momentaryEnergy_;
            blockEnergySum_ += momentaryEnergy_;
            ++blockCountSum_;
        }
    }

    if (hopsCompleted_ >= shortTermHops)
    {
        shortTermEnergy_ = sumLastHops (energyRing_.data(), shortTermHops) / (shortTermHops * double (hopLength_));
        double peak = 0.0;
        for (double p : peakRing_)
            peak = p > peak ? p : peak;
        shortTermPeak_ = peak;
        // Tech 3342 keeps short-term blocks at or above the absolute gate.
        if (onBlock && shortTermEnergy_ >= absoluteGateEnergy)
        {
            ++shortTermCount_[(std::size_t) binForEnergy (shortTermEnergy_)];
            shortTermEnergySum_ += shortTermEnergy_;
            ++shortTermCountSum_;
        }
    }
}

double LoudnessMeter::momentary() const noexcept
{
    return hopsCompleted_ >= momentaryHops ? energyToLufs (momentaryEnergy_) : negInf;
}

double LoudnessMeter::shortTerm() const noexcept
{
    return hopsCompleted_ >= shortTermHops ? energyToLufs (shortTermEnergy_) : negInf;
}

double LoudnessMeter::integrated() const noexcept
{
    if (blockCountSum_ == 0)
        return negInf;
    if (integratedHop_ == hopsCompleted_)
        return integrated_;
    integratedHop_ = hopsCompleted_;

    const double gate = energyToLufs (blockEnergySum_ / double (blockCountSum_)) + relativeGateLu;
    double energy = 0.0;
    std::uint64_t count = 0;
    for (int i = 0; i < numBins; ++i)
        if (binCentre (i) > gate)
        {
            energy += blockEnergy_[(std::size_t) i];
            count += blockCount_[(std::size_t) i];
        }
    integrated_ = count > 0 ? energyToLufs (energy / double (count)) : negInf;
    return integrated_;
}

double LoudnessMeter::loudnessRange() const noexcept
{
    if (shortTermCountSum_ == 0)
        return 0.0;

    const double gate = energyToLufs (shortTermEnergySum_ / double (shortTermCountSum_)) + lraRelativeGateLu;
    int first = 0;
    while (first < numBins && ! (binCentre (first) >= gate))
        ++first;

    std::uint64_t kept = 0;
    for (int i = first; i < numBins; ++i)
        kept += shortTermCount_[(std::size_t) i];
    if (kept == 0)
        return 0.0;

    const auto valueAtRank = [&] (std::uint64_t rank)
    {
        std::uint64_t seen = 0;
        for (int i = first; i < numBins; ++i)
        {
            seen += shortTermCount_[(std::size_t) i];
            if (seen > rank)
                return binCentre (i);
        }
        return binCentre (numBins - 1);
    };
    return valueAtRank (nearestRank (lraHighPercentile, kept)) - valueAtRank (nearestRank (lraLowPercentile, kept));
}

double LoudnessMeter::truePeak() const noexcept
{
    return hopsCompleted_ > 0 ? amplitudeToDb (truePeak_) : negInf;
}

double LoudnessMeter::samplePeak() const noexcept
{
    return hopsCompleted_ > 0 ? amplitudeToDb (samplePeak_) : negInf;
}

double LoudnessMeter::plr() const noexcept
{
    const double i = integrated();
    return std::isfinite (i) ? truePeak() - i : negInf;
}

double LoudnessMeter::psr() const noexcept
{
    const double s = shortTerm();
    return std::isfinite (s) ? amplitudeToDb (shortTermPeak_) - s : negInf;
}
} // namespace cirrus::core
