#include "cirrus/core/MultibandCompressor.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace cirrus::core
{
void MultibandCompressor::prepare (double sampleRate, int numChannels, CrossoverPhase phase, DesignMode mode)
{
    if (numChannels < 1 || numChannels > 64)
        throw std::invalid_argument ("MultibandCompressor: unsupported channel count");
    crossover_.prepare (sampleRate, numChannels, phase, mode);
    badDelay_.assign ((std::size_t) crossover_.latencySamples(), 0);
    for (auto& c : compressors_)
        c.prepare (sampleRate, numChannels);
    numChannels_ = numChannels;

    const auto perBuffer = (std::size_t) numChannels * chunk;
    storage_.assign (perBuffer * (1 + Crossover::maxBands), 0.0);
    input_.resize ((std::size_t) numChannels);
    bandPointers_.resize ((std::size_t) (numChannels * Crossover::maxBands));
    for (int ch = 0; ch < numChannels; ++ch)
        input_[(std::size_t) ch] = storage_.data() + (std::size_t) ch * chunk;
    for (int b = 0; b < Crossover::maxBands; ++b)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            bandPointers_[(std::size_t) (b * numChannels + ch)] = storage_.data() + perBuffer * (std::size_t) (1 + b) + (std::size_t) ch * chunk;
        bands_[(std::size_t) b] = bandPointers_.data() + b * numChannels;
    }

    setSettings (settings_);
    reset();
}

void MultibandCompressor::setSettings (const MultibandSettings& s) noexcept
{
    crossover_.setBands (s.numBands, s.crossoverHz);
    settings_.numBands = crossover_.numBands();
    settings_.crossoverHz = crossover_.frequencies();
    for (std::size_t b = 0; b < compressors_.size(); ++b)
    {
        compressors_[b].setSettings (s.bands[b]);
        settings_.bands[b] = compressors_[b].settings();
    }
}

void MultibandCompressor::reset() noexcept
{
    crossover_.reset();
    for (auto& c : compressors_)
        c.reset();
    reduction_ = {};
    std::fill (badDelay_.begin(), badDelay_.end(), (unsigned char) 0);
    badPos_ = 0;
}

double MultibandCompressor::gainReductionDb (int band) const noexcept
{
    return band >= 0 && band < settings_.numBands ? reduction_[(std::size_t) band] : 0.0;
}

void MultibandCompressor::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    reduction_ = {};
    const int nch = std::min (numChannels, numChannels_);
    for (int start = 0; start < numSamples; start += chunk)
        processChunk (channels, nch, start, std::min (chunk, numSamples - start));
}

void MultibandCompressor::processChunk (float* const* channels, int nch, int offset, int n) noexcept
{
    // Copy in; a frame with a non-finite sample becomes silence, and is muted when it comes out.
    const int delay = (int) badDelay_.size();
    for (int i = 0; i < n; ++i)
    {
        bool finite = true;
        for (int ch = 0; ch < nch; ++ch)
            finite = finite && std::isfinite (channels[ch][offset + i]);
        for (int ch = 0; ch < nch; ++ch)
            input_[(std::size_t) ch][i] = finite ? (double) channels[ch][offset + i] : 0.0;
        if (delay == 0)
            bad_[(std::size_t) i] = (unsigned char) ! finite;
        else
        {
            bad_[(std::size_t) i] = badDelay_[(std::size_t) badPos_];
            badDelay_[(std::size_t) badPos_] = (unsigned char) ! finite;
            badPos_ = badPos_ + 1 == delay ? 0 : badPos_ + 1;
        }
    }

    const int numBands = settings_.numBands;
    crossover_.split (input_.data(), nch, n, bands_.data());
    for (int b = 0; b < numBands; ++b)
    {
        compressors_[(std::size_t) b].process (bands_[(std::size_t) b], nch, n);
        reduction_[(std::size_t) b] = std::min (reduction_[(std::size_t) b], compressors_[(std::size_t) b].gainReductionDb());
    }

    for (int ch = 0; ch < nch; ++ch)
        for (int i = 0; i < n; ++i)
        {
            double sum = 0.0;
            for (int b = 0; b < numBands; ++b)
                sum += bands_[(std::size_t) b][ch][i];
            channels[ch][offset + i] = bad_[(std::size_t) i] ? 0.0f : (float) sum;
        }
}
} // namespace cirrus::core
