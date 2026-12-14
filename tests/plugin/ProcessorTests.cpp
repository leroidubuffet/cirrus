#include "PluginProcessor.h"

#include <cirrus/core/LoudnessMeter.h>
#include <cirrus/core/Version.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <random>
#include <vector>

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

} // namespace

TEST_CASE ("Processor holds the ceiling at a constant latency", "[plugin]")
{
    constexpr int blockSize = 256;
    constexpr int numBlocks = 400;

    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        INFO (sampleRate << " Hz");
        cirrus::CirrusProcessor processor;
        processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
        processor.prepareToPlay (sampleRate, blockSize);
        REQUIRE (processor.chainReady());
        const int latency = processor.getLatencySamples();
        CHECK (latency > 0);

        cirrus::core::LoudnessMeter meter;
        meter.prepare (sampleRate, 2);
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        for (int block = 0; block < numBlocks; ++block)
        {
            fillNoise (buffer, (unsigned) block);  // full-scale noise: far over the -1 dBTP default
            buffer.applyGain (2.0f);
            processor.processBlock (buffer, midi);
            meter.process (buffer.getArrayOfReadPointers(), blockSize);
        }
        CHECK (meter.truePeak() <= -1.0);

        // Changing settings never changes the latency (ADR 0002).
        processor.parameters().getParameter ("clipper_on")->setValueNotifyingHost (1.0f);
        processor.parameters().getParameter ("lookahead")->setValueNotifyingHost (0.0f);
        processor.processBlock (buffer, midi);
        CHECK (processor.getLatencySamples() == latency);
        processor.releaseResources();
    }
}

TEST_CASE ("Bypassed, the processor delays by its latency", "[plugin]")
{
    constexpr int blockSize = 128;
    cirrus::CirrusProcessor processor;
    processor.setPlayConfigDetails (2, 2, 48000.0, blockSize);
    processor.prepareToPlay (48000.0, blockSize);
    const int latency = processor.getLatencySamples();

    std::vector<float> in, out;
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    for (int block = 0; block < 20; ++block)
    {
        fillNoise (buffer, (unsigned) block + 100);
        in.insert (in.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + blockSize);
        processor.processBlockBypassed (buffer, midi);
        out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + blockSize);
    }
    // Bit for bit: memcmp, since -Wfloat-equal rightly flags == on floats elsewhere.
    CHECK (std::memcmp (out.data() + latency, in.data(), sizeof (float) * (in.size() - (std::size_t) latency)) == 0);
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
    auto& p = processor.parameters();
    p.getParameter ("ceiling")->setValueNotifyingHost (p.getParameter ("ceiling")->convertTo0to1 (-2.5f));
    p.getParameter ("clipper_on")->setValueNotifyingHost (1.0f);
    p.getParameter ("output_format")->setValueNotifyingHost (1.0f);  // PCM 16-bit
    processor.setMonitoring ({ 2, 1, 1, true, true });                       // a monitoring state

    juce::MemoryBlock saved;
    processor.getStateInformation (saved);
    REQUIRE (saved.getSize() > 0);
    // The build that saved it is recorded (#26).
    const auto savedXml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
    REQUIRE (savedXml != nullptr);
    CHECK (savedXml->getStringAttribute ("savedBy") == juce::String (cirrus::core::versionLabel()));

    cirrus::CirrusProcessor other;
    other.setStateInformation (saved.getData(), (int) saved.getSize());
    auto& q = other.parameters();
    CHECK (q.getRawParameterValue ("ceiling")->load() == Catch::Approx (-2.5f));
    CHECK (q.getRawParameterValue ("clipper_on")->load() == Catch::Approx (1.0f));
    CHECK ((int) q.getRawParameterValue ("output_format")->load() == 2);
    CHECK (other.monitoring().listen == 0);  // monitoring is never restored
    CHECK (other.monitoring().level == 0);
    CHECK_FALSE (other.monitoring().mono);

    juce::MemoryBlock again;
    other.getStateInformation (again);
    CHECK (saved == again);

    // Loading a state resets everything it does not mention.
    processor.setStateInformation (saved.getData(), (int) saved.getSize());
    const char v1[] = "<?xml version=\"1.0\"?><CirrusState schemaVersion=\"1\"/>";
    auto xml = juce::parseXML (juce::String (v1));
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*xml, old);
    processor.setStateInformation (old.getData(), (int) old.getSize());
    CHECK (p.getRawParameterValue ("ceiling")->load() == Catch::Approx (-1.0f));
    CHECK (p.getRawParameterValue ("clipper_on")->load() == Catch::Approx (0.0f));
    CHECK (processor.monitoring().listen == 0);  // loading resets monitoring, here set before saving

    const char garbage[] = "not a cirrus state";
    processor.setStateInformation (garbage, (int) sizeof (garbage));
    processor.setStateInformation (nullptr, 0);
}
