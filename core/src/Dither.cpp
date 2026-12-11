#include "cirrus/core/Dither.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace cirrus::core
{
namespace
{
    // Must match reference/cirrus_ref/dither.py.
    constexpr double lipshitz[5] { 2.033, -2.165, 1.959, -1.590, 0.6149 };
    constexpr double secondOrder[2] { 2.0, -1.0 };
    constexpr std::uint32_t lcgA = 1664525u, lcgC = 1013904223u;
} // namespace

bool ditherApplies (OutputFormat format) noexcept
{
    return wordLength (format) > 0;
}

int wordLength (OutputFormat format) noexcept
{
    switch (format)
    {
        case OutputFormat::pcm16: return 16;
        case OutputFormat::pcm24: return 24;
        case OutputFormat::float32:
        case OutputFormat::aac:
        case OutputFormat::opus:
        case OutputFormat::vorbis: return 0;
    }
    return 0;
}

void Dither::prepare (double sampleRate, int numChannels)
{
    if (! (sampleRate > 0.0))
        throw std::invalid_argument ("Dither: sample rate must be positive");
    if (numChannels < 1 || numChannels > 64)
        throw std::invalid_argument ("Dither: unsupported channel count");
    sampleRate_ = sampleRate;
    channels_.assign ((std::size_t) numChannels, {});
    setSettings (settings_);
    reset();
}

void Dither::setSettings (const DitherSettings& settings) noexcept
{
    settings_ = settings;
    bits_ = wordLength (settings.format);
    std::fill (std::begin (h_), std::end (h_), 0.0);
    taps_ = 0;
    if (settings.noiseShaping)
    {
        if (sampleRate_ < 88200.0)
        {
            taps_ = 5;
            std::copy (std::begin (lipshitz), std::end (lipshitz), h_);
        }
        else
        {
            taps_ = 2;
            std::copy (std::begin (secondOrder), std::end (secondOrder), h_);
        }
    }
}

void Dither::reset() noexcept
{
    for (std::size_t ch = 0; ch < channels_.size(); ++ch)
        channels_[ch] = { seed + (std::uint32_t) ch, {} };
}

double Dither::uniform (std::uint32_t& s) noexcept
{
    s = lcgA * s + lcgC;
    return (double) (s >> 8) / 16777216.0 - 0.5;
}

void Dither::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    if (bits_ == 0)
        return;
    const double scale = std::ldexp (1.0, bits_ - 1);
    const double lo = -scale, hi = scale - 1.0;
    const int nch = std::min (numChannels, (int) channels_.size());
    for (int ch = 0; ch < nch; ++ch)
    {
        auto& st = channels_[(std::size_t) ch];
        float* io = channels[ch];
        for (int i = 0; i < numSamples; ++i)
        {
            const double u1 = uniform (st.rng);
            const double u2 = uniform (st.rng);
            double w = (double) io[i] * scale;
            for (int k = 0; k < taps_; ++k)
                w -= h_[k] * st.errors[k];
            const double q = std::floor (w + (u1 + u2) + 0.5);
            if (taps_ > 0)
            {
                for (int k = taps_ - 1; k > 0; --k)
                    st.errors[k] = st.errors[k - 1];
                st.errors[0] = q - w;
            }
            io[i] = (float) (std::clamp (q, lo, hi) / scale);
        }
    }
}
} // namespace cirrus::core
