#include <cirrus/core/Chain.h>
#include <cirrus/core/Version.h>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstring>
#include <random>
#include <vector>

TEST_CASE ("Chain passes audio through bit for bit", "[chain]")
{
    constexpr int numChannels = 2;
    constexpr int numSamples = 4096;

    std::mt19937 rng (1234);
    std::uniform_real_distribution<float> dist (-1.0f, 1.0f);

    std::vector<float> left (numSamples), right (numSamples);
    for (int i = 0; i < numSamples; ++i)
    {
        left[(size_t) i] = dist (rng);
        right[(size_t) i] = dist (rng);
    }

    const auto expectedLeft = left;
    const auto expectedRight = right;

    cirrus::core::Chain chain;
    chain.prepare ({ 48000.0, 512, numChannels });

    std::array<float*, numChannels> ptrs { left.data(), right.data() };
    for (int start = 0; start < numSamples; start += 512)
    {
        std::array<float*, numChannels> block { ptrs[0] + start, ptrs[1] + start };
        chain.process (block.data(), numChannels, 512);
    }

    CHECK (std::memcmp (left.data(), expectedLeft.data(), sizeof (float) * numSamples) == 0);
    CHECK (std::memcmp (right.data(), expectedRight.data(), sizeof (float) * numSamples) == 0);
}

TEST_CASE ("Chain reports zero latency while it is a pass-through", "[chain]")
{
    cirrus::core::Chain chain;
    chain.prepare ({ 96000.0, 64, 2 });
    CHECK (chain.latencySamples() == 0);
    CHECK (chain.spec().sampleRate == 96000.0);
}

TEST_CASE ("Version string matches the project version", "[version]")
{
    CHECK (std::strcmp (cirrus::core::versionString(), "0.1.0") == 0);
}
