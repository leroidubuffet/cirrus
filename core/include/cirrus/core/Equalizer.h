#pragma once

#include "cirrus/core/Crossover.h"
#include "cirrus/core/LinearPhaseEqualizer.h"
#include "cirrus/core/Realtime.h"

#include <array>
#include <vector>

namespace cirrus::core
{
enum class EqKind
{
    bell,
    lowShelf,
    highShelf,
    lowPass,  ///< 12 dB per octave, resonance set by q
    highPass  ///< 12 dB per octave, resonance set by q
};

/** Which part of the signal a band filters. With one channel, left and mid filter it and
    right and side do nothing. */
enum class EqPlacement
{
    stereo,
    left,
    right,
    mid,
    side
};

/** Minimum phase: the matched sections as they are, no latency. Linear phase: each band's
    magnitude with no phase, at a constant latency (LinearPhaseEqualizer). */
enum class EqPhase
{
    minimum,
    linear
};

struct EqBand
{
    bool enabled = false;
    EqKind kind = EqKind::bell;
    double freqHz = 1000.0;  ///< 20 Hz to the smaller of 20 kHz and 0.49 fs
    double gainDb = 0.0;     ///< -24 to 24 dB; bells and shelves only
    double q = 0.7071;       ///< 0.1 to 18
    EqPlacement placement = EqPlacement::stereo;
};

struct EqSettings
{
    static constexpr int maxBands = 8;
    std::array<EqBand, maxBands> bands {};
};

/** Parametric EQ with matched second-order filters and M/S placement per band (issue #32).

    Bells and pass filters are matched to their analogue prototypes (Vicanek
    2016), so they keep their shape up to Nyquist instead of cramping; shelves
    use the bilinear cookbook design. The Python reference
    (reference/cirrus_ref/eq.py) explains the design; tests compare this class
    against its golden outputs.

    Bands run in order, in double precision. A disabled band, or a bell or
    shelf at 0 dB, is skipped, so a neutral EQ returns the input bit for bit.
    Frequency, gain and Q changes glide over 20 ms (frequency and Q on a log
    scale), with the filters redesigned every 32 samples; enabling or
    disabling a bell or shelf glides its gain from or to 0 dB. Changing a
    band's kind or placement, or switching a pass filter, takes effect at
    once. No latency.

    In linear phase (LinearPhaseEqualizer) each band keeps its magnitude and has no
    phase, at a constant latency of about 107 ms; the glides step once per block of P
    samples, crossfaded across the block, and kind and placement changes crossfade over
    one block. A neutral EQ is then the input delayed, bit for bit. The filters are
    designed in the callback (DesignMode::synchronous, for offline renders and tests) or
    on the WorkerPool (DesignMode::background, for real time), where a change lands a few
    milliseconds later. A frame with a non-finite sample is replaced by silence, so it
    cannot stay in the filters, and is output as 0.
*/
class Equalizer
{
public:
    static constexpr int maxBands = EqSettings::maxBands;
    static constexpr double rampMs = 20.0;
    static constexpr int updateInterval = 32;
    static constexpr int chunk = 256;

    /** Allocates. One or two channels. Throws std::invalid_argument for a bad rate or
        channel count. The phase is fixed here: only a change of phase mode may change the
        latency (ADR 0002). mode says where linear phase designs its filters. */
    void prepare (double sampleRate, int numChannels, EqPhase phase = EqPhase::minimum,
                  DesignMode mode = DesignMode::synchronous);

    /** Clamps out-of-range values (see EqBand). Safe between process() calls. */
    void setSettings (const EqSettings& settings) noexcept;
    const EqSettings& settings() const noexcept { return settings_; }

    void reset() noexcept;

    int latencySamples() const noexcept { return phase_ == EqPhase::linear ? linear_.latencySamples() : 0; }
    EqPhase phase() const noexcept { return phase_; }

    /** The section for a band, as eq.design: matched for bells and pass filters, cookbook for shelves. */
    static Biquad design (EqKind kind, double freqHz, double gainDb, double q, double sampleRate) noexcept;

    void process (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

    /** Linear phase in background mode, for tests and tools: waits until no worker is
        designing for this EQ. */
    void waitForDesign() const noexcept { linear_.waitForDesign(); }

private:
    struct Params
    {
        double freq = 1000.0, gain = 0.0, q = 0.7071;
    };

    struct BandState
    {
        Params current, target, ratio;  // ratio: per-update factor for freq and q, step for gain
        int rampLeft = 0;
        bool active = false;            // the filter runs
        Biquad section;
        std::vector<Biquad::State> state;  // per channel; [0] for mid or side
    };

    static bool hasGain (EqKind kind) noexcept { return kind == EqKind::bell || kind == EqKind::lowShelf || kind == EqKind::highShelf; }
    Params targetFor (const EqBand& band) const noexcept;
    /** Moves every gliding band one step; returns whether any band changed. */
    bool stepGlides (bool designSections) noexcept CIRRUS_NONBLOCKING;
    LinearPhaseEqualizer::Bands linearBands() const noexcept;
    void processLinear (float* const* channels, int nch, int numSamples) noexcept CIRRUS_NONBLOCKING;
    void runBand (BandState& b, const EqBand& band, int nch, int offset, int n) noexcept CIRRUS_NONBLOCKING;

    double sampleRate_ = 48000.0;
    int numChannels_ = 0;
    int rampSteps_ = 1, untilUpdate_ = 0;
    EqSettings settings_;
    std::array<BandState, maxBands> bands_;
    std::vector<double> work_;          // [ch][chunk]
    std::vector<double> mid_, side_;    // chunk each
    std::array<unsigned char, chunk> bad_ {};

    EqPhase phase_ = EqPhase::minimum;
    LinearPhaseEqualizer linear_;
    bool dirty_ = false;                 // linear: the bands changed outside a glide
    int linearPos_ = 0;
    std::vector<unsigned char> badRing_; // linear: non-finite frames, delayed by the latency
    int badPos_ = 0;
};
} // namespace cirrus::core
