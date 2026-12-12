#pragma once

#include <cirrus/core/Chain.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

namespace cirrus
{

class CirrusProcessor final : public juce::AudioProcessor
{
public:
    /** Version of the saved state layout (ADR 0004). 2: chain parameters (issue #24). */
    static constexpr int stateSchemaVersion = 2;
    /** Algorithm version of each module, saved with the state (ADR 0004). */
    static constexpr int clipperAlgorithm = 1, limiterAlgorithm = 1, ditherAlgorithm = 1;

    CirrusProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) CIRRUS_NONBLOCKING override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) CIRRUS_NONBLOCKING override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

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

    juce::AudioProcessorValueTreeState& parameters() noexcept { return parameters_; }
    /** False if the chain could not be prepared at this rate: audio then passes through. */
    bool chainReady() const noexcept { return ready_; }

private:
    core::ChainSettings chainSettings() const noexcept;
    core::MonitorSettings monitorSettings() const noexcept;

    juce::AudioProcessorValueTreeState parameters_;
    core::Chain chain_;
    bool ready_ = false;
    std::array<core::PlaybackNormalization, 2> platforms_ {};  // from cirrus::delivery, by platform choice

    struct Raw
    {
        std::atomic<float>* limiterOn;
        std::atomic<float>* ceiling;
        std::atomic<float>* lookahead;
        std::atomic<float>* release;
        std::atomic<float>* adaptive;
        std::atomic<float>* clipperOn;
        std::atomic<float>* clipperDrive;
        std::atomic<float>* clipperCeiling;
        std::atomic<float>* clipperKnee;
        std::atomic<float>* outputFormat;
        std::atomic<float>* noiseShaping;
        std::atomic<float>* listen;
        std::atomic<float>* level;
        std::atomic<float>* platform;
        std::atomic<float>* freeze;
    } raw_ {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CirrusProcessor)
};

} // namespace cirrus
