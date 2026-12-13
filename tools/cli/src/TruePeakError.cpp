#include "TruePeakError.h"

#include <cirrus/core/LoudnessMeter.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace cirrus::cli
{
namespace
{
    constexpr int offsetsPerSample = 32;

    struct Row
    {
        double frequency;   // Hz
        double underRead;   // dB, most negative error (0 or below)
        double overRead;    // dB, most positive error (0 or above)
        double idealBound;  // dB, BS.1770-5 Annex 2 worst case for an ideal 4x interpolator
    };

    /** Reading (dB re the exact peak of 1.0) of a lone sinusoidal peak at sample time t0,
        using the meter's interpolator: the highest oversampled value within a quarter period,
        where the cosine is still positive. Wider, and the neighbouring negative peaks would count. */
    double readPeak (const std::vector<double>& kernel, int factor, double fs, double freq, double t0)
    {
        const int taps = ((int) kernel.size() - 1) / factor;  // per phase
        const int delay = taps / 2;                            // phase outputs lag the input by this
        const double quarterPeriod = 0.25 * fs / freq;
        const auto x = [&] (double n) { return std::cos (2.0 * std::numbers::pi * freq * (n - t0) / fs); };

        double best = 0.0;
        const int first = (int) std::floor (t0 - quarterPeriod), last = (int) std::ceil (t0 + quarterPeriod);
        for (int j = first; j <= last; ++j)
            for (int p = 0; p < factor; ++p)
            {
                const double tau = j + double (p) / factor;
                if (std::abs (tau - t0) >= quarterPeriod)
                    continue;
                double v;
                if (p == 0)
                    v = x (j);  // the meter reads the samples themselves
                else
                {
                    // Phase p output at input index j + delay interpolates time j + p / factor.
                    v = 0.0;
                    for (int m = 0; m < taps; ++m)
                        v += kernel[(std::size_t) (p + factor * m)] * x (j + delay - m);
                }
                best = std::max (best, std::abs (v));
            }
        return 20.0 * std::log10 (best);
    }

    /** Log-spaced up to 1 kHz, then every 100 Hz up to 0.49 fs, plus 20 kHz exactly. */
    std::vector<double> frequencies (double fs)
    {
        std::vector<double> f { 20, 50, 100, 200, 500 };
        for (double hz = 1000.0; hz <= 0.49 * fs; hz += 100.0)
            f.push_back (hz);
        if (20000.0 <= 0.49 * fs)
            f.push_back (20000.0);
        std::sort (f.begin(), f.end());
        f.erase (std::unique (f.begin(), f.end()), f.end());
        return f;
    }

    std::string db (double v)
    {
        char buf[16];
        std::snprintf (buf, sizeof (buf), "%+.3f", v);
        return buf;
    }
} // namespace

int truePeakError (const Args& args)
{
    if (! args.positional.empty())
        throw std::invalid_argument (
            "usage: truepeak-error [--rate R] [--json-out F] [--markdown-out F] [--check]");

    const double fs = args.number ("rate", 48000.0);
    const int factor = core::truePeakOversampling (fs);
    const auto kernel = core::truePeakKernel (factor);

    std::vector<Row> rows;
    for (double f : frequencies (fs))
    {
        Row r { f, 0.0, 0.0, 20.0 * std::log10 (std::cos (std::numbers::pi * f / (factor * fs))) };
        for (int k = 0; k < offsetsPerSample; ++k)
        {
            const double err = readPeak (kernel, factor, fs, f, double (k) / offsetsPerSample);  // exact peak is 0 dB
            r.underRead = std::min (r.underRead, err);
            r.overRead = std::max (r.overRead, err);
        }
        rows.push_back (r);
    }

    // Worst cases over the audio band (up to 20 kHz, or 0.45 fs if lower) and up to 0.49 fs.
    const auto method = core::truePeakMethod (fs);
    const double bandLimit = method.bandHz;
    double bandUnder = 0.0, bandOver = 0.0, allUnder = 0.0;
    for (const auto& r : rows)
    {
        allUnder = std::min (allUnder, r.underRead);
        if (r.frequency <= bandLimit + 1e-6)
        {
            bandUnder = std::min (bandUnder, r.underRead);
            bandOver = std::max (bandOver, r.overRead);
        }
    }

    std::printf ("True-peak error at %.0f Hz, %dx oversampling, %d peak positions per sample\n", fs, factor,
                 offsetsPerSample);
    std::printf ("%10s %12s %12s %14s\n", "freq (Hz)", "under-read", "over-read", "ideal 4x bound");
    for (const auto& r : rows)
        if (r.frequency < 1000.0 || std::fmod (r.frequency, 1000.0) == 0.0 || r.frequency > 0.45 * fs)
            std::printf ("%10.0f %12s %12s %14s\n", r.frequency, db (r.underRead).c_str(), db (r.overRead).c_str(),
                     db (r.idealBound).c_str());
    std::printf ("\nUp to %.0f Hz: worst under-read %s dB, worst over-read %s dB. Up to 0.49 fs: worst under-read %s dB.\n",
                 bandLimit, db (bandUnder).c_str(), db (bandOver).c_str(), db (allUnder).c_str());

    if (args.flag ("json-out"))
    {
        std::ofstream out (args.get ("json-out", ""));
        if (! out)
            throw std::runtime_error ("cannot write " + args.get ("json-out", ""));
        out << "{\n  \"sample_rate\": " << fs << ",\n  \"oversampling\": " << factor
            << ",\n  \"positions_per_sample\": " << offsetsPerSample << ",\n  \"band_limit_hz\": " << bandLimit
            << ",\n  \"band_worst_under_read_db\": " << bandUnder << ",\n  \"band_worst_over_read_db\": " << bandOver
            << ",\n  \"published_max_under_read_db\": " << method.maxUnderReadDb
            << ",\n  \"worst_under_read_db\": " << allUnder << ",\n  \"rows\": [\n";
        for (std::size_t i = 0; i < rows.size(); ++i)
            out << "    {\"frequency_hz\": " << rows[i].frequency << ", \"under_read_db\": " << rows[i].underRead
                << ", \"over_read_db\": " << rows[i].overRead << ", \"ideal_bound_db\": " << rows[i].idealBound << "}"
                << (i + 1 < rows.size() ? ",\n" : "\n");
        out << "  ]\n}\n";
    }

    if (args.flag ("markdown-out"))
    {
        std::ofstream out (args.get ("markdown-out", ""), std::ios::app);
        char line[256];
        std::snprintf (line, sizeof (line),
                       "### True-peak error at %.0f Hz\n\nUp to %.0f Hz: worst under-read %s dB, worst over-read %s dB. "
                       "Up to 0.49 fs: worst under-read %s dB.\n\n",
                       fs, bandLimit, db (bandUnder).c_str(), db (bandOver).c_str(), db (allUnder).c_str());
        out << line;
    }

    // Guard the published figure (core::truePeakMethod, docs/true-peak.md): fail if the meter got worse.
    if (args.flag ("check"))
    {
        const bool ok = -bandUnder <= method.maxUnderReadDb + 1e-9 && bandOver <= method.maxOverReadDb;
        std::printf ("%s: worst under-read %.3f dB against the published %.3f dB; worst over-read %.3f dB against %.3f dB\n",
                     ok ? "PASS" : "FAIL", -bandUnder, method.maxUnderReadDb, bandOver, method.maxOverReadDb);
        if (! ok)
            return exitMismatch;
    }
    return exitOk;
}
} // namespace cirrus::cli
