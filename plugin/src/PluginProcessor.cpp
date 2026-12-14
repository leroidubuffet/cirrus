#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters.h"

#include <cirrus/core/Version.h>
#include <cirrus/delivery/Targets.h>

namespace cirrus
{

CirrusProcessor::CirrusProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters_ (*this, nullptr, "Parameters", params::layout())
{
    auto get = [this] (const char* id) { return parameters_.getRawParameterValue (id); };
    raw_ = { get (params::limiterOn), get (params::ceiling), get (params::lookahead), get (params::release),
             get (params::adaptive), get (params::clipperOn), get (params::clipperDrive), get (params::clipperCeiling),
             get (params::clipperKnee), get (params::outputFormat), get (params::noiseShaping) };

    // The playback rules come from the delivery targets, so the preview and the delivery
    // report always agree (docs/delivery-report.md).
    for (std::size_t i = 0; i < platforms_.size(); ++i)
        if (const auto* t = delivery::findTarget (params::platformIds[i]); t != nullptr && t->normalization)
            platforms_[i] = t->normalization->playback;
}

core::ChainSettings CirrusProcessor::chainSettings() const noexcept
{
    core::ChainSettings s;
    s.limiterOn = raw_.limiterOn->load() > 0.5f;
    s.limiter = { raw_.ceiling->load(), raw_.lookahead->load(), raw_.release->load(), raw_.adaptive->load() };
    s.clipperOn = raw_.clipperOn->load() > 0.5f;
    s.clipper = { raw_.clipperCeiling->load(), raw_.clipperKnee->load(), raw_.clipperDrive->load() };
    static constexpr core::OutputFormat formats[] { core::OutputFormat::float32, core::OutputFormat::pcm24, core::OutputFormat::pcm16 };
    s.dither = { formats[juce::jlimit (0, 2, (int) raw_.outputFormat->load())], raw_.noiseShaping->load() > 0.5f };
    return s;
}

core::MonitorSettings CirrusProcessor::monitorSettings() const noexcept
{
    using Listen = core::MonitorSettings::Listen;
    core::MonitorSettings m;
    const int listen = juce::jlimit (0, 4, listen_.load());
    m.listen = listen == 0 ? Listen::output : listen == 1 ? Listen::input : Listen::delta;
    m.deltaModule = listen >= 2 ? (core::Module) (listen - 2) : core::Module::limiter;
    m.level = (core::MonitorSettings::Level) juce::jlimit (0, 2, level_.load());
    m.freeze = freeze_.load();
    m.mono = mono_.load();
    m.platform = platforms_[(std::size_t) juce::jlimit (0, 1, platform_.load())];
    return m;
}

void CirrusProcessor::setMonitoring (const Monitoring& m) noexcept
{
    listen_ = juce::jlimit (0, 4, m.listen);
    level_ = juce::jlimit (0, 2, m.level);
    platform_ = juce::jlimit (0, 1, m.platform);
    freeze_ = m.freeze;
    mono_ = m.mono;
}

void CirrusProcessor::chooseDestination (int index)
{
    if (index < 0 || index >= (int) std::size (params::platformIds))
    {
        destination_ = -1;
        return;
    }
    destination_ = index;
    platform_ = index;
    if (const auto* t = delivery::findTarget (params::platformIds[index]))
        if (auto* p = parameters_.getParameter (params::ceiling); p != nullptr && raw_.ceiling->load() > (float) t->maxTruePeakDbtp.value)
            p->setValueNotifyingHost (p->convertTo0to1 ((float) t->maxTruePeakDbtp.value));
}

CirrusProcessor::Monitoring CirrusProcessor::monitoring() const noexcept
{
    return { listen_.load(), level_.load(), platform_.load(), freeze_.load(), mono_.load() };
}

void CirrusProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    try
    {
        chain_.setSettings (chainSettings());
        chain_.prepare ({ sampleRate, samplesPerBlock, getTotalNumOutputChannels() });
        ready_ = true;
    }
    catch (const std::exception&)
    {
        ready_ = false;  // a rate the chain cannot run at: pass audio through, report no latency
    }
    setLatencySamples (ready_ ? chain_.latencySamples() : 0);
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

    if (! ready_)
        return;
    if (resetRequested_.exchange (false))
    {
        chain_.resetReadings();
        readings_.restart();
    }
    chain_.setSettings (chainSettings());
    chain_.setMonitor (monitorSettings());
    chain_.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples());
    readings_.publish (chain_, chain_.spec().numChannels, buffer.getNumSamples(), getSampleRate());
}

void CirrusProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) CIRRUS_NONBLOCKING
{
    // Bypassed, the plugin still delays by its reported latency, so the track stays in time.
    if (ready_)
        chain_.processBypassed (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples());
}

juce::AudioProcessorEditor* CirrusProcessor::createEditor()
{
    return new CirrusEditor (*this);
}

void CirrusProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("CirrusState");
    state.setProperty ("schemaVersion", stateSchemaVersion, nullptr);
    // Which build saved it (#26), for support: a session saved by a beta says so. Informational
    // only; loading never depends on it, so the schema does not change.
    state.setProperty ("savedBy", core::versionLabel(), nullptr);

    juce::ValueTree algorithms ("Algorithms");
    algorithms.setProperty ("clipper", clipperAlgorithm, nullptr);
    algorithms.setProperty ("limiter", limiterAlgorithm, nullptr);
    algorithms.setProperty ("dither", ditherAlgorithm, nullptr);
    state.appendChild (algorithms, nullptr);

    // The chain parameters, as plain values. Monitoring is not a parameter and is never saved.
    juce::ValueTree values ("Parameters");
    for (const char* id : params::saved)
        if (auto* p = parameters_.getParameter (id))
            values.setProperty (id, p->convertFrom0to1 (p->getValue()), nullptr);
    state.appendChild (values, nullptr);

    // Schema 3: the destination, by target id so the list can grow. Absent until chosen.
    if (const int d = destination_.load(); d >= 0 && d < (int) std::size (params::platformIds))
        state.setProperty ("destination", params::platformIds[d], nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void CirrusProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName ("CirrusState"))
        return;
    const auto state = juce::ValueTree::fromXml (*xml);

    // Every load starts from the defaults, so a value missing from an older state (schema 1
    // had none) gets its default rather than whatever was there before.
    for (const char* id : params::saved)
        if (auto* p = parameters_.getParameter (id))
            p->setValueNotifyingHost (p->getDefaultValue());
    // Schema 2 and later: the saved chain parameters. A newer schema loads what it knows.
    if ((int) state.getProperty ("schemaVersion", 1) >= 2)
    {
        const auto values = state.getChildWithName ("Parameters");
        for (const char* id : params::saved)
            if (auto* p = parameters_.getParameter (id); p != nullptr && values.hasProperty (id))
                p->setValueNotifyingHost (p->convertTo0to1 ((float) values.getProperty (id)));
    }

    // A session never reopens in a monitoring state.
    setMonitoring ({});

    // The destination is the user's choice: restored as saved, and not chosen if absent.
    destination_ = -1;
    const auto saved = state.getProperty ("destination").toString();
    for (int i = 0; i < (int) std::size (params::platformIds); ++i)
        if (saved == params::platformIds[i])
            destination_ = platform_ = i;
}

} // namespace cirrus

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new cirrus::CirrusProcessor();
}
