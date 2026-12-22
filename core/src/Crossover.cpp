#include "cirrus/core/Crossover.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace cirrus::core
{
namespace
{
    struct Prototype
    {
        double cw, alpha, a0;
    };

    Prototype prototype (double freq, double sampleRate) noexcept
    {
        const double w = 2.0 * std::numbers::pi * freq / sampleRate;
        const double alpha = std::sin (w) / (2.0 * (1.0 / std::sqrt (2.0)));
        return { std::cos (w), alpha, 1.0 + alpha };
    }
} // namespace

Biquad Biquad::lowpass (double freq, double sampleRate) noexcept
{
    const auto [cw, alpha, a0] = prototype (freq, sampleRate);
    return { (1.0 - cw) / 2.0 / a0, (1.0 - cw) / a0, (1.0 - cw) / 2.0 / a0, -2.0 * cw / a0, (1.0 - alpha) / a0 };
}

Biquad Biquad::highpass (double freq, double sampleRate) noexcept
{
    const auto [cw, alpha, a0] = prototype (freq, sampleRate);
    return { (1.0 + cw) / 2.0 / a0, -(1.0 + cw) / a0, (1.0 + cw) / 2.0 / a0, -2.0 * cw / a0, (1.0 - alpha) / a0 };
}

Biquad Biquad::allpass (double freq, double sampleRate) noexcept
{
    const auto [cw, alpha, a0] = prototype (freq, sampleRate);
    return { (1.0 - alpha) / a0, -2.0 * cw / a0, (1.0 + alpha) / a0, -2.0 * cw / a0, (1.0 - alpha) / a0 };
}

void Crossover::prepare (double sampleRate, int numChannels, CrossoverPhase phase, DesignMode mode)
{
    if (! (sampleRate > 0.0))
        throw std::invalid_argument ("Crossover: sample rate must be positive");
    if (numChannels < 1 || numChannels > 64)
        throw std::invalid_argument ("Crossover: unsupported channel count");
    sampleRate_ = sampleRate;
    numChannels_ = numChannels;
    state_.assign ((std::size_t) numChannels, {});
    phase_ = phase;
    if (phase == CrossoverPhase::linear)
        linear_.prepare (sampleRate, numChannels, mode);
    const double rampSamples = rampMs * sampleRate / 1000.0;
    rampSteps_ = std::max (1, (int) std::lround (rampSamples / updateInterval));
    setBands (numBands_, target_);
    reset();
}

void Crossover::setBands (int numBands, const std::array<double, maxBands - 1>& frequencies) noexcept
{
    const int bands = std::clamp (numBands, 1, maxBands);
    const double top = std::min (20000.0, 0.45 * sampleRate_);
    const auto previous = target_;
    double floor = 20.0;
    for (std::size_t k = 0; k < target_.size(); ++k)
    {
        target_[k] = std::min (std::max (frequencies[k], floor), top);
        floor = target_[k] * minSpacing;
    }
    if (phase_ == CrossoverPhase::linear)
        linear_.setBands (bands, target_);
    if (bands != numBands_)
    {
        numBands_ = bands;
        reset();
        return;
    }
    // Only new frequencies start a glide; the same ones again leave a glide under way alone.
    if (target_ == previous)
        return;
    bool moving = false;
    for (std::size_t k = 0; k < target_.size(); ++k)
    {
        ratio_[k] = std::pow (target_[k] / current_[k], 1.0 / rampSteps_);
        moving = moving || current_[k] != target_[k];
    }
    if (moving)
    {
        rampLeft_ = rampSteps_;
        untilUpdate_ = 0;
    }
}

void Crossover::reset() noexcept
{
    for (auto& s : state_)
        s = {};
    current_ = target_;
    rampLeft_ = 0;
    untilUpdate_ = 0;
    design();
    if (phase_ == CrossoverPhase::linear)
        linear_.reset();
}

void Crossover::design() noexcept
{
    for (std::size_t k = 0; k < current_.size(); ++k)
    {
        lp_[k] = Biquad::lowpass (current_[k], sampleRate_);
        hp_[k] = Biquad::highpass (current_[k], sampleRate_);
        ap_[k] = Biquad::allpass (current_[k], sampleRate_);
    }
}

void Crossover::split (const double* const* input, int numChannels, int numSamples, double* const* const* bands) noexcept
{
    if (phase_ == CrossoverPhase::linear)
    {
        linear_.split (input, numChannels, numSamples, bands);
        return;
    }
    const int nch = std::min (numChannels, numChannels_);
    const int crossovers = numBands_ - 1;
    for (int start = 0; start < numSamples;)
    {
        // Glide: one coefficient update per updateInterval samples while a change is under way.
        if (rampLeft_ > 0 && untilUpdate_ == 0)
        {
            --rampLeft_;
            for (std::size_t k = 0; k < current_.size(); ++k)
                current_[k] = rampLeft_ == 0 ? target_[k] : current_[k] * ratio_[k];
            design();
            untilUpdate_ = updateInterval;
        }
        int n = numSamples - start;
        if (untilUpdate_ > 0)
        {
            n = std::min (n, untilUpdate_);
            untilUpdate_ -= n;
        }

        for (int ch = 0; ch < nch; ++ch)
        {
            auto& st = state_[(std::size_t) ch];
            for (int i = start; i < start + n; ++i)
            {
                double rest = input[ch][i];
                for (int k = 0; k < crossovers; ++k)
                {
                    const double low = lp_[(std::size_t) k].run (lp_[(std::size_t) k].run (rest, st.lp[k][0]), st.lp[k][1]);
                    rest = hp_[(std::size_t) k].run (hp_[(std::size_t) k].run (rest, st.hp[k][0]), st.hp[k][1]);
                    bands[k][ch][i] = low;
                }
                bands[crossovers][ch][i] = rest;
                for (int k = 0; k < crossovers; ++k)
                    for (int j = k + 1; j < crossovers; ++j)
                        bands[k][ch][i] = ap_[(std::size_t) j].run (bands[k][ch][i], st.ap[k][j]);
            }
        }
        start += n;
    }
}
} // namespace cirrus::core
