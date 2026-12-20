#include "Aliasing.h"

#include "Json.h"
#include "Modules.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <fstream>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace cirrus::cli
{
namespace
{
    using Complex = std::complex<double>;

    // The Python reference's constants (reference/cirrus_ref/aliasing.py).
    constexpr int frames = 1 << 16;
    constexpr int settle = 8192;  // skipped at the start: filter start-up
    constexpr int analysed = frames - settle;
    constexpr int excludeBins = 12;  // around each harmonic: the window's main lobe
    constexpr double sampleRate = 48000.0;
    constexpr double amplitude = 2.0;  // 7 dB over the -1 dBFS ceiling

    /** Mixed-radix DFT, by the smallest prime factor first. analysed = 2^13 * 7. */
    std::vector<Complex> dft (const std::vector<Complex>& x)
    {
        const std::size_t n = x.size();
        if (n == 1)
            return x;
        std::size_t p = 2;
        while (n % p != 0)
            ++p;
        const std::size_t m = n / p;

        std::vector<std::vector<Complex>> sub (p);
        for (std::size_t r = 0; r < p; ++r)
        {
            std::vector<Complex> part (m);
            for (std::size_t j = 0; j < m; ++j)
                part[j] = x[j * p + r];
            sub[r] = dft (part);
        }

        std::vector<Complex> out (n);
        for (std::size_t k = 0; k < n; ++k)
        {
            Complex sum = 0.0;
            for (std::size_t r = 0; r < p; ++r)
            {
                const double angle = -2.0 * std::numbers::pi * (double) ((r * k) % n) / (double) n;
                sum += sub[r][k % m] * std::polar (1.0, angle);
            }
            out[k] = sum;
        }
        return out;
    }

    /** Zeroth-order modified Bessel function of the first kind, by its power series. */
    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 500 && term > sum * 1e-17; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    }

    /** scipy.signal.windows.kaiser (symmetric). */
    std::vector<double> kaiser (int length, double beta)
    {
        std::vector<double> w ((std::size_t) length);
        const double norm = besselI0 (beta);
        for (int i = 0; i < length; ++i)
        {
            const double t = 2.0 * i / (length - 1) - 1.0;
            w[(std::size_t) i] = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - t * t))) / norm;
        }
        return w;
    }

    double binCentred (double freq) { return std::round (freq * analysed / sampleRate) * sampleRate / analysed; }

    /** Strongest non-harmonic component from 20 Hz to 20 kHz, in dB relative to the strongest bin. */
    double worstAliasDb (const std::vector<float>& y, double f0)
    {
        static const auto window = kaiser (analysed, 20.0);
        std::vector<Complex> x ((std::size_t) analysed);
        for (std::size_t i = 0; i < x.size(); ++i)
            x[i] = (double) y[i] * window[i];
        const auto spectrum = dft (x);

        const double binHz = sampleRate / analysed;
        const double near = excludeBins * binHz;
        const int harmonics = (int) (sampleRate / 2.0 / f0);
        double peak = 0.0, worst = 0.0;
        for (std::size_t k = 0; k <= (std::size_t) analysed / 2; ++k)
        {
            const double magnitude = std::abs (spectrum[k]);
            peak = std::max (peak, magnitude);
            const double f = (double) k * binHz;
            if (f < 20.0 || f > 20000.0)
                continue;
            bool harmonic = false;
            for (int h = 1; h <= harmonics && ! harmonic; ++h)
                harmonic = std::abs (f - h * f0) <= near;
            if (! harmonic)
                worst = std::max (worst, magnitude);
        }
        return 20.0 * std::log10 (worst / peak);
    }

    std::vector<float> sine (double freq, double level)
    {
        std::vector<float> x ((std::size_t) frames);
        for (int i = 0; i < frames; ++i)
            x[(std::size_t) i] = (float) (level * std::sin (2.0 * std::numbers::pi * freq * i / sampleRate));
        return x;
    }

    /** The analysis must read a known -80 dB component back, and see nothing in a clean sine. */
    void calibrate (double& injected, double& clean)
    {
        const double f0 = binCentred (1000.0), f1 = binCentred (1500.0);
        std::vector<float> y ((std::size_t) analysed), pure ((std::size_t) analysed);
        for (int i = 0; i < analysed; ++i)
        {
            const double t = 2.0 * std::numbers::pi * i / sampleRate;
            pure[(std::size_t) i] = (float) (0.5 * std::sin (f0 * t));
            y[(std::size_t) i] = (float) (0.5 * std::sin (f0 * t) + 0.5e-4 * std::sin (f1 * t));
        }
        injected = worstAliasDb (y, f0);
        clean = worstAliasDb (pure, f0);
        if (std::abs (injected + 80.0) > 0.05 || clean > -120.0)
            throw std::runtime_error ("aliasing analysis failed its self-check: a -80 dB component read "
                                      + std::to_string (injected) + " dB, a clean sine "
                                      + std::to_string (clean) + " dB");
    }

    struct Case
    {
        const char* module;
        double frequency;
        std::optional<double> limitDb;  // docs/metrics.md
    };

    // Limits: the clipper's are the Python reference test's (docs/clipper.md). The others sit
    // about 3 dB above the figure first measured, to catch regressions rather than grade the
    // module, and never below -120 dB: under that, figures are rounding noise that differs
    // between compilers and processors.
    const Case cases[] {
        { "clip-hard", 1000.0, -100.0 }, { "clip-hard", 5000.0, -80.0 }, { "clip-hard", 9000.0, -70.0 },
        { "clip-soft", 1000.0, -120.0 }, { "clip-soft", 5000.0, -101.0 }, { "clip-soft", 9000.0, -86.0 },
        { "limit", 1000.0, -75.0 },      { "limit", 5000.0, -75.0 },      { "limit", 9000.0, -120.0 },
        { "compress", 1000.0, -120.0 },      { "compress", 5000.0, -120.0 },      { "compress", 9000.0, -120.0 },
        { "compress-peak", 1000.0, -80.0 },  { "compress-peak", 5000.0, -80.0 },  { "compress-peak", 9000.0, -93.0 },
        { "compress-fast", 1000.0, -56.0 },  { "compress-fast", 5000.0, -56.0 },  { "compress-fast", 9000.0, -65.0 },
        { "multiband", 1000.0, -120.0 },     { "multiband", 5000.0, -120.0 },     { "multiband", 9000.0, -120.0 },
        { "multiband-linear", 1000.0, -120.0 }, { "multiband-linear", 5000.0, -120.0 }, { "multiband-linear", 9000.0, -120.0 },
        { "limit-tp", 1000.0, -120.0 },  { "limit-tp", 5000.0, -120.0 },  { "limit-tp", 9000.0, -120.0 },
        { "chain", 1000.0, -120.0 },     { "chain", 5000.0, -120.0 },     { "chain", 9000.0, -120.0 },
    };

    std::string jsonNumber (double v)
    {
        char buf[32];
        std::snprintf (buf, sizeof (buf), "%.6g", v);
        return buf;
    }
} // namespace

int aliasing (const Args& args)
{
    if (! args.positional.empty())
        throw std::invalid_argument ("usage: aliasing [--check] [--json-out F] [--markdown-out F]");

    double injected = 0.0, clean = 0.0;
    calibrate (injected, clean);

    struct Row
    {
        Case c;
        double f0;
        double db;
        bool pass;
    };
    std::vector<Row> rows;
    for (const auto& c : cases)
    {
        auto modules = makeModules();
        const auto it = modules.find (c.module);
        if (it == modules.end())
            throw std::logic_error (std::string ("aliasing: no module ") + c.module);

        const double f0 = binCentred (c.frequency);
        Audio in;
        in.sampleRate = sampleRate;
        in.channels.push_back (sine (f0, amplitude));
        const auto out = runModule (it->second, in, 512);
        const std::vector<float> y (out.channels[0].begin() + settle, out.channels[0].end());
        const double db = worstAliasDb (y, f0);
        rows.push_back ({ c, f0, db, ! c.limitDb || db <= *c.limitDb });
    }
    const bool passed = std::all_of (rows.begin(), rows.end(), [] (const Row& r) { return r.pass; });

    std::printf ("Worst alias, 20 Hz to 20 kHz, relative to the fundamental (sine at amplitude 2.0, 48 kHz)\n");
    std::printf ("Self-check: a -80 dB component read %.3f dB; a clean sine %.1f dB\n\n", injected, clean);
    std::printf ("%-17s %8s %12s %10s\n", "module", "sine", "worst alias", "limit");
    for (const auto& r : rows)
    {
        char limit[16] = "-";
        if (r.c.limitDb)
            std::snprintf (limit, sizeof (limit), "%.1f dB", *r.c.limitDb);
        std::printf ("%-17s %5.0f Hz %9.1f dB %10s%s\n", r.c.module, r.c.frequency, r.db, limit, r.pass ? "" : "  FAIL");
    }

    if (args.flag ("json-out"))
    {
        std::string js = "{\n  \"sample_rate\": 48000,\n  \"amplitude\": 2,\n  \"self_check_db\": " + jsonNumber (injected)
                         + ",\n  \"passed\": " + (passed ? "true" : "false") + ",\n  \"rows\": [\n";
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            const auto& r = rows[i];
            js += std::string ("    {\"module\": \"") + r.c.module + "\", \"frequency_hz\": " + jsonNumber (r.c.frequency)
                  + ", \"worst_alias_db\": " + jsonNumber (r.db)
                  + ", \"limit_db\": " + (r.c.limitDb ? jsonNumber (*r.c.limitDb) : "null")
                  + ", \"pass\": " + (r.pass ? "true" : "false") + "}" + (i + 1 < rows.size() ? ",\n" : "\n");
        }
        js += "  ]\n}\n";
        std::ofstream out (args.get ("json-out", ""));
        if (! (out << js))
            throw std::runtime_error ("cannot write " + args.get ("json-out", ""));
    }

    if (args.flag ("markdown-out"))
    {
        std::ofstream md (args.get ("markdown-out", ""), std::ios::app);
        md << "### Aliasing (#14, #39)\n\nWorst alias from 20 Hz to 20 kHz, relative to the fundamental, for a sine at "
              "amplitude 2.0 at 48 kHz. Lower is better.\n\n| Module | Sine | Worst alias | Limit |\n|---|---|---|---|\n";
        for (const auto& r : rows)
        {
            char line[160];
            std::snprintf (line, sizeof (line), "| %s | %.0f Hz | %.1f dB | %s%s |\n", r.c.module, r.c.frequency, r.db,
                           r.c.limitDb ? (jsonNumber (*r.c.limitDb) + " dB").c_str() : "none",
                           r.pass ? "" : " **FAIL**");
            md << line;
        }
        md << "\n";
        if (! md)
            throw std::runtime_error ("cannot write " + args.get ("markdown-out", ""));
    }

    std::printf ("\n%s\n", passed ? "PASS" : "FAIL: a module aliases more than its limit");
    return args.flag ("check") && ! passed ? exitMismatch : exitOk;
}
} // namespace cirrus::cli
