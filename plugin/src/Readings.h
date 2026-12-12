#pragma once

// What the editor shows, handed from the audio thread to the message thread without locks
// (issue #25). The audio thread publishes after each block; the editor takes a copy per frame.

#include <cirrus/core/Chain.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace cirrus
{
/** A copy of the readings, for the editor. */
struct Readings
{
    std::array<float, 2> inPeak {}, outPeak {};  ///< highest sample since the last take
    double inShortTerm = -HUGE_VAL, inIntegrated = -HUGE_VAL, inTruePeak = -HUGE_VAL;
    double outMomentary = -HUGE_VAL, outShortTerm = -HUGE_VAL, outIntegrated = -HUGE_VAL, outTruePeak = -HUGE_VAL;
    double reductionDb = 0.0;     ///< limiter gain reduction, most since the last take (0 or less)
    double seconds = 0.0;         ///< audio measured since the meters were reset
    core::TranslationReading translation;
};

class LiveReadings
{
public:
    /** Audio thread, after the chain has processed a block. */
    void publish (const core::Chain& chain, int numChannels, int numSamples, double sampleRate) noexcept CIRRUS_NONBLOCKING
    {
        for (int c = 0; c < 2; ++c)
        {
            const int from = std::min (c, numChannels - 1);  // mono shows on both bars
            raiseTo (inPeak_[(std::size_t) c], chain.inputPeak (from));
            raiseTo (outPeak_[(std::size_t) c], chain.outputPeak (from));
        }
        const auto& in = chain.inputMeter();
        const auto& out = chain.outputMeter();
        inShortTerm_.store (in.shortTerm(), relaxed);
        inIntegrated_.store (in.integrated(), relaxed);
        inTruePeak_.store (in.truePeak(), relaxed);
        outMomentary_.store (out.momentary(), relaxed);
        outShortTerm_.store (out.shortTerm(), relaxed);
        outIntegrated_.store (out.integrated(), relaxed);
        outTruePeak_.store (out.truePeak(), relaxed);
        lowerTo (reduction_, (float) -std::abs (chain.limiterReductionDb()));
        samples_.store (samples_.load (relaxed) + numSamples, relaxed);
        sampleRate_.store (sampleRate, relaxed);

        const auto t = chain.translation();
        stereo_.store (t.stereo, relaxed);
        monoLoss_.store (t.monoLossLu, relaxed);
        worstLoss_.store (t.worstShortTermLossLu, relaxed);
        lowCorrelation_.store (t.lowCorrelation, relaxed);
        lowLevel_.store (t.lowLevelDbfs, relaxed);
        sideToMid_.store (t.sideToMidDb, relaxed);
        correlation_.store (t.correlation, relaxed);
    }

    /** Audio thread, when the chain's readings are reset. */
    void restart() noexcept CIRRUS_NONBLOCKING { samples_.store (0, relaxed); }

    /** Message thread: a copy, and the peak and reduction holds start again. */
    Readings take() noexcept
    {
        Readings r;
        for (std::size_t c = 0; c < 2; ++c)
        {
            r.inPeak[c] = inPeak_[c].exchange (0.0f, relaxed);
            r.outPeak[c] = outPeak_[c].exchange (0.0f, relaxed);
        }
        r.inShortTerm = inShortTerm_.load (relaxed);
        r.inIntegrated = inIntegrated_.load (relaxed);
        r.inTruePeak = inTruePeak_.load (relaxed);
        r.outMomentary = outMomentary_.load (relaxed);
        r.outShortTerm = outShortTerm_.load (relaxed);
        r.outIntegrated = outIntegrated_.load (relaxed);
        r.outTruePeak = outTruePeak_.load (relaxed);
        r.reductionDb = reduction_.exchange (0.0f, relaxed);
        const double rate = sampleRate_.load (relaxed);
        r.seconds = rate > 0.0 ? (double) samples_.load (relaxed) / rate : 0.0;
        r.translation = { stereo_.load (relaxed), monoLoss_.load (relaxed), worstLoss_.load (relaxed), lowCorrelation_.load (relaxed),
                          lowLevel_.load (relaxed), sideToMid_.load (relaxed), correlation_.load (relaxed) };
        return r;
    }

private:
    static constexpr auto relaxed = std::memory_order_relaxed;

    static void raiseTo (std::atomic<float>& a, float v) noexcept CIRRUS_NONBLOCKING
    {
        float old = a.load (relaxed);
        while (v > old && ! a.compare_exchange_weak (old, v, relaxed)) {}
    }
    static void lowerTo (std::atomic<float>& a, float v) noexcept CIRRUS_NONBLOCKING
    {
        float old = a.load (relaxed);
        while (v < old && ! a.compare_exchange_weak (old, v, relaxed)) {}
    }

    std::array<std::atomic<float>, 2> inPeak_ {}, outPeak_ {};
    std::atomic<float> reduction_ { 0.0f };
    std::atomic<double> inShortTerm_ { -HUGE_VAL }, inIntegrated_ { -HUGE_VAL }, inTruePeak_ { -HUGE_VAL };
    std::atomic<double> outMomentary_ { -HUGE_VAL }, outShortTerm_ { -HUGE_VAL }, outIntegrated_ { -HUGE_VAL }, outTruePeak_ { -HUGE_VAL };
    std::atomic<long long> samples_ { 0 };
    std::atomic<double> sampleRate_ { 0.0 };
    std::atomic<bool> stereo_ { false };
    std::atomic<double> monoLoss_ { 0.0 }, worstLoss_ { 0.0 }, lowCorrelation_ { 1.0 }, lowLevel_ { -200.0 }, sideToMid_ { -200.0 }, correlation_ { 1.0 };
};
} // namespace cirrus
