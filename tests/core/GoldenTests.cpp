#include "Golden.h"

#include <cirrus/core/Chain.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstring>

TEST_CASE ("Golden signals load with the expected shape", "[golden]")
{
    const auto sine = cirrus::test::loadGolden ("signals/sine_997hz_m20dbfs_48k", 2);
    CHECK (sine.numChannels() == 2);
    CHECK (sine.numFrames() == 12000);

    // -20 dBFS peak is 0.1 in linear gain.
    const auto peak = *std::max_element (sine.channels[0].begin(), sine.channels[0].end());
    CHECK (peak > 0.0999f);
    CHECK (peak <= 0.1f);
}

TEST_CASE ("Chain with every module off delays golden signals exactly", "[golden][chain]")
{
    const auto [name, sampleRate] = GENERATE (table<const char*, double> ({
        { "signals/sine_997hz_m20dbfs_48k", 48000.0 },
        { "signals/noise_m12dbfs_44k1", 44100.0 },
    }));

    auto audio = cirrus::test::loadGolden (name, 2);
    const auto expected = audio.channels;

    cirrus::core::Chain chain;
    cirrus::core::ChainSettings off;
    off.limiterOn = false;  // clipper off by default, no dither for float output
    chain.setSettings (off);
    chain.prepare ({ sampleRate, 512, 2 });
    const auto d = (std::size_t) chain.latencySamples();
    REQUIRE (d > 0);

    auto ptrs = audio.pointers();
    for (int start = 0; start < audio.numFrames(); start += 512)
    {
        const int n = std::min (512, audio.numFrames() - start);
        float* block[2] { ptrs[0] + start, ptrs[1] + start };
        chain.process (block, 2, n);
    }

    for (std::size_t c = 0; c < 2; ++c)
        CHECK (std::memcmp (audio.channels[c].data() + d, expected[c].data(),
                            sizeof (float) * (expected[c].size() - d)) == 0);
}
