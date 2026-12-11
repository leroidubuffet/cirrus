#pragma once

#include "cirrus/core/Realtime.h"

#include <cstdint>
#include <vector>

namespace cirrus::core
{
/** What the rendered file will be. Dither applies to integer PCM only. */
enum class OutputFormat
{
    pcm16,
    pcm24,
    float32,
    aac,
    opus,
    vorbis
};

/** True for integer PCM. Float keeps every bit; the lossy encoders take float input, so dither
    would only add noise for them to code. */
bool ditherApplies (OutputFormat format) noexcept;

/** 16 or 24 for integer PCM, 0 otherwise. */
int wordLength (OutputFormat format) noexcept;

struct DitherSettings
{
    OutputFormat format = OutputFormat::pcm24;
    bool noiseShaping = false;
};

/** TPDF dither and word-length reduction, with optional noise shaping (issue #21).

    TPDF (two uniform values of +-0.5 LSB) makes the total error's mean and power
    independent of the signal: no distortion, no noise modulation. Noise shaping is
    error feedback: the 5-tap "minimally audible" filter of Lipshitz, Vanderkooy and
    Wannamaker at 44.1 and 48 kHz, (1 - z^-1)^2 at 88.2 kHz and above. The output
    is rounded to the format's grid and clamped to its range; for float and lossy
    formats the processor passes audio through untouched.

    The Python reference is reference/cirrus_ref/dither.py; this class reproduces it
    bit for bit, random numbers included.
*/
class Dither
{
public:
    static constexpr std::uint32_t seed = 0x5EED;

    /** Allocates. Throws std::invalid_argument for a bad rate or channel count. */
    void prepare (double sampleRate, int numChannels);

    void setSettings (const DitherSettings& settings) noexcept;
    const DitherSettings& settings() const noexcept { return settings_; }

    /** True when process() changes the audio. */
    bool active() const noexcept { return bits_ > 0; }

    /** Restarts the random sequence and clears the shaping state. */
    void reset() noexcept;

    void process (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

private:
    struct ChannelState
    {
        std::uint32_t rng = 0;
        double errors[5] {};  // newest first
    };

    double uniform (std::uint32_t& s) noexcept CIRRUS_NONBLOCKING;

    double sampleRate_ = 48000.0;
    DitherSettings settings_;
    int bits_ = 24;
    int taps_ = 0;
    double h_[5] {};
    std::vector<ChannelState> channels_;
};
} // namespace cirrus::core
