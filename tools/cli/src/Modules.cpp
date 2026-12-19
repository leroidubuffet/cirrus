#include "Modules.h"

#include <cirrus/core/Chain.h>
#include <cirrus/core/Clipper.h>
#include <cirrus/core/Limiter.h>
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
