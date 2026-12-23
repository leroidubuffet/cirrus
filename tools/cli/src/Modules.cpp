#include "Modules.h"

#include <cirrus/core/Chain.h>
#include <cirrus/core/Clipper.h>
#include <cirrus/core/Compressor.h>
#include <cirrus/core/Equalizer.h>
#include <cirrus/core/Limiter.h>
#include <cirrus/core/MultibandCompressor.h>
#include <cirrus/core/OversampledBlock.h>
#include <cirrus/core/TruePeakLimiter.h>

#include <algorithm>
#include <memory>
#include <vector>

namespace cirrus::cli
{
std::map<std::string, Module> makeModules()
{
    auto chain = std::make_shared<core::Chain>();
    // The shared oversampled block with nothing inside: measures the conversion alone.
    const auto oversample = [] (core::OversamplingMode mode, const char* description)
    {
        auto block = std::make_shared<core::OversampledBlock>();
        return Module { description,
                        [block, mode] (const Audio& a, int blockSize)
                        {
                            block->prepare (a.sampleRate, blockSize, a.numChannels(), mode);
                            return block->latencySamples();
                        },
                        [block] (float* const* ch, int, int s) { block->process (ch, s, [] (float* const*, int, int) {}); } };
    };
    // The clipper at -1 dBFS inside the linear-phase block, as the delivery chain will run it.
    const auto clip = [] (double knee, const char* description)
    {
        auto block = std::make_shared<core::OversampledBlock>();
        auto clipper = std::make_shared<core::Clipper>();
        return Module { description,
                        [block, clipper, knee] (const Audio& a, int blockSize)
                        {
                            block->prepare (a.sampleRate, blockSize, a.numChannels(), core::OversamplingMode::linearPhase,
                                            core::Clipper::latencyOversampled);
                            clipper->prepare (a.numChannels());
                            clipper->setSettings ({ -1.0, knee, 0.0 });
                            return block->latencySamples();
                        },
                        [block, clipper] (float* const* ch, int, int s)
                        { block->process (ch, s, [&] (float* const* os, int c, int n) { clipper->process (os, c, n); }); } };
    };
    // The wideband compressor at the base rate, as the dynamics section will run it.
    const auto compress = [] (core::CompressorSettings settings, const char* description)
    {
        auto compressor = std::make_shared<core::Compressor>();
        return Module { description,
                        [compressor, settings] (const Audio& a, int)
                        {
                            compressor->prepare (a.sampleRate, a.numChannels());
                            compressor->setSettings (settings);
                            compressor->reset();
                            return compressor->latencySamples();
                        },
                        [compressor] (float* const* ch, int c, int s) { compressor->process (ch, c, s); } };
    };
    core::CompressorSettings fast;
    fast.thresholdDb = -30.0;
    fast.ratio = 8.0;
    fast.kneeDb = 0.0;
    fast.attackMs = 1.0;
    fast.releaseMs = 50.0;
    fast.adaptive = 0.0;
    fast.rmsMs = 0.0;
    core::CompressorSettings peak;
    peak.rmsMs = 0.0;
    // A gentle mastering curve, so the EQ can be rendered from the command line.
    core::EqSettings curve;
    curve.bands[0] = { true, core::EqKind::highPass, 25.0, 0.0, 0.7071, core::EqPlacement::stereo };
    curve.bands[1] = { true, core::EqKind::lowShelf, 100.0, 1.0, 0.7, core::EqPlacement::mid };
    curve.bands[2] = { true, core::EqKind::bell, 300.0, -1.5, 1.0, core::EqPlacement::stereo };
    curve.bands[3] = { true, core::EqKind::bell, 4000.0, 1.0, 0.8, core::EqPlacement::side };
    curve.bands[4] = { true, core::EqKind::highShelf, 12000.0, 2.0, 0.7, core::EqPlacement::stereo };
    auto equalizer = std::make_shared<core::Equalizer>();
    auto linearEqualizer = std::make_shared<core::Equalizer>();
    auto multiband = std::make_shared<core::MultibandCompressor>();
    auto multibandLinear = std::make_shared<core::MultibandCompressor>();
    auto limiter = std::make_shared<core::Limiter>();
    auto truePeakLimiter = std::make_shared<core::TruePeakLimiter>();
    return {
        { "limit-tp", Module { "Delivery limiter: -1 dBTP ceiling (8x detection, safety stage), 5 ms lookahead, 40 ms release, adaptive",
                               [truePeakLimiter] (const Audio& a, int blockSize)
                               {
                                   truePeakLimiter->prepare (a.sampleRate, blockSize, a.numChannels());
                                   truePeakLimiter->setSettings ({});
                                   return truePeakLimiter->latencySamples();
                               },
                               [truePeakLimiter] (float* const* ch, int c, int s) { truePeakLimiter->process (ch, c, s); } } },
        { "limit", Module { "Sample-peak limiter: ceiling -1 dBFS, 5 ms lookahead, 40 ms release, adaptive",
                            [limiter] (const Audio& a, int)
                            {
                                limiter->prepare (a.sampleRate, a.numChannels());
                                limiter->setSettings ({});
                                return limiter->latencySamples();
                            },
                            [limiter] (float* const* ch, int c, int s) { limiter->process (ch, c, s); } } },
        { "compress", compress ({}, "Wideband compressor with its defaults: -18 dB, 2:1, 6 dB knee, 30 ms attack, "
                                    "200 ms release, adaptive, 5 ms RMS detector") },
        { "compress-peak", compress (peak, "Wideband compressor with its defaults but the peak detector") },
        { "compress-fast", compress (fast, "Wideband compressor, fast and hard: -30 dB, 8:1, no knee, 1 ms attack, "
                                           "50 ms release, peak detector") },
        { "eq", Module { "Parametric EQ, a gentle mastering curve: high-pass 25 Hz, low shelf +1 dB at 100 Hz (mid), "
                         "bell -1.5 dB at 300 Hz, bell +1 dB at 4 kHz (side), high shelf +2 dB at 12 kHz",
                         [equalizer, curve] (const Audio& a, int)
                         {
                             equalizer->prepare (a.sampleRate, a.numChannels());
                             equalizer->setSettings (curve);
                             equalizer->reset();
                             return equalizer->latencySamples();
                         },
                         [equalizer] (float* const* ch, int c, int s) { equalizer->process (ch, c, s); } } },
        { "eq-linear", Module { "The eq curve in linear phase: each band's magnitude, no phase, about 107 ms latency",
                                [linearEqualizer, curve] (const Audio& a, int)
                                {
                                    linearEqualizer->prepare (a.sampleRate, a.numChannels(), core::EqPhase::linear);
                                    linearEqualizer->setSettings (curve);
                                    linearEqualizer->reset();
                                    return linearEqualizer->latencySamples();
                                },
                                [linearEqualizer] (float* const* ch, int c, int s) { linearEqualizer->process (ch, c, s); } } },
        { "multiband", Module { "Multiband compressor with its defaults: LR4 crossovers at 150 and 2500 Hz, three bands "
                                "with the wideband defaults (20 ms RMS in the low band)",
                                [multiband] (const Audio& a, int)
                                {
                                    multiband->prepare (a.sampleRate, a.numChannels());
                                    multiband->setSettings ({});
                                    multiband->reset();
                                    return multiband->latencySamples();
                                },
                                [multiband] (float* const* ch, int c, int s) { multiband->process (ch, c, s); } } },
        { "multiband-linear", Module { "Multiband compressor with its defaults on linear-phase crossovers (about 107 ms latency)",
                                       [multibandLinear] (const Audio& a, int)
                                       {
                                           multibandLinear->prepare (a.sampleRate, a.numChannels(), core::CrossoverPhase::linear);
                                           multibandLinear->setSettings ({});
                                           multibandLinear->reset();
                                           return multibandLinear->latencySamples();
                                       },
                                       [multibandLinear] (float* const* ch, int c, int s) { multibandLinear->process (ch, c, s); } } },
        { "clip-hard", clip (0.0, "Hard clipper at -1 dBFS with ADAA, inside the linear-phase oversampled block") },
        { "clip-soft", clip (0.5, "Soft clipper (knee 0.5) at -1 dBFS with ADAA, inside the linear-phase oversampled block") },
        { "oversample-linear", oversample (core::OversamplingMode::linearPhase,
                                           "Oversampled block, linear phase, nothing inside (conversion only)") },
        { "oversample-iir", oversample (core::OversamplingMode::lowLatency,
                                        "Oversampled block, low latency IIR, nothing inside (conversion only)") },
        { "chain",
          { "The delivery chain with its defaults: true-peak limiter at -1 dBTP (clipper off, float output)",
            [chain] (const Audio& a, int blockSize)
            {
                chain->prepare ({ a.sampleRate, blockSize, a.numChannels() });
                return chain->latencySamples();
            },
            [chain] (float* const* ch, int n, int s) { chain->process (ch, n, s); } } },
    };
}

Audio runModule (Module& module, const Audio& in, int blockSize)
{
    const int latency = module.prepare (in, blockSize);
    const int numChannels = in.numChannels();
    const int total = in.numFrames() + latency;

    Audio work = in;
    for (auto& c : work.channels)
        c.resize ((std::size_t) total, 0.0f);  // flush the latency out with silence

    std::vector<float*> ptrs ((std::size_t) numChannels);
    for (int start = 0; start < total; start += blockSize)
    {
        const int n = std::min (blockSize, total - start);
        for (int c = 0; c < numChannels; ++c)
            ptrs[(std::size_t) c] = work.channels[(std::size_t) c].data() + start;
        module.process (ptrs.data(), numChannels, n);
    }

    for (auto& c : work.channels)
        c.erase (c.begin(), c.begin() + latency);
    return work;
}
} // namespace cirrus::cli
