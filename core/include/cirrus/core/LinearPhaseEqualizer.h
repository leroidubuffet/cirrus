#pragma once

#include "cirrus/core/PartitionedConvolution.h"
#include "cirrus/core/Realtime.h"
#include "cirrus/core/WorkerPool.h"

#include <array>
#include <memory>
#include <vector>

namespace cirrus::core
{
enum class EqKind;
enum class EqPlacement;

/** The linear-phase engine of the Equalizer (issues #32 and #92); Equalizer drives it.

    Each band keeps its section's magnitude and loses its phase. Per frequency a band is a
    real 2 x 2 matrix on (left, right), and the EQ is their product in band order; each
    entry of the product becomes a zero-phase FIR of 2D + 1 taps (the Python reference,
    eq.linear_response and eq.linear_kernels, explains the design). An entry no band
    touches is copied (the diagonal) or skipped, so a neutral EQ is the input delayed,
    bit for bit.

    The FIRs run as partitioned convolutions in blocks of P. A block's convolution is
    spread over the callbacks of the next block, so the latency is D + 2P, whatever the
    settings. New filters are designed at the block where the settings change
    (DesignMode::synchronous) or on the WorkerPool (DesignMode::background), and the output
    crossfades across one block from the old filters to the new.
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

    LinearPhaseEqualizer();
    ~LinearPhaseEqualizer();
    LinearPhaseEqualizer (LinearPhaseEqualizer&&) noexcept;
    LinearPhaseEqualizer& operator= (LinearPhaseEqualizer&&) noexcept;

    /** Allocates. One or two channels. In background mode the engine joins the WorkerPool. */
    void prepare (double sampleRate, int numChannels, DesignMode mode);

    /** Clears the state and takes the bands: designed at once (synchronous), or as soon as
        a worker is free (background; the output is silent for the latency anyway). */
    void reset (const Bands& bands) noexcept CIRRUS_NONBLOCKING;

    int latencySamples() const noexcept { return d_ + 2 * p_; }
    int blockSize() const noexcept { return p_; }
    DesignMode mode() const noexcept { return mode_; }

    /** Where the caller writes channel ch's next block, and reads its output block. */
    double* input (int ch) noexcept { return conv_.input (ch); }
    const double* output (int ch) const noexcept { return out_.data() + (std::size_t) ch * (std::size_t) p_; }

    /** After `samples` (1 to P - 1) of a block are in input(): does the previous block's
        work due by now. */
    void work (int samples) noexcept CIRRUS_NONBLOCKING { conv_.workUntil (samples); }

    /** When input() holds a whole block: output() becomes the previous block's result, and
        the new block's work starts. changed: the bands differ from the last ones given. */
    void endBlock (const Bands& bands, bool changed) noexcept CIRRUS_NONBLOCKING;

    /** For tests and tools: waits until no worker is designing for this engine. */
    void waitForDesign() const noexcept;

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
    struct Designer;
    struct Task;

    /** The jobs and copies for the block just written; the fade flags say how to mix. */
    void beginBlock() noexcept CIRRUS_NONBLOCKING;
    /** The finished block into out_. */
    void combine() noexcept CIRRUS_NONBLOCKING;
    void fill (const Set& set, int e, int j, double* out, PartitionedConvolution::Job* jobs, int& count) noexcept CIRRUS_NONBLOCKING;

    DesignMode mode_ = DesignMode::synchronous;
    int numChannels_ = 0, entries_ = 1;
    int d_ = 0, p_ = 0;
    PartitionedConvolution conv_;
    std::unique_ptr<Task> task_;  // the designer, and the set a worker fills

    Set current_, next_;
    bool fading_ = false, started_ = false;
    std::array<bool, 4> fade_ {}, skip_ {};  // per entry, for the block under way
    Bands wanted_ {};
    bool pending_ = false;               // background: wanted_ waits for a free worker

    std::vector<double> history_;  // [channel][d + p]: input ring, for the copied entries
    int historyPos_ = 0;
    std::vector<double> parts_;    // [entry][old, new][p]: each entry's output for the block
    std::vector<double> out_;      // [channel][p]
};
} // namespace cirrus::core
