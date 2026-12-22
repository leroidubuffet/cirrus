#pragma once

#include "cirrus/core/Compressor.h"
#include "cirrus/core/Crossover.h"
#include "cirrus/core/Realtime.h"

#include <array>
#include <vector>

namespace cirrus::core
{
struct MultibandSettings
{
    int numBands = 3;                                                     ///< 1 to 4
    std::array<double, Crossover::maxBands - 1> crossoverHz { 150.0, 2500.0, 8000.0 };
    std::array<CompressorSettings, Crossover::maxBands> bands = defaultBands();

    /** The wideband defaults, with a 20 ms RMS window in the lowest band, where 5 ms would
        follow the bass waveform. */
    static std::array<CompressorSettings, Crossover::maxBands> defaultBands() noexcept
    {
        std::array<CompressorSettings, Crossover::maxBands> b {};
        b[0].rmsMs = 20.0;
        return b;
    }
};

/** Multiband compressor on Linkwitz-Riley crossovers (issue #34).

    Splits the input with Crossover, compresses each band with its own
    Compressor (detecting on that band, channels linked) and sums the bands.
    With every band neutral the output is the input through the crossovers'
    allpasses: flat magnitude, minimum phase, no latency. With linear-phase
    crossovers it is the input delayed by latencySamples(). The Python
    reference is reference/cirrus_ref/multiband.py.

    A frame with a non-finite sample is replaced by silence before the split,
    so it cannot stay in the filters, and is output as 0 when it comes out.
*/
class MultibandCompressor
{
public:
    static constexpr int chunk = 256;

    /** Allocates. Throws std::invalid_argument for a bad rate or channel count. The phase sets
        the latency: 0 for minimum phase, about 107 ms for linear (Crossover). mode says where
        linear phase designs its filters. */
    void prepare (double sampleRate, int numChannels, CrossoverPhase phase = CrossoverPhase::minimum,
                  DesignMode mode = DesignMode::synchronous);

    /** Clamps out-of-range values (see Crossover::setBands and CompressorSettings). */
    void setSettings (const MultibandSettings& settings) noexcept;
    const MultibandSettings& settings() const noexcept { return settings_; }

    void reset() noexcept;

    int latencySamples() const noexcept { return crossover_.latencySamples(); }

    void process (float* const* channels, int numChannels, int numSamples) noexcept CIRRUS_NONBLOCKING;

    /** The deepest reduction of a band during the last process() call, in dB (0 or less). */
    double gainReductionDb (int band) const noexcept;

    /** Linear phase in background mode, for tests and tools: waits until no worker is
        designing for the crossovers. */
    void waitForDesign() const noexcept { crossover_.waitForDesign(); }

private:
    void processChunk (float* const* channels, int nch, int offset, int numSamples) noexcept CIRRUS_NONBLOCKING;

    MultibandSettings settings_;
    int numChannels_ = 0;
    Crossover crossover_;
    std::array<Compressor, Crossover::maxBands> compressors_;
    std::array<double, Crossover::maxBands> reduction_ {};
    std::vector<double> storage_;                 // input, then each band: numChannels * chunk each
    std::vector<double*> input_;                  // [ch]
    std::vector<double*> bandPointers_;           // [band * numChannels + ch]
    std::array<double* const*, Crossover::maxBands> bands_ {};
    std::array<unsigned char, chunk> bad_ {};
    std::vector<unsigned char> badDelay_;         // latencySamples() long: which frames to mute as they come out
    int badPos_ = 0;
};
} // namespace cirrus::core
