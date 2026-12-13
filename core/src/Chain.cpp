#include "cirrus/core/Chain.h"

#include <algorithm>
#include <cmath>

namespace cirrus::core
{
namespace
{
    void allocate (std::vector<std::vector<float>>& buf, std::vector<float*>& ptrs, int channels, int frames)
    {
        buf.assign ((std::size_t) channels, std::vector<float> ((std::size_t) frames, 0.0f));
        ptrs.clear();
        for (auto& b : buf)
            ptrs.push_back (b.data());
    }

    void copy (const float* const* from, float* const* to, int channels, int n) noexcept CIRRUS_NONBLOCKING
    {
        for (int c = 0; c < channels; ++c)
            std::copy (from[c], from[c] + n, to[c]);
    }

    float fromDb (double db) noexcept CIRRUS_NONBLOCKING
    {
        return (float) std::pow (10.0, db / 20.0);
    }
} // namespace

void Chain::prepare (const ProcessSpec& spec)
{
    spec_ = spec;
    const int ch = spec.numChannels;

    clipperBlock_.prepare (spec.sampleRate, spec.maxBlockSize, ch, OversamplingMode::linearPhase, Clipper::latencyOversampled);
    clipper_.prepare (ch);
    limiter_.prepare (spec.sampleRate, spec.maxBlockSize, ch);
    dither_.prepare (spec.sampleRate, ch);

    moduleLatency_ = { clipperBlock_.latencySamples(), limiter_.latencySamples(), 0 };
    latency_ = 0;
    for (int l : moduleLatency_)
        latency_ += l;

    // A module's delta lines up with the chain output: its input waits for the module and
    // everything after it, its output for everything after it.
    int after = latency_;
    for (std::size_t k = 0; k < (std::size_t) numModules; ++k)
    {
        const int own = moduleLatency_[k];
        bypass_[k].prepare (ch, own);
        deltaIn_[k].prepare (ch, after);
        after -= own;
        deltaOut_[k].prepare (ch, after);
    }
    dry_.prepare (ch, latency_);
    fadeStep_ = (float) (1.0 / std::max (1.0, switchFadeSeconds * spec.sampleRate));

    inputMeter_.prepare (spec.sampleRate, ch);
    outputMeter_.prepare (spec.sampleRate, ch);
    translation_.prepare (spec.sampleRate, ch);

    allocate (dryBuf_, dryPtr_, ch, spec.maxBlockSize);
    allocate (moduleIn_, moduleInPtr_, ch, spec.maxBlockSize);
    allocate (delta_, deltaPtr_, ch, spec.maxBlockSize);
    allocate (deltaTmp_, deltaTmpPtr_, ch, spec.maxBlockSize);
    allocate (bypassed_, bypassedPtr_, ch, spec.maxBlockSize);

    setSettings (settings_);
    reset();
}

void Chain::reset() noexcept
{
    clipperBlock_.reset();
    clipper_.reset();
    limiter_.reset();
    dither_.reset();
    for (std::size_t k = 0; k < (std::size_t) numModules; ++k)
    {
        bypass_[k].reset();
        deltaIn_[k].reset();
        deltaOut_[k].reset();
    }
    dry_.reset();
    syncSwitches();
    inputMeter_.reset();
    outputMeter_.reset();
    translation_.reset();
    matchDb_ = platformInDb_ = platformOutDb_ = 0.0;
    appliedGain_ = 1.0f;
    inPeak_.fill (0.0f);
    outPeak_.fill (0.0f);
}

void Chain::resetReadings() noexcept CIRRUS_NONBLOCKING
{
    inputMeter_.reset();
    outputMeter_.reset();
    translation_.reset();
}

void Chain::setSettings (const ChainSettings& settings) noexcept
{
    settings_ = settings;
    clipper_.setSettings (settings.clipper);
    limiter_.setSettings (settings.limiter);
    dither_.setSettings (settings.dither);
}

void Chain::setMonitor (const MonitorSettings& monitor) noexcept
{
    monitor_ = monitor;
}

bool Chain::moduleOn (Module m) const noexcept
{
    return m == Module::clipper ? settings_.clipperOn : m == Module::limiter ? settings_.limiterOn : true;
}

void Chain::restartModule (Module m) noexcept
{
    if (m == Module::clipper)
    {
        clipperBlock_.reset();
        clipper_.reset();
    }
    else if (m == Module::limiter)
    {
        limiter_.reset();
    }
}

void Chain::syncSwitches() noexcept
{
    // After prepare or reset: every module settled where its setting says, nothing in flight.
    for (std::size_t k = 0; k < (std::size_t) numModules; ++k)
    {
        const bool on = moduleOn ((Module) k);
        switches_[k] = { on, 0, on ? 1.0f : 0.0f };
    }
}

void Chain::runModule (Module m, float* const* io, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING
{
    if (m == Module::dither)
    {
        dither_.process (io, numChannels, numSamples);  // does nothing for float output
        return;
    }
    const auto k = (std::size_t) m;
    auto& s = switches_[k];
    const bool on = moduleOn (m);

    // The delay that stands in for the module always runs, so it holds the audio in flight.
    bypass_[k].process (io, bypassedPtr_.data(), numChannels, numSamples);
    if (on && ! s.running)
    {
        // Restart: the module's state is stale. Its output is valid once everything it
        // depends on came in after the restart: twice its latency covers its filters.
        restartModule (m);
        s.running = true;
        s.warm = 2 * moduleLatency_[k];
    }
    if (! s.running)
    {
        copy (bypassedPtr_.data(), io, numChannels, numSamples);
        return;
    }

    if (m == Module::clipper)
        clipperBlock_.process (io, numSamples, [this] (float* const* os, int c, int n) { clipper_.process (os, c, n); });
    else
        limiter_.process (io, numChannels, numSamples);
    if (on && s.warm == 0 && s.mix >= 1.0f)
        return;  // settled on: the module's output exactly

    for (int i = 0; i < numSamples; ++i)
    {
        if (s.warm > 0)
            --s.warm;
        else
            s.mix = on ? std::min (1.0f, s.mix + fadeStep_) : std::max (0.0f, s.mix - fadeStep_);
        for (int c = 0; c < numChannels; ++c)
            io[c][i] = bypassedPtr_[(std::size_t) c][(std::size_t) i] + s.mix * (io[c][i] - bypassedPtr_[(std::size_t) c][(std::size_t) i]);
    }
    if (! on && s.mix <= 0.0f)
        s.running = false;  // faded out: the delay line alone from the next block
}

void Chain::updateGains (int numSamples) noexcept CIRRUS_NONBLOCKING
{
    if (monitor_.freeze)
        return;
    const double alpha = 1.0 - std::exp (-(double) numSamples / (gainSmoothingSeconds * spec_.sampleRate));

    // The match follows B to A. It holds while listening to A, so switching A/B never moves it.
    if (monitor_.listen != MonitorSettings::Listen::input)
    {
        const double a = inputMeter_.shortTerm(), b = outputMeter_.shortTerm();
        if (a > matchGateLufs && b > matchGateLufs)
            matchDb_ += alpha * ((a - b) - matchDb_);
    }

    const double in = normalizationGainDb (inputMeter_.integrated(), inputMeter_.truePeak(), monitor_.platform);
    const double out = normalizationGainDb (outputMeter_.integrated(), outputMeter_.truePeak(), monitor_.platform);
    platformInDb_ += alpha * (in - platformInDb_);
    platformOutDb_ += alpha * (out - platformOutDb_);
}

void Chain::process (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING
{
    if (numChannels < spec_.numChannels || spec_.numChannels > 8)
        return;  // prepared for more channels than it was given: leave the audio alone
    // Hosts may send more than they announced: work through it in prepared-size pieces.
    float* piece[8];
    inPeak_.fill (0.0f);
    outPeak_.fill (0.0f);
    for (int start = 0; start < numSamples; start += spec_.maxBlockSize)
    {
        for (int c = 0; c < spec_.numChannels; ++c)
            piece[c] = channels[c] + start;
        processPiece (piece, std::min (spec_.maxBlockSize, numSamples - start));
    }
}

void Chain::processPiece (float* const* channels, int n) noexcept CIRRUS_NONBLOCKING
{
    const int ch = spec_.numChannels;

    copy (channels, dryPtr_.data(), ch, n);
    inputMeter_.process (dryPtr_.data(), n);
    auto peakInto = [n] (const float* x, float& peak) noexcept
    {
        for (int i = 0; i < n; ++i)
            peak = std::max (peak, std::abs (x[i]));
    };
    for (int c = 0; c < ch; ++c)
        peakInto (channels[c], inPeak_[(std::size_t) c]);

    const bool wantDelta = monitor_.listen == MonitorSettings::Listen::delta;
    for (std::size_t k = 0; k < (std::size_t) numModules; ++k)
    {
        copy (channels, moduleInPtr_.data(), ch, n);
        runModule ((Module) k, channels, ch, n);
        deltaIn_[k].process (moduleInPtr_.data(), moduleInPtr_.data(), ch, n);
        // Every delta line runs all the time, so changing which delta is heard is clean.
        const bool selected = wantDelta && (Module) k == monitor_.deltaModule;
        deltaOut_[k].process (channels, selected ? deltaPtr_.data() : deltaTmpPtr_.data(), ch, n);
        if (selected)
            for (int c = 0; c < ch; ++c)
                for (int i = 0; i < n; ++i)
                    delta_[(std::size_t) c][(std::size_t) i] -= moduleIn_[(std::size_t) c][(std::size_t) i];
    }

    outputMeter_.process (channels, n);
    translation_.process (channels, n);
    for (int c = 0; c < ch; ++c)
        peakInto (channels[c], outPeak_[(std::size_t) c]);
    dry_.process (dryPtr_.data(), dryPtr_.data(), ch, n);
    updateGains (n);

    using Listen = MonitorSettings::Listen;
    using Level = MonitorSettings::Level;
    float target = 1.0f;
    if (monitor_.listen == Listen::input)
    {
        copy (dryPtr_.data(), channels, ch, n);
        if (monitor_.level == Level::platform)
            target = fromDb (platformInDb_);
    }
    else if (monitor_.listen == Listen::delta)
    {
        copy (deltaPtr_.data(), channels, ch, n);
    }
    else if (monitor_.level == Level::matched)
        target = fromDb (matchDb_);
    else if (monitor_.level == Level::platform)
        target = fromDb (platformOutDb_);

    // Ramp from the last gain to this one across the block: no zipper noise.
    if (target != 1.0f || appliedGain_ != 1.0f)
    {
        const float step = (target - appliedGain_) / (float) n;
        for (int c = 0; c < ch; ++c)
        {
            float g = appliedGain_;
            for (int i = 0; i < n; ++i)
            {
                g += step;
                channels[c][i] *= g;
            }
        }
    }
    appliedGain_ = target;

    if (monitor_.mono && ch >= 2)
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (channels[0][i] + channels[1][i]);
            channels[0][i] = channels[1][i] = m;
        }
}

void Chain::processBypassed (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING
{
    // Run the whole chain, so its state stays current, and hear the input delayed by the
    // latency: the A path of the monitor, at unity, in stereo.
    const auto saved = monitor_;
    monitor_.listen = MonitorSettings::Listen::input;
    monitor_.level = MonitorSettings::Level::off;
    monitor_.mono = false;
    process (channels, numChannels, numSamples);
    monitor_ = saved;
}

} // namespace cirrus::core
