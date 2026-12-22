#pragma once

#include "cirrus/core/Crossover.h"
#include "cirrus/core/Fft.h"
#include "cirrus/core/PartitionedConvolution.h"
#include "cirrus/core/Realtime.h"

#include <array>
#include <vector>

namespace cirrus::core
{
enum class EqKind;
enum class EqPlacement;

/** The linear-phase engine of the Equalizer (issue #32); Equalizer drives it.

    Each band keeps its section's magnitude and loses its phase. Per frequency a band is a
    real 2 x 2 matrix on (left, right), and the EQ is their product in band order; each
    entry of the product becomes a zero-phase FIR of 2D + 1 taps (the Python reference,
    eq.linear_response and eq.linear_kernels, explains the design). An entry no band
    touches is copied (the diagonal) or skipped, so a neutral EQ is the input delayed,
    bit for bit. The FIRs run as partitioned convolutions in blocks of P, and the latency
    is D + P (LinearPhaseCrossover::layout), whatever the settings.
*/
class LinearPhaseEqualizer
{
public:
    struct Band
    {
        bool active = false;
        EqKind kind {};
        EqPlacement placement {};
        double freq = 1000.0, gain = 0.0, q = 0.7071;
    };
    static constexpr int maxBands = 8;
    using Bands = std::array<Band, maxBands>;

    /** Allocates. One or two channels. */
    void prepare (double sampleRate, int numChannels);

    /** Clears the state and designs the bands at once. */
    void reset (const Bands& bands) noexcept CIRRUS_NONBLOCKING;

    int latencySamples() const noexcept { return d_ + p_; }
    int blockSize() const noexcept { return p_; }

    /** Where the caller writes channel ch's next block, and reads its output block. */
    double* input (int ch) noexcept { return conv_.input (ch); }
    const double* output (int ch) const noexcept { return out_.data() + (std::size_t) ch * (std::size_t) p_; }

    /** Processes the block in input(). With redesign, the bands are designed again and the
        output crossfades across the block from the old filters to the new. */
    void runBlock (const Bands& bands, bool redesign) noexcept CIRRUS_NONBLOCKING;

private:
    using Complex = PartitionedConvolution::Complex;
    enum class Entry
    {
        identity,
        zero,
        fir
    };
    struct Set
    {
        std::array<Entry, 4> entry {};
        std::vector<Complex> spectra;  // [entry][kernel]
    };

    void design (const Bands& bands, Set& set) noexcept CIRRUS_NONBLOCKING;
    /** Entry e of set for input channel j, into out (p samples), added when accumulate. */
    void entryOutput (const Set& set, int e, int j, double* out) noexcept CIRRUS_NONBLOCKING;

    double sampleRate_ = 48000.0;
    int numChannels_ = 0, entries_ = 1;
    int d_ = 0, p_ = 0, m_ = 0;
    PartitionedConvolution conv_;
    Fft designFft_;

    Set current_, next_;
    std::vector<double> history_;  // [channel][d + p]: input ring, for the copied entries
    int historyPos_ = 0;
    std::vector<double> out_;      // [channel][p]
    std::vector<double> part_, nextPart_;  // p each

    std::vector<double> phi_, h_;          // 2d + 1 bins; phi = sin^2(w / 2)
    std::vector<double> a_;                // [4][2d + 1]: the product
    std::array<bool, 4> touched_ {};
    std::vector<Complex> z_;               // m
    std::vector<double> taps_, taps2_;     // 2d + 1
};
} // namespace cirrus::core
