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

    int numChannels() const noexcept { return (int) channels.size(); }
    int numFrames() const noexcept { return channels.empty() ? 0 : (int) channels.front().size(); }
};

/** Reads any PCM or float WAV (including WAVE_FORMAT_EXTENSIBLE) as float. Throws std::runtime_error. */
Audio readWav (const std::string& path);

/** Writes 32-bit float WAV, so rendering never adds rounding or dither. Throws std::runtime_error. */
void writeWav (const std::string& path, const Audio& audio);
} // namespace cirrus::cli
