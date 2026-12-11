#include "Conformance.h"

#include "WavFile.h"

#include <cirrus/core/LoudnessMeter.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <numbers>
#include <optional>
#include <regex>
#include <stdexcept>
#include <string>
#include <vector>

namespace cirrus::cli
{
namespace
{
    constexpr double negInf = -std::numeric_limits<double>::infinity();

    // ---- Measuring -------------------------------------------------------------------------

    /** Every reading the checks need: momentary and short-term after each 10 ms hop, then the totals. */
    struct Trace
    {
        double hopSeconds = 0.01;
        std::vector<double> momentary, shortTerm;
        double integrated = negInf, loudnessRange = 0.0, truePeak = negInf;

        /** Reading j covers audio up to (j + 1) * hopSeconds. */
        double timeOf (std::size_t j) const { return double (j + 1) * hopSeconds; }
    };

    /** BS.1770 weights by channel count: L R C Ls Rs, or L R C LFE Ls Rs. */
    std::vector<double> defaultWeights (int channels)
    {
        if (channels == 5)
            return { 1.0, 1.0, 1.0, 1.41, 1.41 };
        if (channels == 6)
            return { 1.0, 1.0, 1.0, 0.0, 1.41, 1.41 };
        return std::vector<double> ((std::size_t) channels, 1.0);
    }

    Trace measureTrace (const Audio& audio)
    {
        core::LoudnessMeter meter;
        meter.prepare (audio.sampleRate, audio.numChannels());
        const auto weights = defaultWeights (audio.numChannels());
        for (int c = 0; c < audio.numChannels(); ++c)
            meter.setChannelWeight (c, weights[(std::size_t) c]);

        Trace t;
        const int hop = meter.hopLength();
        t.hopSeconds = hop / audio.sampleRate;
        std::vector<const float*> ptrs ((std::size_t) audio.numChannels());
        for (int start = 0; start < audio.numFrames(); start += hop)
        {
            const int n = std::min (hop, audio.numFrames() - start);
            for (int c = 0; c < audio.numChannels(); ++c)
                ptrs[(std::size_t) c] = audio.channels[(std::size_t) c].data() + start;
            meter.process (ptrs.data(), n);
            if (n == hop)
            {
                t.momentary.push_back (meter.momentary());
                t.shortTerm.push_back (meter.shortTerm());
            }
        }
        t.integrated = meter.integrated();
        t.loudnessRange = meter.loudnessRange();
        t.truePeak = meter.truePeak();
        return t;
    }

    // ---- Checks ----------------------------------------------------------------------------

    struct Check
    {
        std::string what;
        double measured;
        double expected;
        double below;  // allowed amount under expected
        double above;  // allowed amount over expected

        bool pass() const
        {
            return std::isfinite (measured) && measured >= expected - below - 1e-9 && measured <= expected + above + 1e-9;
        }
    };

    Check within (std::string what, double measured, double expected, double tolerance)
    {
        return { std::move (what), measured, expected, tolerance, tolerance };
    }

    /** Highest reading whose time falls in (from, to]. */
    double maxIn (const Trace& t, const std::vector<double>& readings, double from, double to)
    {
        double best = negInf;
        for (std::size_t j = 0; j < readings.size(); ++j)
        {
            const double time = t.timeOf (j);
            if (time > from + 1e-9 && time <= to + 1e-9)
                best = std::max (best, readings[j]);
        }
        return best;
    }

    /** Lowest and highest reading from time `from` to the end: for "constant after" requirements. */
    std::pair<double, double> rangeFrom (const Trace& t, const std::vector<double>& readings, double from)
    {
        double lo = std::numeric_limits<double>::infinity(), hi = negInf;
        for (std::size_t j = 0; j < readings.size(); ++j)
            if (t.timeOf (j) >= from - 1e-9)
            {
                lo = std::min (lo, readings[j]);
                hi = std::max (hi, readings[j]);
            }
        return { lo, hi };
    }

    // ---- Signals ---------------------------------------------------------------------------

    /** A run of 1 kHz tone at a peak level in dBFS, or silence when level is empty. */
    struct Segment
    {
        std::optional<double> levelDbfs;
        double seconds;
    };

    /** "Stereo sine wave, 1000 Hz ... in phase to both channels", continuous in phase across segments. */
    Audio tones (double fs, const std::vector<Segment>& segments, int channels = 2)
    {
        std::vector<float> x;
        long long n = 0;
        for (const auto& seg : segments)
        {
            const auto count = (long long) std::llround (seg.seconds * fs);
            const double gain = seg.levelDbfs ? std::pow (10.0, *seg.levelDbfs / 20.0) : 0.0;
            for (long long i = 0; i < count; ++i, ++n)
                x.push_back ((float) (gain * std::sin (2.0 * std::numbers::pi * 1000.0 * double (n) / fs)));
        }
        Audio a;
        a.sampleRate = fs;
        a.channels.assign ((std::size_t) channels, x);
        return a;
    }

    /** Raised-cosine fade over `seconds` at both ends, as Tech 3341 asks for the true-peak tones. */
    void taper (std::vector<double>& x, double fs, double seconds)
    {
        const auto n = std::min (x.size() / 2, (std::size_t) std::llround (seconds * fs));
        for (std::size_t i = 0; i < n; ++i)
        {
            const double g = 0.5 - 0.5 * std::cos (std::numbers::pi * double (i) / double (n));
            x[i] *= g;
            x[x.size() - 1 - i] *= g;
        }
    }

    Audio stereo (double fs, const std::vector<double>& x)
    {
        Audio a;
        a.sampleRate = fs;
        a.channels.assign (2, std::vector<float> (x.begin(), x.end()));
        return a;
    }

    /** Cases 15-19: 1 s stereo sine at fs / divisor, peak amplitude in FFS, starting phase in degrees. */
    Audio truePeakSine (double fs, int divisor, double amplitude, double phaseDegrees)
    {
        std::vector<double> x ((std::size_t) fs);
        const double phase = phaseDegrees * std::numbers::pi / 180.0;
        for (std::size_t n = 0; n < x.size(); ++n)
            x[n] = amplitude * std::sin (2.0 * std::numbers::pi * double (n) / divisor + phase);
        taper (x, fs, 0.01);
        return stereo (fs, x);
    }

    /** Cases 20-23: at 4 fs, a 0.5 FFS sine at fs/6 containing one period of a 1.0 FFS sine at fs/4,
        continuous in phase, then low-pass filtered and decimated to fs starting at `offset`. */
    Audio truePeakBurst (double fs, int offset)
    {
        constexpr int up = 4;
        const auto total = (std::size_t) (fs * up);     // 1 s at 4 fs
        const std::size_t burstStart = total / 2 - (total / 2) % 24;  // a whole number of fs/6 periods: phase 0
        std::vector<double> hi (total);
        double phase = 0.0;
        for (std::size_t n = 0; n < total; ++n)
        {
            const bool inBurst = n >= burstStart && n < burstStart + 16;
            hi[n] = (inBurst ? 1.0 : 0.5) * std::sin (phase);
            phase += 2.0 * std::numbers::pi / (inBurst ? 16.0 : 24.0);  // fs/4 or fs/6 at the 4 fs rate
        }
        taper (hi, fs * up, 0.01);

        // Anti-aliasing low-pass at 4 fs: Kaiser-windowed sinc, cut-off 0.45 fs, 511 taps, beta 10.
        constexpr int taps = 511;
        constexpr double beta = 10.0;
        const double cutoff = 0.45 / up;  // cycles per sample at 4 fs
        const auto i0 = [] (double v)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 200 && term > sum * 1e-17; ++k)
            {
                term *= (v * v / 4.0) / (double (k) * double (k));
                sum += term;
            }
            return sum;
        };
        std::vector<double> h (taps);
        const double centre = (taps - 1) / 2.0;
        for (int k = 0; k < taps; ++k)
        {
            const double m = k - centre;
            const double sinc = m == 0.0 ? 2.0 * cutoff : std::sin (2.0 * std::numbers::pi * cutoff * m) / (std::numbers::pi * m);
            const double r = m / centre;
            h[(std::size_t) k] = sinc * i0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0 (beta);
        }

        std::vector<double> lo;
        for (std::size_t n = (std::size_t) offset; n < total; n += up)
        {
            double acc = 0.0;
            for (int k = 0; k < taps; ++k)
            {
                const auto idx = (long long) n - (long long) k + (long long) centre;  // zero-phase
                if (idx >= 0 && idx < (long long) total)
                    acc += h[(std::size_t) k] * hi[(std::size_t) idx];
            }
            lo.push_back (acc);
        }
        return stereo (fs, lo);
    }

    // ---- Cases -----------------------------------------------------------------------------

    struct Case
    {
        std::string id;           // e.g. "3341-16"
        std::string description;
        /** Signals to measure, each with the meter reset; empty for cases that need the EBU recordings. */
        std::function<std::vector<Audio> (double fs)> make;
        std::function<std::vector<Check> (const std::vector<Trace>&)> evaluate;
    };

    std::vector<Check> finalMSI (const Trace& t, double level)
    {
        return { within ("M", t.momentary.empty() ? negInf : t.momentary.back(), level, 0.1),
                 within ("S", t.shortTerm.empty() ? negInf : t.shortTerm.back(), level, 0.1),
                 within ("I", t.integrated, level, 0.1) };
    }

    std::vector<Check> integratedIs (const std::vector<Trace>& ts, double level)
    {
        return { within ("I", ts.front().integrated, level, 0.1) };
    }

    std::vector<Check> lraIs (const std::vector<Trace>& ts, double lra)
    {
        return { within ("LRA", ts.front().loudnessRange, lra, 1.0) };
    }

    std::vector<Check> truePeakIs (const std::vector<Trace>& ts, double dbtp)
    {
        return { { "max true peak", ts.front().truePeak, dbtp, 0.4, 0.2 } };
    }

    std::vector<Case> allCases()
    {
        using S = Segment;
        const auto one = [] (Audio a) { return std::vector<Audio> { std::move (a) }; };
        std::vector<Case> cases;

        // ---- Tech 3341 Table 1 ----
        cases.push_back ({ "3341-1", "1 kHz stereo sine at -23 dBFS, 20 s",
                           [=] (double fs) { return one (tones (fs, { S { -23.0, 20.0 } })); },
                           [] (auto& ts) { return finalMSI (ts.front(), -23.0); } });
        cases.push_back ({ "3341-2", "As #1 at -33 dBFS",
                           [=] (double fs) { return one (tones (fs, { S { -33.0, 20.0 } })); },
                           [] (auto& ts) { return finalMSI (ts.front(), -33.0); } });
        cases.push_back ({ "3341-3", "10 s at -36, 60 s at -23, 10 s at -36 dBFS",
                           [=] (double fs) { return one (tones (fs, { S { -36.0, 10 }, S { -23.0, 60 }, S { -36.0, 10 } })); },
                           [] (auto& ts) { return integratedIs (ts, -23.0); } });
        cases.push_back ({ "3341-4", "-72, -36, -23, -36, -72 dBFS for 10, 10, 60, 10, 10 s",
                           [=] (double fs)
                           {
                               return one (tones (fs, { S { -72.0, 10 }, S { -36.0, 10 }, S { -23.0, 60 },
                                                        S { -36.0, 10 }, S { -72.0, 10 } }));
                           },
                           [] (auto& ts) { return integratedIs (ts, -23.0); } });
        cases.push_back ({ "3341-5", "20 s at -26, 20.1 s at -20, 20 s at -26 dBFS",
                           [=] (double fs) { return one (tones (fs, { S { -26.0, 20 }, S { -20.0, 20.1 }, S { -26.0, 20 } })); },
                           [] (auto& ts) { return integratedIs (ts, -23.0); } });
        cases.push_back ({ "3341-6", "5.0 channels: -28 dBFS L and R, -24 C, -30 Ls and Rs, 20 s",
                           [=] (double fs)
                           {
                               Audio a = tones (fs, { S { 0.0, 20 } }, 5);
                               const double levels[5] { -28.0, -28.0, -24.0, -30.0, -30.0 };
                               for (int c = 0; c < 5; ++c)
                                   for (auto& v : a.channels[(std::size_t) c])
                                       v = (float) (v * std::pow (10.0, levels[c] / 20.0));
                               return one (std::move (a));
                           },
                           [] (auto& ts) { return integratedIs (ts, -23.0); } });
        cases.push_back ({ "3341-7", "Authentic programme 1, narrow loudness range (EBU file only)", nullptr,
                           [] (auto& ts) { return integratedIs (ts, -23.0); } });
        cases.push_back ({ "3341-8", "Authentic programme 2, wide loudness range (EBU file only)", nullptr,
                           [] (auto& ts) { return integratedIs (ts, -23.0); } });
        cases.push_back ({ "3341-9", "(1.34 s at -20, 1.66 s at -30 dBFS) x 5: S constant after 3 s",
                           [=] (double fs)
                           {
                               std::vector<S> segs;
                               for (int i = 0; i < 5; ++i)
                                   segs.insert (segs.end(), { S { -20.0, 1.34 }, S { -30.0, 1.66 } });
                               return one (tones (fs, segs));
                           },
                           [] (auto& ts)
                           {
                               const auto [lo, hi] = rangeFrom (ts.front(), ts.front().shortTerm, 3.0);
                               return std::vector<Check> { within ("min S after 3 s", lo, -23.0, 0.1),
                                                           within ("max S after 3 s", hi, -23.0, 0.1) };
                           } });
        cases.push_back ({ "3341-10", "20 files of (i x 0.15 s silence, 3 s at -23 dBFS, 1 s silence): max S",
                           [=] (double fs)
                           {
                               std::vector<Audio> v;
                               for (int i = 0; i < 20; ++i)
                                   v.push_back (tones (fs, { S { {}, i * 0.15 }, S { -23.0, 3.0 }, S { {}, 1.0 } }));
                               return v;
                           },
                           [] (auto& ts)
                           {
                               std::vector<Check> out;
                               for (std::size_t i = 0; i < ts.size(); ++i)
                                   out.push_back (within ("max S, file " + std::to_string (i + 1),
                                                          maxIn (ts[i], ts[i].shortTerm, 0.0, 1e9), -23.0, 0.1));
                               return out;
                           } });
        cases.push_back ({ "3341-11", "20 tones (i x 0.15 s silence, 3 s at -38 + i dBFS, 3 - i x 0.15 s silence): max S",
                           [=] (double fs)
                           {
                               std::vector<S> segs;
                               for (int i = 0; i < 20; ++i)
                                   segs.insert (segs.end(), { S { {}, i * 0.15 }, S { -38.0 + i, 3.0 }, S { {}, 3.0 - i * 0.15 } });
                               return one (tones (fs, segs));
                           },
                           [] (auto& ts)
                           {
                               std::vector<Check> out;
                               for (int i = 0; i < 20; ++i)
                                   out.push_back (within ("max S, tone " + std::to_string (i + 1),
                                                          maxIn (ts.front(), ts.front().shortTerm, 6.0 * i, 6.0 * (i + 1)),
                                                          -38.0 + i, 0.1));
                               return out;
                           } });
        cases.push_back ({ "3341-12", "(0.18 s at -20, 0.22 s at -30 dBFS) x 25: M constant after 1 s",
                           [=] (double fs)
                           {
                               std::vector<S> segs;
                               for (int i = 0; i < 25; ++i)
                                   segs.insert (segs.end(), { S { -20.0, 0.18 }, S { -30.0, 0.22 } });
                               return one (tones (fs, segs));
                           },
                           [] (auto& ts)
                           {
                               const auto [lo, hi] = rangeFrom (ts.front(), ts.front().momentary, 1.0);
                               return std::vector<Check> { within ("min M after 1 s", lo, -23.0, 0.1),
                                                           within ("max M after 1 s", hi, -23.0, 0.1) };
                           } });
        cases.push_back ({ "3341-13", "20 files of (i x 20 ms silence, 400 ms at -23 dBFS, 1 s silence): max M",
                           [=] (double fs)
                           {
                               std::vector<Audio> v;
                               for (int i = 0; i < 20; ++i)
                                   v.push_back (tones (fs, { S { {}, i * 0.02 }, S { -23.0, 0.4 }, S { {}, 1.0 } }));
                               return v;
                           },
                           [] (auto& ts)
                           {
                               std::vector<Check> out;
                               for (std::size_t i = 0; i < ts.size(); ++i)
                                   out.push_back (within ("max M, file " + std::to_string (i + 1),
                                                          maxIn (ts[i], ts[i].momentary, 0.0, 1e9), -23.0, 0.1));
                               return out;
                           } });
        cases.push_back ({ "3341-14", "20 tones (i x 20 ms silence, 400 ms at -38 + i dBFS, 400 - i x 20 ms silence): max M",
                           [=] (double fs)
                           {
                               std::vector<S> segs;
                               for (int i = 0; i < 20; ++i)
                                   segs.insert (segs.end(), { S { {}, i * 0.02 }, S { -38.0 + i, 0.4 }, S { {}, 0.4 - i * 0.02 } });
                               return one (tones (fs, segs));
                           },
                           [] (auto& ts)
                           {
                               std::vector<Check> out;
                               for (int i = 0; i < 20; ++i)
                                   out.push_back (within ("max M, tone " + std::to_string (i + 1),
                                                          maxIn (ts.front(), ts.front().momentary, 0.8 * i, 0.8 * (i + 1)),
                                                          -38.0 + i, 0.1));
                               return out;
                           } });

        struct TruePeakCase { const char* id; int divisor; double amplitude, phase, expected; };
        for (const auto& c : { TruePeakCase { "3341-15", 4, 0.50, 0.0, -6.0 }, TruePeakCase { "3341-16", 4, 0.50, 45.0, -6.0 },
                               TruePeakCase { "3341-17", 6, 0.50, 60.0, -6.0 }, TruePeakCase { "3341-18", 8, 0.50, 67.5, -6.0 },
                               TruePeakCase { "3341-19", 4, 1.41, 45.0, 3.0 } })
        {
            char desc[96];
            std::snprintf (desc, sizeof (desc), "Stereo sine at fs/%d, %.2f FFS, phase %.1f degrees", c.divisor, c.amplitude, c.phase);
            cases.push_back ({ c.id, desc,
                               [=] (double fs) { return one (truePeakSine (fs, c.divisor, c.amplitude, c.phase)); },
                               [=] (auto& ts) { return truePeakIs (ts, c.expected); } });
        }
        for (int offset = 0; offset < 4; ++offset)
            cases.push_back ({ "3341-" + std::to_string (20 + offset),
                               "fs/6 sine at 0.5 FFS with one period of fs/4 at 1.0 FFS, made at 4 fs, decimated with offset "
                                   + std::to_string (offset),
                               [=] (double fs) { return one (truePeakBurst (fs, offset)); },
                               [] (auto& ts) { return truePeakIs (ts, 0.0); } });

        // ---- Tech 3342 Table 1 ----
        const auto lraCase = [&] (std::string id, std::vector<double> levels, double expected)
        {
            std::string desc = "20 s tones at";
            for (double l : levels)
                desc += " " + std::to_string ((int) l);
            cases.push_back ({ std::move (id), desc + " dBFS",
                               [=] (double fs)
                               {
                                   std::vector<S> segs;
                                   for (double l : levels)
                                       segs.push_back ({ l, 20.0 });
                                   return one (tones (fs, segs));
                               },
                               [=] (auto& ts) { return lraIs (ts, expected); } });
        };
        lraCase ("3342-1", { -20, -30 }, 10.0);
        lraCase ("3342-2", { -20, -15 }, 5.0);
        lraCase ("3342-3", { -40, -20 }, 20.0);
        lraCase ("3342-4", { -50, -35, -20, -35, -50 }, 15.0);
        cases.push_back ({ "3342-5", "Authentic programme 1, narrow loudness range (EBU file only)", nullptr,
                           [] (auto& ts) { return lraIs (ts, 5.0); } });
        cases.push_back ({ "3342-6", "Authentic programme 2, wide loudness range (EBU file only)", nullptr,
                           [] (auto& ts) { return lraIs (ts, 15.0); } });
        return cases;
    }

    // ---- Reporting -------------------------------------------------------------------------

    struct Result
    {
        std::string caseId, description, source;
        std::vector<Check> checks;
        bool pass() const
        {
            return ! checks.empty() && std::all_of (checks.begin(), checks.end(), [] (auto& c) { return c.pass(); });
        }
    };

    std::string fmt (double v)
    {
        if (! std::isfinite (v))
            return v < 0 ? "-inf" : "inf";
        char buf[32];
        std::snprintf (buf, sizeof (buf), "%.3f", v);
        return buf;
    }

    std::string tolerance (const Check& c)
    {
        if (c.below == c.above)
            return "+/-" + fmt (c.above).substr (0, fmt (c.above).find ('.') + 2);
        return "+" + fmt (c.above).substr (0, 3) + "/-" + fmt (c.below).substr (0, 3);
    }

    std::string jsonString (const std::string& s)
    {
        std::string out = "\"";
        for (char c : s)
        {
            if (c == '"' || c == '\\')
                out += '\\';
            out += c;
        }
        return out + "\"";
    }

    std::string jsonNumber (double v)
    {
        if (! std::isfinite (v))
            return "null";
        char buf[32];
        std::snprintf (buf, sizeof (buf), "%.17g", v);
        return buf;
    }

    std::string toJson (const std::vector<Result>& results, const std::string& mode, double fs)
    {
        const auto passed = std::count_if (results.begin(), results.end(), [] (auto& r) { return r.pass(); });
        std::string out = "{\n  \"suite\": \"EBU Tech 3341 and 3342 minimum requirements\",\n";
        out += "  \"mode\": " + jsonString (mode) + ",\n";
        out += "  \"sample_rate\": " + jsonNumber (fs) + ",\n";
        out += "  \"cases\": " + std::to_string (results.size()) + ",\n";
        out += "  \"passed\": " + std::to_string (passed) + ",\n";
        out += "  \"results\": [\n";
        for (std::size_t i = 0; i < results.size(); ++i)
        {
            const auto& r = results[i];
            out += "    {\"case\": " + jsonString (r.caseId) + ", \"source\": " + jsonString (r.source)
                   + ", \"description\": " + jsonString (r.description) + ", \"pass\": " + (r.pass() ? "true" : "false")
                   + ", \"checks\": [";
            for (std::size_t k = 0; k < r.checks.size(); ++k)
            {
                const auto& c = r.checks[k];
                out += std::string (k ? ", " : "") + "{\"what\": " + jsonString (c.what) + ", \"measured\": "
                       + jsonNumber (c.measured) + ", \"expected\": " + jsonNumber (c.expected) + ", \"tolerance_below\": "
                       + jsonNumber (c.below) + ", \"tolerance_above\": " + jsonNumber (c.above)
                       + ", \"pass\": " + (c.pass() ? "true" : "false") + "}";
            }
            out += std::string ("]}") + (i + 1 < results.size() ? ",\n" : "\n");
        }
        return out + "  ]\n}\n";
    }

    std::string toMarkdown (const std::vector<Result>& results, const std::string& title)
    {
        const auto passed = std::count_if (results.begin(), results.end(), [] (auto& r) { return r.pass(); });
        std::string out = "### " + title + ": " + std::to_string (passed) + " of " + std::to_string (results.size())
                          + " cases pass\n\n| Case | Result | Worst check | Measured | Expected |\n|---|---|---|---|---|\n";
        for (const auto& r : results)
        {
            // Show the failing check, or the one closest to its limit.
            const Check* worst = nullptr;
            double worstMargin = std::numeric_limits<double>::infinity();
            for (const auto& c : r.checks)
            {
                const double margin = std::min (c.measured - (c.expected - c.below), (c.expected + c.above) - c.measured);
                const double m = std::isfinite (margin) ? margin : -std::numeric_limits<double>::infinity();
                if (m < worstMargin)
                {
                    worstMargin = m;
                    worst = &c;
                }
            }
            out += "| " + r.caseId + " | " + (r.pass() ? "pass" : "**FAIL**") + " | "
                   + (worst ? worst->what : "") + " | " + (worst ? fmt (worst->measured) : "") + " | "
                   + (worst ? fmt (worst->expected) + " " + tolerance (*worst) : "") + " |\n";
        }
        return out;
    }

    void printResults (const std::vector<Result>& results)
    {
        for (const auto& r : results)
        {
            std::printf ("%-8s %s  %s  [%s]\n", r.caseId.c_str(), r.pass() ? "pass" : "FAIL", r.description.c_str(),
                         r.source.c_str());
            for (const auto& c : r.checks)
                if (! c.pass())
                    std::printf ("         %-22s measured %s, expected %s %s\n", c.what.c_str(), fmt (c.measured).c_str(),
                                 fmt (c.expected).c_str(), tolerance (c).c_str());
        }
        const auto passed = std::count_if (results.begin(), results.end(), [] (auto& r) { return r.pass(); });
        std::printf ("\n%s: %lld of %zu cases pass\n", passed == (long long) results.size() ? "PASS" : "FAIL",
                     (long long) passed, results.size());
    }

    void writeFile (const std::string& path, const std::string& text, bool append)
    {
        std::ofstream out (path, append ? std::ios::app : std::ios::trunc);
        if (! out)
            throw std::runtime_error ("cannot write " + path);
        out << text;
    }

    /** Case ids a file name refers to: seq-3341-7_seq-3342-5-24bit.wav gives 3341-7 and 3342-5. */
    std::vector<std::string> caseIdsInName (const std::string& name)
    {
        static const std::regex pattern ("(3341|3342)-(?:2011-)?([0-9]+)");
        std::vector<std::string> ids;
        for (auto it = std::sregex_iterator (name.begin(), name.end(), pattern); it != std::sregex_iterator(); ++it)
            ids.push_back ((*it)[1].str() + "-" + (*it)[2].str());
        return ids;
    }
} // namespace

int conformance (const Args& args)
{
    if (! args.positional.empty())
        throw std::invalid_argument ("usage: conformance [--rate R] [--ebu-dir DIR] [--json-out FILE] [--markdown-out FILE]");

    const auto cases = allCases();
    std::vector<Result> results;
    std::string mode;
    double fs = args.number ("rate", 48000.0);

    if (args.flag ("ebu-dir"))
    {
        // Official EBU files: licensed for internal R&D only. Never commit or upload them.
        mode = "official EBU files";
        const std::filesystem::path dir = args.get ("ebu-dir", "");
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::recursive_directory_iterator (dir))
            if (entry.is_regular_file() && entry.path().extension() == ".wav")
                files.push_back (entry.path());
        std::sort (files.begin(), files.end());

        for (const auto& c : cases)
        {
            std::vector<Trace> traces;
            std::vector<std::string> names;
            for (const auto& f : files)
            {
                const auto ids = caseIdsInName (f.filename().string());
                if (std::find (ids.begin(), ids.end(), c.id) == ids.end())
                    continue;
                const auto audio = readWav (f.string());
                fs = audio.sampleRate;
                traces.push_back (measureTrace (audio));
                names.push_back (f.filename().string());
            }
            if (traces.empty())
                continue;
            std::string source;
            for (const auto& n : names)
                source += (source.empty() ? "" : ", ") + n;
            results.push_back ({ c.id, c.description, source, c.evaluate (traces) });
        }
        if (results.empty())
            throw std::runtime_error ("no EBU test files (seq-3341-*.wav, seq-3342-*.wav) found in " + dir.string());
    }
    else
    {
        mode = "synthesized from the specifications";
        for (const auto& c : cases)
        {
            if (! c.make)
                continue;  // authentic programme: needs the EBU recordings
            std::vector<Trace> traces;
            for (const auto& audio : c.make (fs))
                traces.push_back (measureTrace (audio));
            results.push_back ({ c.id, c.description, "synthesized", c.evaluate (traces) });
        }
    }

    printResults (results);
    if (args.flag ("json-out"))
        writeFile (args.get ("json-out", ""), toJson (results, mode, fs), false);
    if (args.flag ("markdown-out"))
    {
        char title[128];
        std::snprintf (title, sizeof (title), "EBU Tech 3341 and 3342, %s at %.0f Hz", mode.c_str(), fs);
        writeFile (args.get ("markdown-out", ""), toMarkdown (results, title) + "\n", true);
    }

    const bool allPass = std::all_of (results.begin(), results.end(), [] (auto& r) { return r.pass(); });
    return allPass ? exitOk : exitMismatch;
}
} // namespace cirrus::cli
