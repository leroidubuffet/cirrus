#pragma once

#include "cirrus/core/Clipper.h"
#include "cirrus/core/DelayLine.h"
#include "cirrus/core/Dither.h"
#include "cirrus/core/Limiter.h"
#include "cirrus/core/LoudnessMeter.h"
#include "cirrus/core/OversampledBlock.h"
#include "cirrus/core/Playback.h"
#include "cirrus/core/Realtime.h"
#include "cirrus/core/Translation.h"
#include "cirrus/core/TruePeakLimiter.h"

#include <array>
#include <vector>

namespace cirrus::core
{

struct ProcessSpec
{
    double sampleRate = 48000.0;
    int maxBlockSize = 512;
    int numChannels = 2;
};

/** The modules of the M1 delivery chain, in signal order. */
enum class Module
{
    clipper,
    limiter,
    dither
};
inline constexpr int numModules = 3;

/** What the chain does to the audio. Saved with the session. */
struct ChainSettings
{
    bool clipperOn = false;
    ClipperSettings clipper {};  ///< runs inside its own linear-phase oversampled block
    bool limiterOn = true;
    LimiterSettings limiter {};  ///< ceilingDb in dBTP
    DitherSettings dither { OutputFormat::float32, false };  ///< inactive for float32 output, the default
};

/** What reaches the speakers (issue #24). Never saved: a session never reopens in a
    monitoring state, and a bounce is only ever affected if the user leaves one on. */
struct MonitorSettings
{
    enum class Listen
    {
        output,  ///< B: the processed output
        input,   ///< A: the unprocessed input, delayed to line up with the output
        delta    ///< one module's output minus its input, lined up with the output
    };
    enum class Level
    {
        off,       ///< A and B as they are
        matched,   ///< B is turned to A's short-term loudness, smoothed; frozen while listening to A
        platform   ///< A and B each at the gain a streaming platform would give them
    };

    Listen listen = Listen::output;
    Module deltaModule = Module::limiter;
    Level level = Level::off;
    bool freeze = false;  ///< hold the matching and platform gains where they are
    bool mono = false;    ///< fold what is heard to mono, (L + R) / 2 on both sides (issue #54)
    PlaybackNormalization platform {};
};

/** The M1 delivery chain: clipper (optional), true-peak limiter, dither, with A/B, delta and
    platform-preview monitoring (issue #24).

    Latency is constant (ADR 0002): the clipper's oversampled block plus the true-peak limiter,
    whether each module is on or not. A module that is off is replaced by a delay of the same
    length, so switching modules never moves the audio in time. The delay runs all the time, so
    it always holds the audio in flight: switching a module off crossfades to it over
    switchFadeSeconds; switching one on restarts the module, waits until its output is valid,
    then crossfades to it. Nothing is dropped or replayed (issue #29).

    Real-time rules: process() never allocates, locks or does I/O (ADR 0003).
*/
class Chain
{
public:
    /** Called off the audio thread before processing starts. Allocates. Throws
        std::invalid_argument for rates the meter or the oversampled blocks cannot run at. */
    void prepare (const ProcessSpec& spec);

    /** Clears internal state, meters and monitoring gains without reallocating. */
    void reset() noexcept;

    /** Clears the meters and translation checks only: the audio is untouched (issue #25). */
    void resetReadings() noexcept CIRRUS_NONBLOCKING;

    void setSettings (const ChainSettings& settings) noexcept;
    void setMonitor (const MonitorSettings& monitor) noexcept;
    const ChainSettings& settings() const noexcept { return settings_; }
    const MonitorSettings& monitor() const noexcept { return monitor_; }

    /** Processes audio in place. channels holds numChannels pointers to numSamples samples.
        Blocks longer than maxBlockSize are processed in pieces. Up to 8 channels. */
    void process (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

    /** For a host's bypass: the input, delayed by latencySamples() so it stays aligned. The
        chain keeps running underneath, so leaving bypass is seamless too: it costs as much as
        process(). Meters and translation checks keep measuring the processed output. */
    void processBypassed (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

    /** Constant latency of the chain in samples (ADR 0002). */
    [[nodiscard]] int latencySamples() const noexcept { return latency_; }
    [[nodiscard]] int moduleLatency (Module m) const noexcept { return moduleLatency_[(std::size_t) m]; }

    [[nodiscard]] const ProcessSpec& spec() const noexcept { return spec_; }

    // Readings for the UI. Not thread-safe: copy them out on the audio thread.
    const LoudnessMeter& inputMeter() const noexcept { return inputMeter_; }
    const LoudnessMeter& outputMeter() const noexcept { return outputMeter_; }
    double matchGainDb() const noexcept { return matchDb_; }          ///< applied to B in matched mode
    double platformGainDb (bool input) const noexcept { return input ? platformInDb_ : platformOutDb_; }
    double limiterReductionDb() const noexcept { return limiter_.gainReductionDb(); }
    /** Translation checks on the chain output since reset (issue #54). */
    TranslationReading translation() const noexcept { return translation_.reading(); }
    /** Highest absolute sample of the last process() call, per channel: the chain's input,
        and its output (B) before monitoring. For level bars. */
    float inputPeak (int channel) const noexcept { return inPeak_[(std::size_t) channel]; }
    float outputPeak (int channel) const noexcept { return outPeak_[(std::size_t) channel]; }

    /** Seconds over which the matching and platform gains settle. */
    static constexpr double gainSmoothingSeconds = 1.0;
    /** Short-term loudness below this is treated as silence: the match does not move. */
    static constexpr double matchGateLufs = -70.0;
    /** Crossfade between a module and its delay when it is switched on or off. */
    static constexpr double switchFadeSeconds = 0.01;

private:
    void processPiece (float* const* channels, int numSamples) noexcept CIRRUS_NONBLOCKING;
    void runModule (Module m, float* const* io, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;
    void updateGains (int numSamples) noexcept CIRRUS_NONBLOCKING;
    bool moduleOn (Module m) const noexcept;
    void restartModule (Module m) noexcept;
    void syncSwitches() noexcept;

    /** Where a switchable module (clipper, limiter) is between off and on. */
    struct Switch
    {
        bool running = false;  ///< the module is processing: on, or fading out
        int warm = 0;          ///< samples until a restarted module's output is valid
        float mix = 0.0f;      ///< 0 = its delay line, 1 = the module
    };

    ProcessSpec spec_ {};
    ChainSettings settings_ {};
    MonitorSettings monitor_ {};
    int latency_ = 0;
    std::array<int, numModules> moduleLatency_ {};

    OversampledBlock clipperBlock_;
    Clipper clipper_;
    TruePeakLimiter limiter_;
    Dither dither_;

    std::array<DelayLine, numModules> bypass_;      // replaces a module that is off
    std::array<DelayLine, numModules> deltaIn_;     // module input, to the chain output
    std::array<DelayLine, numModules> deltaOut_;    // module output, to the chain output
    std::array<Switch, numModules> switches_ {};
    float fadeStep_ = 1.0f;
    DelayLine dry_;

    LoudnessMeter inputMeter_, outputMeter_;
    TranslationAnalyzer translation_;
    double matchDb_ = 0.0, platformInDb_ = 0.0, platformOutDb_ = 0.0;
    float appliedGain_ = 1.0f;  // last gain written, to ramp from
    std::array<float, 8> inPeak_ {}, outPeak_ {};

    // Scratch, sized in prepare: [channel][sample].
    std::vector<std::vector<float>> dryBuf_, moduleIn_, delta_, deltaTmp_, bypassed_;
    std::vector<float*> dryPtr_, moduleInPtr_, deltaPtr_, deltaTmpPtr_, bypassedPtr_;
};

} // namespace cirrus::core
