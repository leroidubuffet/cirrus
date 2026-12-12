#pragma once

#include "Readings.h"

#include <cirrus/core/Chain.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

namespace cirrus
{

class CirrusProcessor final : public juce::AudioProcessor
{
public:
    /** Version of the saved state layout (ADR 0004). 2: chain parameters (issue #24).
        3: the destination (issue #25). */
    static constexpr int stateSchemaVersion = 3;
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

    /** Monitoring (issue #24): what reaches the speakers. Not a host parameter and never saved;
        any thread may set it. listen: 0 output, 1 input, 2 + n the delta of core::Module n.
        level: core::MonitorSettings::Level. platform: index into params::platformChoices. */
    struct Monitoring
    {
        int listen = 0, level = 0, platform = 0;
        bool freeze = false, mono = false;
    };
    void setMonitoring (const Monitoring& m) noexcept;
    Monitoring monitoring() const noexcept;
    /** Where the master is going (issue #25): an index into params::platformIds, or -1 before
        the user has chosen. Saved with the session, because it is the user's intent; it sets
        what the Issues panel checks against and which platform the preview plays. */
    int destination() const noexcept { return destination_.load(); }
    /** Message thread. Also lowers the limiter ceiling to the destination's true-peak limit
        if it is set higher, and points the platform preview at the destination. */
    void chooseDestination (int index);

    /** Message thread: a copy of the meters and checks for the editor. */
    Readings takeReadings() noexcept { return readings_.take(); }
    /** Any thread: start the meters and translation checks again, at the next block. */
    void resetMeters() noexcept { resetRequested_ = true; }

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
    } raw_ {};

    std::atomic<int> listen_ { 0 }, level_ { 0 }, platform_ { 0 };
    std::atomic<bool> freeze_ { false }, mono_ { false };
    std::atomic<int> destination_ { -1 };
    std::atomic<bool> resetRequested_ { false };
    LiveReadings readings_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CirrusProcessor)
};

} // namespace cirrus
