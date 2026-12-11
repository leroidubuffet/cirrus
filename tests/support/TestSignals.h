#pragma once

// Bit-exact copies of the generators in reference/cirrus_ref/signals.py.
// Integer arithmetic and power-of-two scaling only, so the samples are identical
// to Python's on every platform; the golden file signals/lcg_seed1_head pins this.

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace cirrus::test
{
inline std::vector<float> lcgNoise (int frames, std::uint32_t seed)
{
    std::vector<float> out ((std::size_t) frames);
    std::uint32_t s = seed;
    for (auto& v : out)
    {
        s = s * 1664525u + 1013904223u;
        v = (float) ((std::int32_t) (s >> 8) - (1 << 23)) * 0x1p-23f;
    }
    return out;
}

inline constexpr std::array<int, 10> programGainExponents { -1, -3, -4, -2, -7, -3, -1, -5, -13, -2 };
inline constexpr int programSegmentSeconds = 2;

/** 20 s stereo programme: LCG noise (seeds 1 and 2) stepping through ten levels. */
inline std::array<std::vector<float>, 2> program (int sampleRate)
{
    const int seg = programSegmentSeconds * sampleRate;
    const int frames = seg * (int) programGainExponents.size();
    std::array<std::vector<float>, 2> out { lcgNoise (frames, 1), lcgNoise (frames, 2) };
    for (int i = 0; i < frames; ++i)
    {
        const float gain = std::ldexp (1.0f, programGainExponents[(std::size_t) (i / seg)]);
        out[0][(std::size_t) i] *= gain;
        out[1][(std::size_t) i] *= gain;
    }
    return out;
}
} // namespace cirrus::test
