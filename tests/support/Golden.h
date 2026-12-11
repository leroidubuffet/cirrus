#pragma once

// Loads golden files written by reference/cirrus_ref/golden.py.
// Format: raw little-endian float32, planar (all of channel 0, then channel 1, ...).

#include <bit>
#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef CIRRUS_GOLDEN_DIR
    #error "CIRRUS_GOLDEN_DIR must point at tests/golden"
#endif

namespace cirrus::test
{
static_assert (std::endian::native == std::endian::little, "golden files are little-endian");

struct GoldenAudio
{
    std::vector<std::vector<float>> channels;

    int numChannels() const noexcept { return (int) channels.size(); }
    int numFrames() const noexcept { return channels.empty() ? 0 : (int) channels.front().size(); }

    std::vector<float*> pointers()
    {
        std::vector<float*> p;
        for (auto& c : channels)
            p.push_back (c.data());
        return p;
    }
};

/** Reads tests/golden/<name>.f32 and splits it into numChannels channels. */
inline GoldenAudio loadGolden (const std::string& name, int numChannels)
{
    const auto path = std::string (CIRRUS_GOLDEN_DIR) + "/" + name + ".f32";
    std::ifstream in (path, std::ios::binary | std::ios::ate);
    if (! in)
        throw std::runtime_error ("cannot open golden file " + path);

    const auto bytes = (std::size_t) in.tellg();
    const auto samples = bytes / sizeof (float);
    if (bytes % sizeof (float) != 0 || numChannels <= 0 || samples % (std::size_t) numChannels != 0)
        throw std::runtime_error ("golden file " + path + " does not hold whole frames");

    std::vector<float> all (samples);
    in.seekg (0);
    in.read (reinterpret_cast<char*> (all.data()), (std::streamsize) bytes);

    const auto frames = samples / (std::size_t) numChannels;
    GoldenAudio out;
    for (std::size_t c = 0; c < (std::size_t) numChannels; ++c)
        out.channels.emplace_back (all.begin() + (std::ptrdiff_t) (c * frames),
                                   all.begin() + (std::ptrdiff_t) ((c + 1) * frames));
    return out;
}
} // namespace cirrus::test
