#pragma once

#include <string>
#include <vector>

namespace cirrus::cli
{
/** Planar audio held in memory. */
struct Audio
{
    double sampleRate = 48000.0;
    std::vector<std::vector<float>> channels;
    int bitsPerSample = 32;  ///< as stored in the file read
    bool isFloat = true;     ///< IEEE float in the file read, rather than PCM

    int numChannels() const noexcept { return (int) channels.size(); }
    int numFrames() const noexcept { return channels.empty() ? 0 : (int) channels.front().size(); }
};

/** Reads any PCM or float WAV (including WAVE_FORMAT_EXTENSIBLE) as float. Throws std::runtime_error. */
Audio readWav (const std::string& path);

/** Writes a WAV file: 32-bit float by default, so rendering never adds rounding or dither,
    or 16- or 24-bit PCM. For PCM the samples are scaled by 2^(bits - 1), rounded and clamped;
    audio already on that grid (core::Dither's output) is written exactly. Throws std::runtime_error. */
void writeWav (const std::string& path, const Audio& audio, int bitsPerSample = 32);
} // namespace cirrus::cli
