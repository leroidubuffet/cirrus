#include "TruePeakGate.h"

#include "StressSignals.h"

#include <cirrus/codec/Codec.h>
#include <cirrus/core/LoudnessMeter.h>
#include <cirrus/core/TruePeakLimiter.h>
#include <cirrus/core/Version.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace cirrus::cli
{
namespace
{
    using Planar = std::vector<std::vector<float>>;

    double truePeak (const Planar& x, double rate)
    {
        core::LoudnessMeter meter;
        meter.prepare (rate, (int) x.size());
        std::vector<const float*> ptrs;
        for (const auto& ch : x)
            ptrs.push_back (ch.data());
        meter.process (ptrs.data(), (int) x[0].size());
        return meter.truePeak();
    }

    /** Limited and aligned: the limiter's latency removed, same length as the input. */
    Planar limit (Planar x, double rate, double ceiling)
    {
        core::TruePeakLimiter lim;
        lim.prepare (rate, 512, (int) x.size());
        lim.setSettings ({ ceiling, 5.0, 40.0, 1.0 });
        const int d = lim.latencySamples();
        const int n = (int) x[0].size();
        for (auto& ch : x)
            ch.resize ((std::size_t) (n + d), 0.0f);
        std::vector<float*> ptrs (x.size());
        for (int start = 0; start < n + d; start += 512)
        {
            for (std::size_t c = 0; c < x.size(); ++c)
                ptrs[c] = x[c].data() + start;
            lim.process (ptrs.data(), (int) x.size(), std::min (512, n + d - start));
        }
        for (auto& ch : x)
            ch.erase (ch.begin(), ch.begin() + d);
        return x;
    }

    struct CodecResult
    {
        bool ran = false;
        double truePeak = 0.0;
        std::string why;  ///< when it did not run
    };

    struct Row
    {
        int rate = 0;
        std::string signal;
        double input = 0.0, output = 0.0;
        bool holds = false;
        std::vector<CodecResult> codecs;
    };

    struct CodecColumn
    {
        codec::Kind kind;
        int kbps;
        bool available;
        std::string label() const { return std::string (codec::name (kind)) + " " + std::to_string (kbps); }
    };

    std::string db (double v)
    {
        char buf[24];
        std::snprintf (buf, sizeof (buf), "%.2f", v);
        return buf;
    }

    std::string codecCell (const CodecResult& c, double ceiling)
    {
        if (! c.ran)
            return "n/a";
        std::string s = db (c.truePeak);
        if (c.truePeak > 0.0)
            s += " clips";
        else if (c.truePeak > ceiling)
            s += " over";
        return s;
    }

    void writeFile (const std::string& path, const std::string& text, bool append)
    {
        std::ofstream f (path, append ? std::ios::app : std::ios::trunc);
        if (! f)
            throw std::runtime_error ("cannot write " + path);
        f << text;
    }
} // namespace

int truePeakGate (const Args& args)
{
    const double ceiling = args.number ("ceiling", -1.0);
    const bool runCodecs = ! args.flag ("no-codecs");
    std::vector<int> rates { 44100, 48000, 96000 };
    if (args.flag ("rate"))
        rates = { (int) args.number ("rate", 48000) };

    // The codecs the platforms in docs/delivery-report.md stream: Apple and Spotify's AAC 256,
    // Spotify's Vorbis 320.
    std::vector<CodecColumn> columns;
    if (runCodecs)
        for (auto [kind, kbps] : { std::pair { codec::Kind::aac, 256 }, std::pair { codec::Kind::vorbis, 320 } })
            columns.push_back ({ kind, kbps, codec::available (kind) });

    std::vector<Row> rows;
    int failures = 0;
    for (int rate : rates)
        for (auto& [name, signal] : test::stressSignals (rate))
        {
            Row row;
            row.rate = rate;
            row.signal = name;
            row.input = truePeak (signal, rate);
            const auto y = limit (signal, rate, ceiling);
            row.output = truePeak (y, rate);
            row.holds = ! (row.output > ceiling);
            failures += row.holds ? 0 : 1;
            for (const auto& col : columns)
            {
                CodecResult c;
                if (col.available)
                {
                    try
                    {
                        const auto r = codec::roundTrip (y, rate, { col.kind, col.kbps });
                        c.ran = true;
                        c.truePeak = truePeak (r.channels, rate);
                    }
                    catch (const std::exception& e)
                    {
                        c.why = e.what();
                    }
                }
                else
                    c.why = std::string (codec::name (col.kind)) + " encoder not available on this system";
                row.codecs.push_back (c);
            }
            rows.push_back (std::move (row));
            std::fprintf (stderr, ".");
        }
    std::fprintf (stderr, "\n");

    // ---- Markdown ----
    std::ostringstream md;
    md << "## True-peak gate (M1, #28): " << (failures == 0 ? "pass" : "FAIL") << "\n\n";
    md << "Stress suite through `core::TruePeakLimiter` at a " << db (ceiling) << " dBTP ceiling, default settings, "
       << "measured with Cirrus's BS.1770-5 meter. Cirrus " << core::versionString() << ".\n\n";
    md << "| Rate | Signal | Input dBTP | Output dBTP | Ceiling holds |";
    for (const auto& col : columns)
        md << " " << col.label() << " dBTP |";
    md << "\n|---|---|---|---|---|";
    for (std::size_t i = 0; i < columns.size(); ++i)
        md << "---|";
    md << "\n";
    for (const auto& r : rows)
    {
        md << "| " << r.rate << " | " << r.signal << " | " << db (r.input) << " | " << db (r.output) << " | " << (r.holds ? "yes" : "**NO**") << " |";
        for (const auto& c : r.codecs)
            md << " " << codecCell (c, ceiling) << " |";
        md << "\n";
    }
    if (! columns.empty())
    {
        int over = 0, clips = 0, ran = 0;
        for (const auto& r : rows)
            for (const auto& c : r.codecs)
                if (c.ran)
                {
                    ++ran;
                    over += c.truePeak > ceiling ? 1 : 0;
                    clips += c.truePeak > 0.0 ? 1 : 0;
                }
        std::vector<std::string> reasons;
        for (const auto& r : rows)
            for (const auto& c : r.codecs)
                if (! c.ran && std::find (reasons.begin(), reasons.end(), c.why) == reasons.end())
                    reasons.push_back (c.why);
        for (const auto& why : reasons)
            md << "\nn/a: " << why << "\n";
        md << "\nCodec columns: the decoded true peak of each limited output (aligned round trip, docs/codec-round-trip.md; "
           << "96 kHz outputs are encoded at 48 kHz, as the platforms do). "
           << "\"over\" is above the ceiling, \"clips\" above 0 dBTP. These are reported, not failed: a ceiling cannot "
           << "promise what a lossy encoder does. " << over << " of " << ran << " encodes went over the ceiling, " << clips
           << " clipped.\n";
    }

    // ---- JSON ----
    std::ostringstream js;
    js << "{\n  \"ceiling_dbtp\": " << ceiling << ",\n  \"passed\": " << (failures == 0 ? "true" : "false") << ",\n  \"rows\": [";
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const auto& r = rows[i];
        js << (i ? "," : "") << "\n    {\"rate\": " << r.rate << ", \"signal\": \"" << r.signal << "\", \"input_dbtp\": " << db (r.input)
           << ", \"output_dbtp\": " << db (r.output) << ", \"holds\": " << (r.holds ? "true" : "false");
        for (std::size_t k = 0; k < columns.size(); ++k)
        {
            js << ", \"" << (columns[k].kind == codec::Kind::aac ? "aac" : "vorbis") << "_" << columns[k].kbps << "_dbtp\": ";
            js << (r.codecs[k].ran ? db (r.codecs[k].truePeak) : std::string ("null"));
        }
        js << "}";
    }
    js << "\n  ]\n}\n";

    if (args.flag ("markdown-out"))
        writeFile (args.get ("markdown-out", ""), md.str() + "\n", true);
    if (args.flag ("json-out"))
        writeFile (args.get ("json-out", ""), js.str(), false);
    std::fputs (md.str().c_str(), stdout);
    return failures == 0 ? exitOk : exitMismatch;
}
} // namespace cirrus::cli
