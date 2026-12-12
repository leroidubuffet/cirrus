#include "cirrus/core/Translation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <stdexcept>

namespace cirrus::core
{
namespace
{
    constexpr int chunk = 4096;
    constexpr double floorDb = -200.0;

    double ratioDb (double num, double den) noexcept
    {
        if (den <= 0.0)
            return num > 0.0 ? -floorDb : floorDb;
        if (num <= 0.0)
            return floorDb;
        return 10.0 * std::log10 (num / den);
    }

    double correlationOf (double lr, double ll, double rr) noexcept
    {
        return ll > 0.0 && rr > 0.0 ? std::clamp (lr / std::sqrt (ll * rr), -1.0, 1.0) : 1.0;
    }

    /** Stereo minus fold-down, with a fold-down that cancels to silence counted as 70 LU lost. */
    double lossOf (double stereo, double fold) noexcept
    {
        if (! std::isfinite (stereo))
            return 0.0;
        return stereo - (std::isfinite (fold) ? fold : stereo - 70.0);
    }

    std::string format (const char* fmt, double v)
    {
        char buf[64];
        std::snprintf (buf, sizeof (buf), fmt, v);
        return buf;
    }

    Remedy listenMono() { return { "monitor", "mono", "Listen in mono", true }; }
    Remedy imaging (const char* control, const char* label) { return { "imaging", control, label, false }; }
} // namespace

void TranslationAnalyzer::prepare (double sampleRate, int numChannels)
{
    channels_ = numChannels;
    stereo_.prepare (sampleRate, std::max (1, std::min (numChannels, 2)));
    fold_.prepare (sampleRate, 2);
    foldBuf_.assign (chunk, 0.0f);

    // Butterworth low-pass (RBJ cookbook), twice: a 4th-order Linkwitz-Riley at lowBandHz.
    const double w0 = 2.0 * std::numbers::pi * lowBandHz / sampleRate;
    const double alpha = std::sin (w0) / std::numbers::sqrt2;  // sin (w0) / (2 Q), Q = 1 / sqrt 2
    const double c = std::cos (w0), a0 = 1.0 + alpha;
    Biquad b;
    b.b0 = (1.0 - c) / 2.0 / a0;
    b.b1 = (1.0 - c) / a0;
    b.b2 = b.b0;
    b.a1 = -2.0 * c / a0;
    b.a2 = (1.0 - alpha) / a0;
    for (int k = 0; k < 2; ++k)
        lowL_[k] = lowR_[k] = b;
    reset();
}

void TranslationAnalyzer::reset() noexcept
{
    stereo_.reset();
    fold_.reset();
    for (int k = 0; k < 2; ++k)
    {
        lowL_[k].z1 = lowL_[k].z2 = 0.0;
        lowR_[k].z1 = lowR_[k].z2 = 0.0;
    }
    sumLL_ = sumRR_ = sumLR_ = 0.0;
    sumMM_ = sumSS_ = sumFullLR_ = sumFullLL_ = sumFullRR_ = 0.0;
    frames_ = 0.0;
    worstLoss_ = 0.0;
}

void TranslationAnalyzer::process (const float* const* channels, int numSamples) noexcept CIRRUS_NONBLOCKING
{
    if (channels_ < 2)
        return;
    for (int start = 0; start < numSamples; start += chunk)
    {
        const int n = std::min (chunk, numSamples - start);
        const float* l = channels[0] + start;
        const float* r = channels[1] + start;
        for (int i = 0; i < n; ++i)
        {
            const double L = l[i], R = r[i];
            const double lowL = lowL_[1].run (lowL_[0].run (L));
            const double lowR = lowR_[1].run (lowR_[0].run (R));
            sumLL_ += lowL * lowL;
            sumRR_ += lowR * lowR;
            sumLR_ += lowL * lowR;
            const double m = 0.5 * (L + R), s = 0.5 * (L - R);
            sumMM_ += m * m;
            sumSS_ += s * s;
            sumFullLL_ += L * L;
            sumFullRR_ += R * R;
            sumFullLR_ += L * R;
            foldBuf_[(std::size_t) i] = (float) m;
        }
        frames_ += n;

        const float* stereo[2] { l, r };
        const float* fold[2] { foldBuf_.data(), foldBuf_.data() };
        stereo_.process (stereo, n);
        fold_.process (fold, n);

        // The worst 3 s, among passages loud enough to matter (within 20 LU of the programme).
        const double st = stereo_.shortTerm();
        const double integrated = stereo_.integrated();
        if (std::isfinite (st) && st > -70.0 && (! std::isfinite (integrated) || st > integrated - 20.0))
            worstLoss_ = std::max (worstLoss_, lossOf (st, fold_.shortTerm()));
    }
}

TranslationReading TranslationAnalyzer::reading() const noexcept
{
    TranslationReading t;
    t.stereo = channels_ >= 2;
    if (! t.stereo)
        return t;
    t.monoLossLu = lossOf (stereo_.integrated(), fold_.integrated());
    t.worstShortTermLossLu = worstLoss_;
    t.lowCorrelation = correlationOf (sumLR_, sumLL_, sumRR_);
    t.lowLevelDbfs = frames_ > 0.0 ? ratioDb ((sumLL_ + sumRR_) / 2.0, frames_) : floorDb;
    t.sideToMidDb = ratioDb (sumSS_, sumMM_);
    t.correlation = correlationOf (sumFullLR_, sumFullLL_, sumFullRR_);
    return t;
}

std::vector<TranslationIssue> translationIssues (const TranslationReading& t, const TranslationThresholds& th)
{
    std::vector<TranslationIssue> issues;
    if (! t.stereo)
        return issues;

    if (t.monoLossLu > th.monoLossLu || t.worstShortTermLossLu > th.worstShortTermLossLu)
    {
        TranslationIssue i;
        i.id = "mono_fold_down";
        i.severity = t.monoLossLu > th.worstShortTermLossLu ? Severity::problem : Severity::warning;
        i.title = "Level lost in mono";
        i.measured = format ("%.1f LU lost overall", t.monoLossLu) + format (", %.1f LU at the worst moment", t.worstShortTermLossLu);
        i.threshold = format ("more than %.1f LU overall", th.monoLossLu) + format (" or %.1f LU over any 3 s", th.worstShortTermLossLu);
        i.explanation = "Folded to mono (phones, smart speakers, club and venue systems), parts of the mix cancel. "
                        "Fully decorrelated stereo loses 3 LU; losing more means some content is out of phase.";
        i.remedies = { listenMono(), imaging ("width", "Imaging: width") };
        issues.push_back (std::move (i));
    }

    if (t.lowLevelDbfs > th.lowLevelGateDbfs && t.lowCorrelation < th.lowCorrelationWarning)
    {
        TranslationIssue i;
        i.id = "low_end_phase";
        i.severity = t.lowCorrelation < th.lowCorrelationProblem ? Severity::problem : Severity::warning;
        i.title = i.severity == Severity::problem ? "Low end out of phase" : "Wide low end";
        i.measured = format ("correlation %.2f below 120 Hz", t.lowCorrelation);
        i.threshold = format ("below %.2f", th.lowCorrelationWarning) + format (" (out of phase below %.2f)", th.lowCorrelationProblem);
        i.explanation = "Bass that differs between left and right loses level in mono and on systems with one subwoofer, "
                        "and is a problem for vinyl cutting. Below 0 the left and right low end mostly cancel.";
        i.remedies = { listenMono(), imaging ("mono_bass", "Imaging: mono bass") };
        issues.push_back (std::move (i));
    }

    if (t.sideToMidDb > th.sideToMidWarningDb)
    {
        TranslationIssue i;
        i.id = "stereo_width";
        i.severity = t.sideToMidDb >= th.sideToMidProblemDb ? Severity::problem : Severity::warning;
        i.title = "Very wide stereo image";
        i.measured = format ("side %.1f dB relative to mid", t.sideToMidDb) + format (" (correlation %.2f)", t.correlation);
        i.threshold = format ("above %.1f dB", th.sideToMidWarningDb) + format (" (more side than mid above %.1f dB)", th.sideToMidProblemDb);
        i.explanation = "When the side signal is nearly as strong as the mid, the image is diffuse, the centre weakens, "
                        "and mono playback loses much of the mix.";
        i.remedies = { listenMono(), imaging ("width", "Imaging: width") };
        issues.push_back (std::move (i));
    }

    std::stable_sort (issues.begin(), issues.end(),
                      [] (const TranslationIssue& a, const TranslationIssue& b) { return a.severity == Severity::problem && b.severity != Severity::problem; });
    return issues;
}
} // namespace cirrus::core
