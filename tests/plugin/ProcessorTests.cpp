#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <random>

namespace
{

void fillNoise (juce::AudioBuffer<float>& buffer, unsigned seed)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> dist (-1.0f, 1.0f);

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            buffer.setSample (ch, i, dist (rng));
}

bool buffersAreIdentical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    const auto bytes = sizeof (float) * (size_t) a.getNumSamples();

    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        if (std::memcmp (a.getReadPointer (ch), b.getReadPointer (ch), bytes) != 0)
            return false;

    return true;
}

} // namespace

TEST_CASE ("Processor passes audio through bit for bit", "[plugin]")
{
    constexpr int blockSize = 256;
    constexpr int numBlocks = 64;

    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        cirrus::CirrusProcessor processor;
        processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
        processor.prepareToPlay (sampleRate, blockSize);

        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        for (int block = 0; block < numBlocks; ++block)
        {
            fillNoise (buffer, (unsigned) block);
            const juce::AudioBuffer<float> expected (buffer);

            processor.processBlock (buffer, midi);
            REQUIRE (buffersAreIdentical (buffer, expected));
        }

        CHECK (processor.getLatencySamples() == 0);
        processor.releaseResources();
    }
}

TEST_CASE ("Processor accepts mono and stereo only", "[plugin]")
{
    cirrus::CirrusProcessor processor;

    juce::AudioProcessor::BusesLayout stereo, mono, surround;
    stereo.inputBuses.add (juce::AudioChannelSet::stereo());
    stereo.outputBuses.add (juce::AudioChannelSet::stereo());
    mono.inputBuses.add (juce::AudioChannelSet::mono());
    mono.outputBuses.add (juce::AudioChannelSet::mono());
    surround.inputBuses.add (juce::AudioChannelSet::create5point1());
    surround.outputBuses.add (juce::AudioChannelSet::create5point1());

    CHECK (processor.checkBusesLayoutSupported (stereo));
    CHECK (processor.checkBusesLayoutSupported (mono));
    CHECK_FALSE (processor.checkBusesLayoutSupported (surround));
}

TEST_CASE ("State round-trips and ignores garbage", "[plugin][state]")
{
    cirrus::CirrusProcessor processor;

    juce::MemoryBlock saved;
    processor.getStateInformation (saved);
    REQUIRE (saved.getSize() > 0);
    processor.setStateInformation (saved.getData(), (int) saved.getSize());

    juce::MemoryBlock again;
    processor.getStateInformation (again);
    CHECK (saved == again);

    const char garbage[] = "not a cirrus state";
    processor.setStateInformation (garbage, (int) sizeof (garbage));
    processor.setStateInformation (nullptr, 0);
}
