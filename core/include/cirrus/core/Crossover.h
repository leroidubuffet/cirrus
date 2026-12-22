#pragma once

#include "cirrus/core/LinearPhaseCrossover.h"
#include "cirrus/core/Realtime.h"

#include <array>
#include <vector>

namespace cirrus::core
{
/** Second-order section, a0 = 1, run in transposed direct form II (as scipy.signal.lfilter). */
struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

    /** RBJ cookbook Butterworth sections (Q = 1/sqrt 2), as multiband.biquad. */
    static Biquad lowpass (double freq, double sampleRate) noexcept;
    static Biquad highpass (double freq, double sampleRate) noexcept;
    static Biquad allpass (double freq, double sampleRate) noexcept;

    struct State
    {
        double z1 = 0.0, z2 = 0.0;
    };

    double run (double x, State& s) const noexcept
    {
        const double y = b0 * x + s.z1;
        s.z1 = b1 * x - a1 * y + s.z2;
        s.z2 = b2 * x - a2 * y;
        return y;
    }
};

/** Crossover phase, fixed at prepare(): it sets the latency (ADR 0002). */
enum class CrossoverPhase
{
    minimum,  ///< Linkwitz-Riley IIR: no latency, the bands sum to an allpass
    linear    ///< LinearPhaseCrossover: the same magnitudes, latency D + 2P, the bands sum to a delay
};

/** Linkwitz-Riley crossovers: up to four bands that sum to an allpass (issue #34).

    Each crossover is a fourth-order Linkwitz-Riley pair (two Butterworth
    sections each side). Bands are split from the bottom, and each band below
    the top goes through the allpass of every crossover above it, so all bands
    share one phase and sum to a flat magnitude response. The Python reference
    (reference/cirrus_ref/multiband.py) explains the design.

    Minimum phase, no latency. Frequency changes glide over 20 ms on a log
    scale, with coefficients updated every 32 samples; changing the number of
    bands clears the filters. Prepared with CrossoverPhase::linear, it runs
    LinearPhaseCrossover instead: the same band magnitudes with linear phase,
    at a constant latency of about 107 ms, its filters designed in the callback
    or on the WorkerPool (DesignMode).
*/
class Crossover
{
public:
    static constexpr int maxBands = 4;
    static constexpr double rampMs = 20.0;
    static constexpr int updateInterval = 32;
    static constexpr double minSpacing = 1.2599210498948732;  ///< a third of an octave between crossovers

    /** Allocates. Throws std::invalid_argument for a bad rate or channel count. mode says
        where linear phase designs its filters. */
    void prepare (double sampleRate, int numChannels, CrossoverPhase phase = CrossoverPhase::minimum,
                  DesignMode mode = DesignMode::synchronous);

    CrossoverPhase phase() const noexcept { return phase_; }
    /** 0 for minimum phase; LinearPhaseCrossover's D + 2P for linear phase. */
    int latencySamples() const noexcept { return phase_ == CrossoverPhase::linear ? linear_.latencySamples() : 0; }

    /** numBands 1 to 4, using the first numBands - 1 frequencies. Frequencies are clamped to
        20 Hz ... min(20 kHz, 0.45 fs) and to at least a third of an octave above the previous one. */
    void setBands (int numBands, const std::array<double, maxBands - 1>& frequencies) noexcept;
    int numBands() const noexcept { return numBands_; }
    const std::array<double, maxBands - 1>& frequencies() const noexcept { return target_; }

    /** Clears the filters and jumps to the set frequencies. */
    void reset() noexcept;

    /** Splits numSamples of input into numBands() bands: bands[b][ch][i], lowest band first. */
    void split (const double* const* input, int numChannels, int numSamples, double* const* const* bands) noexcept CIRRUS_NONBLOCKING;

    /** Linear phase in background mode, for tests and tools: waits until no worker is
        designing for this crossover. */
    void waitForDesign() const noexcept { linear_.waitForDesign(); }

private:
    struct ChannelState
    {
        Biquad::State lp[maxBands - 1][2], hp[maxBands - 1][2];
        Biquad::State ap[maxBands - 1][maxBands - 1];  // [band][crossover above it]
    };

    void design() noexcept;

    double sampleRate_ = 48000.0;
    int numChannels_ = 0, numBands_ = 1;
    std::array<double, maxBands - 1> target_ { 150.0, 2500.0, 8000.0 }, current_ = target_, ratio_ { 1.0, 1.0, 1.0 };
    std::array<Biquad, maxBands - 1> lp_, hp_, ap_;
    std::vector<ChannelState> state_;
    int rampSteps_ = 1, rampLeft_ = 0, untilUpdate_ = 0;
    CrossoverPhase phase_ = CrossoverPhase::minimum;
    LinearPhaseCrossover linear_;
};
} // namespace cirrus::core
