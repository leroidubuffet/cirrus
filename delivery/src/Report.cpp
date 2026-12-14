#include "cirrus/delivery/Report.h"

#include <cirrus/core/LoudnessMeter.h>
#include <cirrus/core/Playback.h>
#include <cirrus/core/Version.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace cirrus::delivery
{
namespace
{
    Measurement measure (const std::vector<std::vector<float>>& channels, double rate, const std::vector<double>& weights)
    {
        core::LoudnessMeter meter;
        meter.prepare (rate, (int) channels.size());
        for (std::size_t c = 0; c < weights.size() && c < channels.size(); ++c)
            meter.setChannelWeight ((int) c, weights[c]);
        std::vector<const float*> ptrs;
        for (const auto& ch : channels)
            ptrs.push_back (ch.data());
        // In slices, so a long master never asks for one huge block.
        const int frames = (int) channels.front().size();
        for (int start = 0; start < frames; start += 65536)
        {
            const int n = std::min (65536, frames - start);
            std::vector<const float*> at;
            for (auto* p : ptrs)
                at.push_back (p + start);
            meter.process (at.data(), n);
        }
        return { meter.integrated(), meter.truePeak(), meter.samplePeak(), meter.loudnessRange() };
    }

    std::string db (double v, const char* unit)
    {
        char buf[48];
        if (! std::isfinite (v))
            std::snprintf (buf, sizeof (buf), "%s %s", v < 0 ? "-inf" : "+inf", unit);
        else
            std::snprintf (buf, sizeof (buf), "%.2f %s", v, unit);
        return buf;
    }

    std::string signedDb (double v)
    {
        char buf[32];
        std::snprintf (buf, sizeof (buf), "%+.2f dB", v);
        return buf;
    }

    Check limitCheck (std::string id, std::string label, double measured, const Limit& limit, const char* unit)
    {
        Check c;
        c.id = std::move (id);
        c.label = std::move (label);
        c.measured = db (measured, unit);
        c.limit = "<= " + db (limit.value, unit);
        // -inf (silence) is under every limit.
        c.verdict = ! (measured > limit.value) ? Verdict::pass : Verdict::fail;
        c.source = limit.source;
        if (c.verdict == Verdict::fail)
            c.detail = "over by " + db (measured - limit.value, "dB");
        return c;
    }

    std::string codecKey (const CodecCheck& cc)
    {
        return std::string (codec::name (cc.kind)) + " " + std::to_string (cc.bitrateKbps);
    }

    struct Decoded
    {
        bool ok = false;
        std::string why;  ///< when not ok
        double truePeak = 0.0;
        int bitrateUsed = 0;
        std::string encoder;
    };

    Decoded decode (const Master& m, const CodecCheck& cc)
    {
        Decoded d;
        if (! codec::available (cc.kind))
        {
            d.why = std::string (codec::name (cc.kind)) + " encoder not available on this system";
            return d;
        }
        try
        {
            const auto r = codec::roundTrip (m.channels, (int) std::lround (m.sampleRate), { cc.kind, cc.bitrateKbps });
            d.ok = true;
            d.truePeak = measure (r.channels, m.sampleRate, m.channelWeights).truePeakDbtp;
            d.bitrateUsed = r.bitrateKbps;
            d.encoder = r.encoder;
        }
        catch (const std::exception& e)
        {
            d.why = e.what();
        }
        return d;
    }

    std::string jsonString (const std::string& s)
    {
        std::string out = "\"";
        for (unsigned char ch : s)
        {
            switch (ch)
            {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (ch < 0x20)
                    {
                        char buf[8];
                        std::snprintf (buf, sizeof (buf), "\\u%04x", ch);
                        out += buf;
                    }
                    else
                        out += (char) ch;
            }
        }
        return out + "\"";
    }

    std::string jsonNumber (double v)
    {
        if (! std::isfinite (v))
            return "null";
        char buf[32];
        std::snprintf (buf, sizeof (buf), "%.4f", v);
        return buf;
    }

    const char* mark (Verdict v)
    {
        switch (v)
        {
            case Verdict::pass: return "PASS";
            case Verdict::fail: return "FAIL";
            case Verdict::advisory: return "NOTE";
            case Verdict::info: return "INFO";
            case Verdict::skipped: return "SKIP";
        }
        return "?";
    }

    std::string format (const Report& r)
    {
        char buf[160];
        std::snprintf (buf, sizeof (buf), "%d Hz, %d ch, %s, %.1f s", r.sampleRate, r.channels,
                       r.isFloat ? "32-bit float" : (std::to_string (r.bitsPerSample) + "-bit PCM").c_str(), r.seconds);
        return buf;
    }

    std::string markdownCell (std::string s)
    {
        std::string out;
        for (char ch : s)
            out += ch == '|' ? std::string ("\\|") : std::string (1, ch);
        return out;
    }
} // namespace

const char* verdictName (Verdict v) noexcept
{
    switch (v)
    {
        case Verdict::pass: return "pass";
        case Verdict::fail: return "fail";
        case Verdict::advisory: return "advisory";
        case Verdict::info: return "info";
        case Verdict::skipped: return "skipped";
    }
    return "?";
}

bool TargetReport::passed() const noexcept
{
    return std::none_of (checks.begin(), checks.end(), [] (const Check& c) { return c.verdict == Verdict::fail; });
}

bool Report::passed() const noexcept
{
    return std::all_of (targets.begin(), targets.end(), [] (const TargetReport& t) { return t.passed(); });
}

Report analyse (const Master& m, const std::vector<const Target*>& targets, const Options& options)
{
    if (m.channels.empty() || m.channels.front().empty())
        throw std::invalid_argument ("delivery report: no audio");
    for (const auto& ch : m.channels)
        if (ch.size() != m.channels.front().size())
            throw std::invalid_argument ("delivery report: channels differ in length");
    for (const auto* t : targets)
        if (t == nullptr)
            throw std::invalid_argument ("delivery report: unknown target");

    Report r;
    r.master = m.name;
    r.cirrusVersion = core::versionLabel();
    r.cirrusChannel = core::channelName (core::channel());
    r.sampleRate = (int) std::lround (m.sampleRate);
    r.channels = (int) m.channels.size();
    r.bitsPerSample = m.bitsPerSample;
    r.isFloat = m.isFloat;
    r.seconds = (double) m.channels.front().size() / m.sampleRate;
    r.measured = measure (m.channels, m.sampleRate, m.channelWeights);
    r.truePeakMethod = core::truePeakMethod (m.sampleRate);
    const auto& x = r.measured;

    if (m.channels.size() == 2)
    {
        core::TranslationAnalyzer analyzer;
        analyzer.prepare (m.sampleRate, 2);
        const float* ptrs[2] { m.channels[0].data(), m.channels[1].data() };
        analyzer.process (ptrs, (int) m.channels[0].size());
        r.translation = analyzer.reading();
        r.translationIssues = core::translationIssues (r.translation);
    }

    std::map<std::string, Decoded> decoded;  // one encode per codec and bitrate, shared by targets

    for (const auto* t : targets)
    {
        TargetReport tr;
        tr.id = t->id;
        tr.name = t->name;
        tr.notes = t->notes;

        if (t->maxIntegratedLufs)
            tr.checks.push_back (limitCheck ("integrated", "Integrated loudness", x.integratedLufs, *t->maxIntegratedLufs, "LUFS"));

        const bool loud = t->loudTruePeakDbtp && x.integratedLufs > t->loudAboveLufs;
        auto tp = limitCheck ("true_peak", "True peak", x.truePeakDbtp, loud ? *t->loudTruePeakDbtp : t->maxTruePeakDbtp, "dBTP");
        if (loud)
            tp.detail = (tp.detail.empty() ? "" : tp.detail + "; ") + "lower ceiling because the master is louder than " + db (t->loudAboveLufs, "LUFS");
        tr.checks.push_back (tp);

        if (! t->sampleRates.empty())
        {
            Check c;
            c.id = "sample_rate";
            c.label = "Sample rate";
            c.measured = std::to_string (r.sampleRate) + " Hz";
            std::string list;
            for (int rate : t->sampleRates)
                list += (list.empty() ? "" : " or ") + std::to_string (rate) + " Hz";
            c.limit = list;
            c.verdict = std::find (t->sampleRates.begin(), t->sampleRates.end(), r.sampleRate) != t->sampleRates.end() ? Verdict::pass : Verdict::fail;
            c.source = *t->formatSource;
            tr.checks.push_back (c);
        }

        if (t->bitsPerSample > 0)
        {
            Check c;
            c.id = "word_length";
            c.label = "Word length";
            c.measured = m.isFloat ? "32-bit float" : std::to_string (m.bitsPerSample) + "-bit PCM";
            c.limit = std::to_string (t->bitsPerSample) + "-bit PCM";
            const bool ok = ! m.isFloat && m.bitsPerSample == t->bitsPerSample;
            c.verdict = ok ? Verdict::pass : (t->bitsAdvisory ? Verdict::advisory : Verdict::fail);
            c.source = *t->formatSource;
            if (m.isFloat)
                c.detail = "render the delivery file as " + std::to_string (t->bitsPerSample) + "-bit PCM, with dither";
            tr.checks.push_back (c);
        }

        if (t->minChannels)
        {
            Check c;
            c.id = "channels";
            c.label = "Channels";
            c.measured = std::to_string (r.channels);
            c.limit = ">= " + std::to_string (*t->minChannels);
            c.verdict = r.channels >= *t->minChannels ? Verdict::pass : Verdict::fail;
            c.source = { Basis::cirrus, "An immersive deliverable has more than two channels", "" };
            if (c.verdict == Verdict::fail)
                c.detail = "this is not an immersive render";
            tr.checks.push_back (c);
        }

        for (const auto& cc : t->codecs)
        {
            const auto key = codecKey (cc);
            if (options.runCodecs && ! decoded.count (key))
                decoded[key] = decode (m, cc);
            Check c;
            c.id = std::string ("codec_") + (cc.kind == codec::Kind::aac ? "aac" : cc.kind == codec::Kind::opus ? "opus" : "vorbis") + "_"
                   + std::to_string (cc.bitrateKbps);
            c.label = key + " kbps encode";
            c.limit = "<= 0.00 dBTP (no clipping)";
            c.source = cc.source;
            if (! options.runCodecs)
            {
                c.verdict = Verdict::skipped;
                c.measured = "not run";
                c.detail = "codec checks were turned off";
            }
            else if (const auto& d = decoded[key]; ! d.ok)
            {
                c.verdict = Verdict::skipped;
                c.measured = "not run";
                c.detail = d.why;
            }
            else
            {
                c.measured = db (d.truePeak, "dBTP");
                c.verdict = d.truePeak > 0.0 ? Verdict::fail : Verdict::pass;
                c.detail = "decoded with " + d.encoder + "; " + signedDb (d.truePeak - x.truePeakDbtp) + " from the master";
                if (d.bitrateUsed != cc.bitrateKbps)
                    c.detail += "; this encoder ran at " + std::to_string (d.bitrateUsed) + " kbps";
            }
            tr.checks.push_back (c);
        }

        if (t->normalization && std::isfinite (x.integratedLufs))
        {
            const auto& n = t->normalization->playback;
            const double gain = core::normalizationGainDb (x.integratedLufs, x.truePeakDbtp, n);
            const double unlimited = n.referenceLufs - x.integratedLufs;
            Check c;
            c.id = "playback_level";
            c.label = "Playback level";
            c.verdict = Verdict::info;
            c.source = t->normalization->source;
            c.limit = "reference " + db (n.referenceLufs, "LUFS");
            if (unlimited > 0.0 && ! n.raisesQuietTracks)
                c.detail = "not raised: the platform is not documented to turn quiet tracks up";
            else if (unlimited > 0.0 && gain < unlimited)
                c.detail = "raised only as far as " + db (-n.headroomDb, "dBTP") + " allows";
            c.measured = db (x.integratedLufs + gain, "LUFS") + " (" + signedDb (gain) + ")";
            tr.checks.push_back (c);
        }

        r.targets.push_back (std::move (tr));
    }
    return r;
}

std::string toJson (const Report& r)
{
    std::ostringstream o;
    o << "{\n";
    o << "  \"master\": " << jsonString (r.master) << ",\n";
    o << "  \"cirrus_version\": " << jsonString (r.cirrusVersion) << ",\n";
    o << "  \"cirrus_channel\": " << jsonString (r.cirrusChannel) << ",\n";
    o << "  \"sample_rate\": " << r.sampleRate << ",\n";
    o << "  \"channels\": " << r.channels << ",\n";
    o << "  \"bits_per_sample\": " << r.bitsPerSample << ",\n";
    o << "  \"float\": " << (r.isFloat ? "true" : "false") << ",\n";
    o << "  \"seconds\": " << jsonNumber (r.seconds) << ",\n";
    o << "  \"measured\": {\"integrated_lufs\": " << jsonNumber (r.measured.integratedLufs)
      << ", \"true_peak_dbtp\": " << jsonNumber (r.measured.truePeakDbtp)
      << ", \"sample_peak_dbfs\": " << jsonNumber (r.measured.samplePeakDbfs)
      << ", \"loudness_range_lu\": " << jsonNumber (r.measured.loudnessRangeLu) << "},\n";
    const auto& tp = r.truePeakMethod;
    o << "  \"true_peak_method\": {\"standard\": \"ITU-R BS.1770-5 Annex 2\", \"oversampling\": " << tp.oversampling
      << ", \"filter\": \"kaiser-windowed sinc\", \"kaiser_beta\": " << jsonNumber (tp.kaiserBeta) << ", \"kernel_length\": " << tp.kernelLength
      << ", \"taps_per_phase\": " << tp.tapsPerPhase << ", \"band_hz\": " << jsonNumber (tp.bandHz)
      << ", \"max_under_read_db\": " << jsonNumber (tp.maxUnderReadDb) << ", \"max_over_read_db\": " << jsonNumber (tp.maxOverReadDb)
      << ", \"description\": " << jsonString (core::describe (tp)) << "},\n";
    o << "  \"passed\": " << (r.passed() ? "true" : "false") << ",\n";
    const auto& tr = r.translation;
    o << "  \"translation\": {\"stereo\": " << (tr.stereo ? "true" : "false") << ", \"mono_loss_lu\": " << jsonNumber (tr.monoLossLu)
      << ", \"worst_short_term_loss_lu\": " << jsonNumber (tr.worstShortTermLossLu) << ", \"low_correlation\": " << jsonNumber (tr.lowCorrelation)
      << ", \"low_level_dbfs\": " << jsonNumber (tr.lowLevelDbfs) << ", \"side_to_mid_db\": " << jsonNumber (tr.sideToMidDb)
      << ", \"correlation\": " << jsonNumber (tr.correlation) << ", \"issues\": [";
    for (std::size_t i = 0; i < r.translationIssues.size(); ++i)
    {
        const auto& is = r.translationIssues[i];
        o << (i ? ", " : "") << "{\"id\": " << jsonString (is.id) << ", \"severity\": "
          << jsonString (core::severityName (is.severity)) << ", \"title\": " << jsonString (is.title)
          << ", \"measured\": " << jsonString (is.measured) << ", \"threshold\": " << jsonString (is.threshold)
          << ", \"remedies\": [";
        for (std::size_t k = 0; k < is.remedies.size(); ++k)
            o << (k ? ", " : "") << "{\"module\": " << jsonString (is.remedies[k].module) << ", \"control\": " << jsonString (is.remedies[k].control)
              << ", \"label\": " << jsonString (is.remedies[k].label) << ", \"available\": " << (is.remedies[k].available ? "true" : "false") << "}";
        o << "]}";
    }
    o << "]},\n";
    o << "  \"targets\": [";
    for (std::size_t i = 0; i < r.targets.size(); ++i)
    {
        const auto& t = r.targets[i];
        o << (i ? "," : "") << "\n    {\n";
        o << "      \"id\": " << jsonString (t.id) << ",\n";
        o << "      \"name\": " << jsonString (t.name) << ",\n";
        o << "      \"passed\": " << (t.passed() ? "true" : "false") << ",\n";
        o << "      \"checks\": [";
        for (std::size_t k = 0; k < t.checks.size(); ++k)
        {
            const auto& c = t.checks[k];
            o << (k ? "," : "") << "\n        {\"id\": " << jsonString (c.id) << ", \"label\": " << jsonString (c.label)
              << ", \"measured\": " << jsonString (c.measured) << ", \"limit\": " << jsonString (c.limit)
              << ", \"verdict\": " << jsonString (verdictName (c.verdict)) << ", \"detail\": " << jsonString (c.detail)
              << ", \"basis\": " << jsonString (basisName (c.source.basis)) << ", \"source\": " << jsonString (c.source.citation)
              << ", \"url\": " << jsonString (c.source.url) << "}";
        }
        o << "\n      ],\n      \"notes\": [";
        for (std::size_t k = 0; k < t.notes.size(); ++k)
            o << (k ? ", " : "") << jsonString (t.notes[k]);
        o << "]\n    }";
    }
    o << "\n  ]\n}\n";
    return o.str();
}

std::string toMarkdown (const Report& r)
{
    std::ostringstream o;
    o << "# Delivery report: " << markdownCell (r.master) << "\n\n";
    o << format (r) << ". Cirrus " << r.cirrusVersion << ".\n\n";
    o << "| Integrated | True peak | Sample peak | Loudness range |\n|---|---|---|---|\n";
    o << "| " << db (r.measured.integratedLufs, "LUFS") << " | " << db (r.measured.truePeakDbtp, "dBTP") << " | "
      << db (r.measured.samplePeakDbfs, "dBFS") << " | " << db (r.measured.loudnessRangeLu, "LU") << " |\n\n";
    o << "_" << core::describe (r.truePeakMethod) << "_\n\n";
    o << "| Target | Result |\n|---|---|\n";
    for (const auto& t : r.targets)
        o << "| " << t.name << " | " << (t.passed() ? "**Pass**" : "**Fail**") << " |\n";

    std::vector<Source> sources;
    auto ref = [&] (const Source& s)
    {
        for (std::size_t i = 0; i < sources.size(); ++i)
            if (sources[i].citation == s.citation)
                return i + 1;
        sources.push_back (s);
        return sources.size();
    };

    for (const auto& t : r.targets)
    {
        o << "\n## " << t.name << ": " << (t.passed() ? "pass" : "fail") << "\n\n";
        o << "| Check | Measured | Limit | Result | Basis |\n|---|---|---|---|---|\n";
        for (const auto& c : t.checks)
        {
            o << "| " << c.label << " | " << markdownCell (c.measured) << " | " << markdownCell (c.limit) << " | " << mark (c.verdict);
            if (! c.detail.empty())
                o << ": " << markdownCell (c.detail);
            o << " | " << basisName (c.source.basis) << " [" << ref (c.source) << "] |\n";
        }
        for (const auto& n : t.notes)
            o << "\n- " << n;
        if (! t.notes.empty())
            o << "\n";
    }

    if (r.translation.stereo)
    {
        const auto& t = r.translation;
        char line[200];
        std::snprintf (line, sizeof (line), "Mono fold-down loses %.1f LU (worst 3 s: %.1f LU). Correlation %.2f, below 120 Hz %.2f. Side %.1f dB relative to mid.",
                       t.monoLossLu, t.worstShortTermLossLu, t.correlation, t.lowCorrelation, t.sideToMidDb);
        o << "\n## Translation\n\n" << line << " Thresholds: docs/translation-checks.md (Cirrus criteria).\n\n";
        if (r.translationIssues.empty())
            o << "No translation issues.\n";
        else
        {
            o << "| Issue | Measured | Threshold | Fix |\n|---|---|---|---|\n";
            for (const auto& i : r.translationIssues)
            {
                std::string fixes;
                for (const auto& rem : i.remedies)
                    fixes += (fixes.empty() ? "" : "; ") + rem.label + (rem.available ? "" : " (coming in M2)");
                o << "| " << (i.severity == core::Severity::problem ? "**Problem**: " : "Warning: ") << i.title << " | "
                  << markdownCell (i.measured) << " | " << markdownCell (i.threshold) << " | " << markdownCell (fixes) << " |\n";
            }
        }
    }

    o << "\n## Sources\n\n";
    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        o << i + 1 << ". " << basisName (sources[i].basis) << ": " << sources[i].citation;
        if (! sources[i].url.empty())
            o << ". <" << sources[i].url << ">";
        o << "\n";
    }
    return o.str();
}

std::string toText (const Report& r)
{
    std::ostringstream o;
    o << r.master << ": " << format (r) << "\n";
    o << "  Integrated " << db (r.measured.integratedLufs, "LUFS") << ", true peak " << db (r.measured.truePeakDbtp, "dBTP")
      << ", loudness range " << db (r.measured.loudnessRangeLu, "LU") << "\n";
    {
        char line[200];
        const auto& tp = r.truePeakMethod;
        std::snprintf (line, sizeof (line), "  True peak: %dx oversampled (BS.1770-5); can read up to %.2f dB low up to %.1f kHz (docs/true-peak.md)\n",
                       tp.oversampling, tp.maxUnderReadDb, tp.bandHz / 1000.0);
        o << line;
    }
    for (const auto& t : r.targets)
    {
        o << "\n" << t.name << ": " << (t.passed() ? "PASS" : "FAIL") << "\n";
        for (const auto& c : t.checks)
        {
            char line[200];
            std::snprintf (line, sizeof (line), "  %-4s %-22s %-28s %s", mark (c.verdict), c.label.c_str(), c.measured.c_str(), c.limit.c_str());
            o << line;
            if (! c.detail.empty())
                o << "  (" << c.detail << ")";
            o << "  [" << basisName (c.source.basis) << "]\n";
        }
        for (const auto& n : t.notes)
            o << "  - " << n << "\n";
    }
    if (r.translation.stereo)
    {
        const auto& t = r.translation;
        char line[200];
        std::snprintf (line, sizeof (line), "  mono fold-down -%.1f LU (worst 3 s -%.1f), correlation %.2f (below 120 Hz %.2f), side/mid %.1f dB",
                       t.monoLossLu, t.worstShortTermLossLu, t.correlation, t.lowCorrelation, t.sideToMidDb);
        o << "\nTranslation: " << (r.translationIssues.empty() ? "no issues" : std::to_string (r.translationIssues.size()) + " issue(s)") << "\n" << line << "\n";
        for (const auto& i : r.translationIssues)
        {
            o << "  " << (i.severity == core::Severity::problem ? "PROBLEM " : "WARNING ") << i.title << ": " << i.measured << " (threshold " << i.threshold << ")\n";
            for (const auto& rem : i.remedies)
                o << "    fix: " << rem.label << (rem.available ? "" : " (coming in M2)") << "\n";
        }
    }
    return o.str();
}
} // namespace cirrus::delivery
