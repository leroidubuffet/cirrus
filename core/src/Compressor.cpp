#include "cirrus/core/Compressor.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace cirrus::core
{
namespace
{
    double coefficient (double ms, double sampleRate) noexcept { return std::exp (-1000.0 / (ms * sampleRate)); }
} // namespace

double Compressor::reductionDb (double levelDb, double thresholdDb, double ratio, double kneeDb) noexcept
{
    // Must match compressor.reduction_db operation for operation.
    const double over = levelDb - thresholdDb;
    const double slope = 1.0 - 1.0 / ratio;
    if (2.0 * over < -kneeDb)
        return 0.0;
    if (kneeDb > 0.0 && 2.0 * std::abs (over) <= kneeDb)
    {
        const double k = over + kneeDb / 2.0;
        return slope * (k * k) / (2.0 * kneeDb);
    }
    return slope * over;
}

void Compressor::prepare (double sampleRate, int numChannels)
{
    if (! (sampleRate > 0.0))
        throw std::invalid_argument ("Compressor: sample rate must be positive");
    if (numChannels < 1 || numChannels > 64)
        throw std::invalid_argument ("Compressor: unsupported channel count");
    sampleRate_ = sampleRate;
    numChannels_ = numChannels;
    z_.assign ((std::size_t) numChannels, {});
    meanSquare_.assign ((std::size_t) numChannels, 0.0);
    rampLength_ = std::max (1, (int) std::lround (rampMs * sampleRate / 1000.0));
    setSettings (settings_);
    reset();
}

void Compressor::setSettings (const CompressorSettings& s) noexcept
{
    settings_.thresholdDb = std::clamp (s.thresholdDb, -60.0, 0.0);
    settings_.ratio = std::clamp (s.ratio, 1.0, 20.0);
    settings_.kneeDb = std::clamp (s.kneeDb, 0.0, 24.0);
    settings_.attackMs = std::clamp (s.attackMs, 0.1, 300.0);
    settings_.releaseMs = std::clamp (s.releaseMs, 5.0, 5000.0);
    settings_.adaptive = std::clamp (s.adaptive, 0.0, 1.0);
    const double previousMakeup = settings_.makeupDb, previousMix = settings_.mix;
    settings_.makeupDb = std::clamp (s.makeupDb, -12.0, 24.0);
    settings_.mix = std::clamp (s.mix, 0.0, 1.0);
    // Off under 20 Hz; never above a quarter of the rate, where the bilinear design stays sane.
    settings_.sidechainHz = s.sidechainHz >= 20.0 ? std::min ({ s.sidechainHz, 500.0, sampleRate_ / 4.0 }) : 0.0;
    settings_.rmsMs = s.rmsMs >= 1.0 ? std::min (s.rmsMs, 100.0) : 0.0;

    attack_ = coefficient (settings_.attackMs, sampleRate_);
    release_ = coefficient (settings_.releaseMs, sampleRate_);
    slowAttack_ = coefficient (slowAttackMs, sampleRate_);
    slowRelease_ = coefficient (settings_.releaseMs * releaseRatio, sampleRate_);
    const bool wasRms = rms_;
    rms_ = settings_.rmsMs > 0.0;
    average_ = rms_ ? coefficient (settings_.rmsMs, sampleRate_) : 0.0;
    if (rms_ != wasRms)
        std::fill (meanSquare_.begin(), meanSquare_.end(), 0.0);

    // A linear ramp from where makeup and mix are now to new settings. The same settings again
    // leave a ramp under way alone, so a host that sends them every block still reaches them.
    const bool retarget = settings_.makeupDb != previousMakeup || settings_.mix != previousMix;
    if (retarget && (makeup_ != settings_.makeupDb || mix_ != settings_.mix))
    {
        makeupStep_ = (settings_.makeupDb - makeup_) / rampLength_;
        mixStep_ = (settings_.mix - mix_) / rampLength_;
        rampLeft_ = rampLength_;
    }

    const bool wasFiltered = filtered_;
    filtered_ = settings_.sidechainHz > 0.0;
    if (filtered_)
    {
        // Second-order Butterworth high-pass, RBJ cookbook (compressor.highpass).
        const double w = 2.0 * std::numbers::pi * settings_.sidechainHz / sampleRate_;
        const double cw = std::cos (w), alpha = std::sin (w) / (2.0 * (1.0 / std::sqrt (2.0)));
        const double a0 = 1.0 + alpha;
        hp_ = { (1.0 + cw) / 2.0 / a0, -(1.0 + cw) / a0, (1.0 + cw) / 2.0 / a0, -2.0 * cw / a0, (1.0 - alpha) / a0 };
    }
    if (filtered_ != wasFiltered)
        for (auto& z : z_)
            z = {};
}

void Compressor::reset() noexcept
{
    for (auto& z : z_)
        z = {};
    std::fill (meanSquare_.begin(), meanSquare_.end(), 0.0);
    fast_ = slow_ = 0.0;
    makeup_ = settings_.makeupDb;
    mix_ = settings_.mix;
    rampLeft_ = 0;
    lastReductionDb_ = 0.0;
}

void Compressor::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    processSamples (channels, numChannels, numSamples);
}

void Compressor::process (double* const* channels, int numChannels, int numSamples) noexcept
{
    processSamples (channels, numChannels, numSamples);
}

template <typename Sample>
void Compressor::processSamples (Sample* const* channels, int numChannels, int numSamples) noexcept
{
    const int nch = std::min (numChannels, numChannels_);
    const double threshold = settings_.thresholdDb, ratio = settings_.ratio, knee = settings_.kneeDb;
    const double adaptive = settings_.adaptive;
    const auto [b0, b1, b2, a1, a2] = hp_;
    double deepest = 0.0;

    for (int i = 0; i < numSamples; ++i)
    {
        if (rampLeft_ > 0)
        {
            makeup_ += makeupStep_;
            mix_ += mixStep_;
            if (--rampLeft_ == 0)
            {
                makeup_ = settings_.makeupDb;
                mix_ = settings_.mix;
            }
        }

        bool finite = true;
        for (int ch = 0; ch < nch; ++ch)
            finite = finite && std::isfinite (channels[ch][i]);
        if (! finite)
        {
            // Mute the frame; the detectors and filters stay where they were.
            for (int ch = 0; ch < nch; ++ch)
                channels[ch][i] = Sample (0);
            deepest = std::max (deepest, std::max (fast_, adaptive * slow_));
            continue;
        }

        double peak = 0.0;
        for (int ch = 0; ch < nch; ++ch)
        {
            double v = (double) channels[ch][i];
            if (filtered_)
            {
                auto& z = z_[(std::size_t) ch];
                const double y = b0 * v + b1 * z[0] + b2 * z[1] - a1 * z[2] - a2 * z[3];
                z = { v, z[0], y, z[2] };
                v = y;
            }
            if (rms_)
            {
                double& m = meanSquare_[(std::size_t) ch];
                m = average_ * m + (1.0 - average_) * (v * v);
                if (m < tinySquare)
                    m = 0.0;
                peak = std::max (peak, m);
            }
            else
                peak = std::max (peak, std::abs (v));
        }
        // In RMS mode peak is the largest mean square; 2 m makes a sine read its peak level.
        double level = floorDb;
        if (peak > 0.0)
            level = std::max (floorDb, rms_ ? 10.0 * std::log10 (2.0 * peak) : 20.0 * std::log10 (peak));
        const double t = reductionDb (level, threshold, ratio, knee);
        fast_ = t > fast_ ? attack_ * fast_ + (1.0 - attack_) * t : release_ * fast_ + (1.0 - release_) * t;
        slow_ = t > slow_ ? slowAttack_ * slow_ + (1.0 - slowAttack_) * t : slowRelease_ * slow_ + (1.0 - slowRelease_) * t;
        if (fast_ < tinyDb)
            fast_ = 0.0;
        if (slow_ < tinyDb)
            slow_ = 0.0;
        const double r = std::max (fast_, adaptive * slow_);
        deepest = std::max (deepest, r);

        const double g = std::pow (10.0, (makeup_ - r) / 20.0);
        const double scale = (1.0 - mix_) + mix_ * g;
        for (int ch = 0; ch < nch; ++ch)
            channels[ch][i] = (Sample) ((double) channels[ch][i] * scale);
    }
    lastReductionDb_ = -deepest;
}
} // namespace cirrus::core
