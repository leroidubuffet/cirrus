#pragma once

// Translation checks (issue #54): how a master survives mono playback, and whether its low end
// and stereo width will translate. Thresholds and their reasons are in docs/translation-checks.md.

#include "cirrus/core/LoudnessMeter.h"
#include "cirrus/core/Realtime.h"

#include <string>
#include <vector>

namespace cirrus::core
{
/** What the analyzer has measured since reset. Plain values: safe to copy across threads. */
struct TranslationReading
{
    bool stereo = false;                 ///< false for mono material: nothing to check
    double monoLossLu = 0.0;             ///< integrated loudness, stereo minus mono fold-down
    double worstShortTermLossLu = 0.0;   ///< the same over 3 s windows, at the worst moment
    double lowCorrelation = 1.0;         ///< L/R correlation below lowBandHz, -1 to 1
    double lowLevelDbfs = -200.0;        ///< RMS level below lowBandHz, both channels
    double sideToMidDb = -200.0;         ///< side energy over mid energy, full band
    double correlation = 1.0;            ///< L/R correlation, full band
};

/** Measures a stereo programme for translation problems. Real-time safe after prepare(). */
class TranslationAnalyzer
{
public:
    static constexpr double lowBandHz = 120.0;  ///< 4th-order Linkwitz-Riley low-pass

    /** Allocates. Throws std::invalid_argument as LoudnessMeter does. */
    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;
    void process (const float* const* channels, int numSamples) noexcept CIRRUS_NONBLOCKING;
    TranslationReading reading() const noexcept;

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1 = 0, z2 = 0;
        double run (double x) noexcept CIRRUS_NONBLOCKING
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    int channels_ = 0;
    LoudnessMeter stereo_, fold_;
    Biquad lowL_[2], lowR_[2];
    double sumLL_ = 0, sumRR_ = 0, sumLR_ = 0;     // low band
    double sumMM_ = 0, sumSS_ = 0, sumFullLR_ = 0, sumFullLL_ = 0, sumFullRR_ = 0;
    double frames_ = 0;
    double worstLoss_ = 0;
    std::vector<float> foldBuf_;
};

// ---- Issues: evaluated off the audio thread, from a reading ----

enum class Severity
{
    warning,  ///< likely audible on some playback systems
    problem   ///< something will be lost or cancel
};

/** A control that addresses an issue. Some live in modules that arrive later. */
struct Remedy
{
    std::string module;   ///< "monitor", "imaging"
    std::string control;  ///< stable id, e.g. "mono" or "mono_bass"
    std::string label;    ///< for people, e.g. "Listen in mono"
    bool available = true;  ///< false until the module ships (Imaging: issue #36, M2)
};

struct TranslationIssue
{
    std::string id;  ///< "mono_fold_down", "low_end_phase", "stereo_width"
    Severity severity = Severity::warning;
    std::string title, measured, threshold, explanation;
    std::vector<Remedy> remedies;
};

struct TranslationThresholds
{
    double monoLossLu = 3.5;            ///< fully decorrelated stereo loses 3 LU
    double worstShortTermLossLu = 6.0;  ///< a passage that loses this much largely cancels
    double lowCorrelationWarning = 0.5;
    double lowCorrelationProblem = 0.0;  ///< below 0 the low end is more out of phase than in
    double lowLevelGateDbfs = -50.0;     ///< quieter low end is not judged
    double sideToMidWarningDb = -3.0;    ///< side within 3 dB of mid
    double sideToMidProblemDb = 0.0;     ///< more side than mid
};

/** The issues a reading shows, worst first. Allocates: not for the audio thread. */
std::vector<TranslationIssue> translationIssues (const TranslationReading&, const TranslationThresholds& = {});
} // namespace cirrus::core
