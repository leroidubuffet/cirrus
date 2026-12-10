#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace cirrus
{

CirrusProcessor::CirrusProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

void CirrusProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    chain_.prepare ({ sampleRate, samplesPerBlock, getTotalNumOutputChannels() });
    setLatencySamples (chain_.latencySamples());
}

void CirrusProcessor::releaseResources() {}

bool CirrusProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == out;
}

void CirrusProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) CIRRUS_NONBLOCKING
{
    juce::ScopedNoDenormals noDenormals;

    for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    chain_.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples());
}

juce::AudioProcessorEditor* CirrusProcessor::createEditor()
{
    return new CirrusEditor (*this);
}

void CirrusProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("CirrusState");
    state.setProperty ("schemaVersion", stateSchemaVersion, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void CirrusProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName ("CirrusState"))
        return;

    // Nothing to restore yet. Later schema versions migrate forward here (ADR 0004).
}

} // namespace cirrus

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new cirrus::CirrusProcessor();
}
