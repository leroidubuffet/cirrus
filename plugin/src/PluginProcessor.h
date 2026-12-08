#pragma once

#include <cirrus/core/Chain.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace cirrus
{

class CirrusProcessor final : public juce::AudioProcessor
{
public:
    /** Version of the saved state layout (ADR 0004). */
    static constexpr int stateSchemaVersion = 1;

    CirrusProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) CIRRUS_NONBLOCKING override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

private:
    core::Chain chain_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CirrusProcessor)
};

} // namespace cirrus
