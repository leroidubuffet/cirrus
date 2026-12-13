#pragma once

#include "cirrus/core/Realtime.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace cirrus::core
{
/** One biquad in direct form: y = b0 x + b1 x1 + b2 x2 - a1 y1 - a2 y2. */
struct BiquadCoefficients
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

/** The two K-weighting stages of ITU-R BS.1770-5 (shelf, then RLB high-pass) at any rate.
    At 48 kHz they equal the coefficients printed in the Recommendation to within 1e-15. */
std::array<BiquadCoefficients, 2> kWeightingCoefficients (double sampleRate) noexcept;

/** True-peak oversampling factor: 4x at every sample rate (more than BS.1770-5 requires above 48 kHz). */
int truePeakOversampling (double sampleRate) noexcept;

/** The true-peak interpolation kernel the meter uses: a Kaiser-windowed sinc of
    tapsPerPhase * factor + 1 taps, centred on a sample. Phase p of the oversampled
    signal uses taps p, p + factor, p + 2 factor, ... Allocates. */
std::vector<double> truePeakKernel (int factor);

/** How the true-peak meter works, for the UI info panel and the delivery report (#50).
    docs/true-peak.md explains it and gives the measured error, which CI re-measures. */
struct TruePeakMethod
{
    int oversampling = 4;
    int tapsPerPhase = 48;
    int kernelLength = 193;
    double kaiserBeta = 8.0;
    /** The audio band the error figure covers: 20 kHz, or 0.45 fs if that is lower. */
    double bandHz = 20000.0;
    /** Largest under-read of an isolated peak within bandHz, in dB (positive). This is
        the ideal 4x interpolator's limit, 20 log10 cos(pi f / 4 fs), plus 0.01 dB for
        the real filter. cirrus-cli truepeak-error --check measures it and CI enforces it. */
    double maxUnderReadDb = 0.0;
    /** Largest over-read within bandHz, in dB: the meter does not report peaks that are not
        there. Measured at most 0.001 dB; CI enforces this bound. */
    double maxOverReadDb = 0.01;
};

TruePeakMethod truePeakMethod (double sampleRate) noexcept;

/** The method in a few sentences, for people: the UI info panel and the delivery report
    (issue #50). Allocates. */
std::string describe (const TruePeakMethod&);

/** Loudness and true-peak meter after ITU-R BS.1770-5 and EBU Tech 3341 and 3342.

    The Python reference (reference/cirrus_ref/loudness.py) defines the behaviour,
    and the tests compare this class against its golden outputs. In short: audio is
    measured in hops of 10 ms; after each hop the momentary (400 ms) and short-term
    (3 s) values update, fast enough for EBU Tech 3341's short-burst cases.
    Integrated loudness and loudness range use blocks every 100 ms: integrated
    loudness gates at -70 LUFS and -10 LU; loudness range gates at -70 LUFS and
    -20 LU and takes the 95th minus the 10th percentile (Tech 3342).

    process() never allocates, locks or calls into the math library, so it is safe
    on the audio thread. Integrated loudness and loudness range come from histograms
    with 0.01 LU bins, so they stay within 0.01 LU of the exact values for any length
    of programme. The reading functions are cheap but not thread-safe: call them from
    the thread that calls process(), or copy the values out under your own scheme.
*/
class LoudnessMeter
{
public:
    static constexpr int maxChannels = 8;

    /** Allocates. sampleRate must be a whole multiple of 100 Hz; 1 to maxChannels channels.
        Throws std::invalid_argument otherwise. Resets the meter and all channel weights to 1.
        Without measureTruePeak, the oversampled true peak is skipped and truePeak() reads the
        sample peak: for loudness-only uses, at a fraction of the cost (issue #30). */
    void prepare (double sampleRate, int numChannels, bool measureTruePeak = true);

    /** BS.1770 channel weight G_i, applied to power: 1.0 for L, R and C, 1.41 for
        surrounds, 0.0 to exclude a channel such as LFE. Takes effect immediately. */
    void setChannelWeight (int channel, double weight) noexcept;

    /** Clears every reading and all history, as if no audio had been measured. */
    void reset() noexcept CIRRUS_NONBLOCKING;

    /** Measures numSamples frames, one pointer per prepared channel. */
    void process (const float* const* channels, int numSamples) noexcept CIRRUS_NONBLOCKING;

    // Readings. Each is -infinity until enough audio has been measured,
    // except loudnessRange(), which is 0 until it has short-term blocks to work with.
    double momentary() const noexcept;      ///< LUFS, last 400 ms
    double shortTerm() const noexcept;      ///< LUFS, last 3 s
    double integrated() const noexcept;     ///< LUFS, gated, since reset
    double loudnessRange() const noexcept;  ///< LU, since reset
    double truePeak() const noexcept;       ///< dBTP, highest since reset
    double samplePeak() const noexcept;     ///< dBFS, highest since reset
    double plr() const noexcept;            ///< dB, true peak minus integrated loudness
    double psr() const noexcept;            ///< dB, highest true peak of the last 3 s minus short-term loudness

    std::int64_t hopsCompleted() const noexcept { return hopsCompleted_; }
    int hopLength() const noexcept { return hopLength_; }
    int oversamplingFactor() const noexcept { return factor_; }

private:
    struct ChannelState
    {
        double weight = 1.0;
        double s1z1 = 0.0, s1z2 = 0.0, s2z1 = 0.0, s2z2 = 0.0;  // K-weighting filter state
        std::vector<double> tail;  // true-peak input: the last tapsPerPhase - 1 samples, oldest first
    };

    void finishHop() noexcept CIRRUS_NONBLOCKING;
    int binForEnergy (double energy) const noexcept CIRRUS_NONBLOCKING;
    double interpolatedPeak (ChannelState& c, const float* in, int n) noexcept CIRRUS_NONBLOCKING;
    double sumLastHops (const double* ring, int count) const noexcept CIRRUS_NONBLOCKING;

    double sampleRate_ = 0.0;
    int numChannels_ = 0;
    int hopLength_ = 0;
    int factor_ = 1;
    int tapsPerPhase_ = 0;
    std::array<BiquadCoefficients, 2> kw_ {};
    static constexpr int phaseStride = 4;  // phases padded to 4 so they advance together
    std::vector<double> phaseTaps_;      // tap m of phase p at m * 4 + (p - 1); phase 0 omitted
    std::vector<double> window_;         // scratch: a channel's tail, then up to a hop of input
    std::vector<ChannelState> channels_;

    // Current hop.
    int hopPos_ = 0;
    double hopEnergy_ = 0.0;
    double hopTruePeak_ = 0.0;
    double hopSamplePeak_ = 0.0;

    // Last 300 hops (3 s).
    static constexpr int ringSize = 300;
    std::array<double, ringSize> energyRing_ {};
    std::array<double, ringSize> peakRing_ {};
    int ringPos_ = 0;
    std::int64_t hopsCompleted_ = 0;
    // integrated() scans the histogram, which only changes when a hop completes: cached per hop.
    mutable std::int64_t integratedHop_ = -1;
    mutable double integrated_ = 0.0;

    double momentaryEnergy_ = 0.0;
    double shortTermEnergy_ = 0.0;
    double shortTermPeak_ = 0.0;
    double truePeak_ = 0.0;
    double samplePeak_ = 0.0;

    // Gated statistics. Bins are 0.01 LU wide from -70 LUFS; energies above the top clamp to it.
    std::vector<double> binEdgeEnergy_;          // energy at each bin's lower edge, plus one top edge
    std::vector<std::uint64_t> blockCount_;      // 400 ms blocks per bin
    std::vector<double> blockEnergy_;            // their summed energy per bin
    std::vector<std::uint64_t> shortTermCount_;  // 3 s blocks per bin
    double blockEnergySum_ = 0.0;
    std::uint64_t blockCountSum_ = 0;
    double shortTermEnergySum_ = 0.0;
    std::uint64_t shortTermCountSum_ = 0;
};
} // namespace cirrus::core
