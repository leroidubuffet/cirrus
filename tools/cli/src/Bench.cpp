#include "Bench.h"

#include <cirrus/core/Chain.h>
#include <cirrus/core/Equalizer.h>
#include <cirrus/core/MultibandCompressor.h>
#include <cirrus/core/TruePeakLimiter.h>
#include <cirrus/core/Version.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace cirrus::cli
{
namespace
{
    using Clock = std::chrono::steady_clock;

    /** Music-like stress: noise with a moving envelope that peaks 6 dB over full scale, so the
        limiter works on most of it, and a 55 Hz bass. Deterministic. */
    std::vector<std::vector<float>> programme (double rate, double seconds)
    {
        const auto n = (std::size_t) (rate * seconds);
        std::vector<std::vector<float>> x (2, std::vector<float> (n));
        std::mt19937 rng (30);
        std::normal_distribution<float> noise (0.0f, 1.0f);
        for (std::size_t i = 0; i < n; ++i)
        {
            const double t = (double) i / rate;
            const double env = 0.5 + 0.5 * std::sin (2.0 * 3.14159265358979 * 0.7 * t);
            const double bass = 0.5 * std::sin (2.0 * 3.14159265358979 * 55.0 * t);
            for (int c = 0; c < 2; ++c)
                x[(std::size_t) c][i] = (float) ((0.6 * env + 0.1) * noise (rng) * 0.8 + bass);
        }
        return x;
    }

    enum class Config
    {
        limiter,  ///< the delivery limiter module alone, with its default settings
        chain,    ///< the default chain: the limiter, input and output meters, translation, float output
        full      ///< every module on: clipper, limiter, 24-bit dither with noise shaping, delta and platform monitoring
    };

    constexpr Config configs[] { Config::limiter, Config::chain, Config::full };

    const char* name (Config c)
    {
        return c == Config::limiter ? "delivery limiter" : c == Config::chain ? "default chain" : "full chain";
    }

    const char* key (Config c) { return c == Config::limiter ? "limiter" : c == Config::chain ? "chain" : "full"; }

    /** The limiter on its own, or a whole chain. */
    struct Subject
    {
        std::optional<core::TruePeakLimiter> limiter;
        std::optional<core::Chain> chain;

        void process (float* const* p, int n) noexcept
        {
            if (limiter)
                limiter->process (p, 2, n);
            else
                chain->process (p, 2, n);
        }
    };

    void makeSubject (Subject& subject, Config c, double rate, int block)
    {
        if (c == Config::limiter)
        {
            subject.limiter.emplace();
            subject.limiter->prepare (rate, block, 2);
            return;
        }
        auto& chain = subject.chain.emplace();
        core::ChainSettings s;
        if (c == Config::full)
        {
            s.clipperOn = true;
            s.clipper.driveDb = 3.0;
            s.dither = { core::OutputFormat::pcm24, true };
        }
        chain.setSettings (s);
        chain.prepare ({ rate, block, 2 });
        if (c == Config::full)
        {
            core::MonitorSettings m;
            m.listen = core::MonitorSettings::Listen::delta;
            m.level = core::MonitorSettings::Level::platform;
            chain.setMonitor (m);
        }
    }

    struct Share
    {
        Config config;
        double rate;
        double percent;
    };

    /** Share of one core: processing time over audio time, best of three runs. */
    Share cpuShare (Config c, double rate, double seconds)
    {
        constexpr int block = 512;
        const auto source = programme (rate, seconds);
        double best = 1e30;
        for (int run = 0; run < 3; ++run)
        {
            auto x = source;
            Subject subject;
            makeSubject (subject, c, rate, block);
            const auto start = Clock::now();
            for (std::size_t at = 0; at + block <= x[0].size(); at += block)
            {
                float* p[2] { x[0].data() + at, x[1].data() + at };
                subject.process (p, block);
            }
            best = std::min (best, std::chrono::duration<double> (Clock::now() - start).count());
        }
        return { c, rate, 100.0 * best / seconds };
    }

    struct Callbacks
    {
        double meanMs = 0.0, p999Ms = 0.0, worstMs = 0.0;
        double rawWorstMs = 0.0;  ///< slowest single timing, interruptions included
        std::size_t count = 0;
    };

    /** Every callback timed at 64 samples, 48 kHz, after a second of warm-up. The same audio
        runs `passes` times through a fresh chain, so callback k does the same work each time;
        its cost is its fastest pass. That drops what the operating system adds (preemption,
        interrupts) and keeps what the code does, data-dependent slow callbacks included. */
    Callbacks callbacks (double seconds, int passes)
    {
        constexpr int block = 64;
        constexpr double rate = 48000.0;
        const auto source = programme (rate, seconds + 1.0);
        const auto warm = (std::size_t) rate;
        std::vector<double> ms;
        double rawWorst = 0.0;
        for (int pass = 0; pass < passes; ++pass)
        {
            auto x = source;
            Subject chain;
            makeSubject (chain, Config::full, rate, block);
            std::size_t k = 0;
            for (std::size_t at = 0; at + block <= x[0].size(); at += block)
            {
                float* p[2] { x[0].data() + at, x[1].data() + at };
                const auto start = Clock::now();
                chain.process (p, block);
                const double t = std::chrono::duration<double, std::milli> (Clock::now() - start).count();
                if (at < warm)
                    continue;
                rawWorst = std::max (rawWorst, t);
                if (pass == 0)
                    ms.push_back (t);
                else
                    ms[k] = std::min (ms[k], t);
                ++k;
            }
        }
        Callbacks r;
        r.rawWorstMs = rawWorst;
        r.count = ms.size();
        double sum = 0.0;
        for (double v : ms)
            sum += v;
        r.meanMs = sum / (double) ms.size();
        std::sort (ms.begin(), ms.end());
        r.p999Ms = ms[(std::size_t) (0.999 * (double) (ms.size() - 1))];
        r.worstMs = ms.back();
        return r;
    }

    // ---- Linear-phase engines (issue #92) ----------------------------------------------

    enum class Engine
    {
        eq,        ///< the EQ in linear phase: eight bands that use all four stereo entries
        multiband  ///< the multiband compressor on four linear-phase bands
    };

    constexpr Engine engines[] { Engine::eq, Engine::multiband };

    const char* name (Engine e) { return e == Engine::eq ? "linear-phase EQ" : "linear-phase multiband"; }
    const char* key (Engine e) { return e == Engine::eq ? "eq_linear" : "multiband_linear"; }

    /** An engine in real-time mode (designs on the worker pool) whose settings move in every
        callback, so a design is always under way and every block crossfades. */
    struct LinearSubject
    {
        Engine engine;
        double rate;
        core::Equalizer eq;
        core::MultibandCompressor multiband;
        core::EqSettings eqSettings;
        core::MultibandSettings multibandSettings;

        LinearSubject (Engine e, double r) : engine (e), rate (r)
        {
            using core::EqKind, core::EqPlacement;
            if (engine == Engine::eq)
            {
                eqSettings.bands = { core::EqBand { true, EqKind::highPass, 30.0, 0.0, 0.7071, EqPlacement::stereo },
                                     core::EqBand { true, EqKind::lowShelf, 120.0, 2.0, 0.7, EqPlacement::mid },
                                     core::EqBand { true, EqKind::bell, 400.0, -3.0, 1.2, EqPlacement::stereo },
                                     core::EqBand { true, EqKind::bell, 3000.0, 2.5, 0.9, EqPlacement::side },
                                     core::EqBand { true, EqKind::highShelf, 10000.0, 3.0, 0.7, EqPlacement::stereo },
                                     core::EqBand { true, EqKind::bell, 16000.0, -4.0, 2.0, EqPlacement::left },
                                     core::EqBand { true, EqKind::lowPass, 19000.0, 0.0, 0.7071, EqPlacement::right },
                                     core::EqBand { true, EqKind::bell, 1000.0, 2.0, 1.0, EqPlacement::stereo } };
                eq.prepare (rate, 2, core::EqPhase::linear, core::DesignMode::background);
                eq.setSettings (eqSettings);
                eq.reset();
            }
            else
            {
                multibandSettings.numBands = 4;
                multibandSettings.crossoverHz = { 120.0, 1000.0, 6000.0 };
                for (auto& b : multibandSettings.bands)
                    b.thresholdDb = -24.0;
                multiband.prepare (rate, 2, core::CrossoverPhase::linear, core::DesignMode::background);
                multiband.setSettings (multibandSettings);
                multiband.reset();
            }
        }

        void process (float* const* p, int n, double t) noexcept
        {
            const double swing = std::sin (2.0 * 3.14159265358979 * 0.5 * t);
            if (engine == Engine::eq)
            {
                eqSettings.bands[7].gainDb = 2.0 + 4.0 * swing;
                eqSettings.bands[3].freqHz = 3000.0 * std::pow (2.0, swing);
                eq.setSettings (eqSettings);
                eq.process (p, 2, n);
            }
            else
            {
                const double scale = std::pow (2.0, 0.5 * swing);
                multibandSettings.crossoverHz = { 120.0 * scale, 1000.0 * scale, 6000.0 * scale };
                multiband.setSettings (multibandSettings);
                multiband.process (p, 2, n);
            }
        }

        /** Real time gives a worker a whole block (10.7 ms) to design; the bench runs far
            faster, so it waits, untimed, and each design lands at the next block. */
        void waitForDesign() const noexcept
        {
            if (engine == Engine::eq)
                eq.waitForDesign();
            else
                multiband.waitForDesign();
        }
    };

    struct EngineCallbacks
    {
        Engine engine;
        double rate;
        Callbacks timing;
    };

    /** As callbacks(), for one linear-phase engine at one rate. */
    EngineCallbacks engineCallbacks (Engine engine, double rate, double seconds, int passes)
    {
        constexpr int block = 64;
        const auto source = programme (rate, seconds + 1.0);
        const auto warm = (std::size_t) rate;
        std::vector<double> ms;
        double rawWorst = 0.0;
        for (int pass = 0; pass < passes; ++pass)
        {
            auto x = source;
            auto subject = std::make_unique<LinearSubject> (engine, rate);
            std::size_t k = 0;
            for (std::size_t at = 0; at + block <= x[0].size(); at += block)
            {
                float* p[2] { x[0].data() + at, x[1].data() + at };
                const auto start = Clock::now();
                subject->process (p, block, (double) at / rate);
                const double t = std::chrono::duration<double, std::milli> (Clock::now() - start).count();
                subject->waitForDesign();
                if (at < warm)
                    continue;
                rawWorst = std::max (rawWorst, t);
                if (pass == 0)
                    ms.push_back (t);
                else
                    ms[k] = std::min (ms[k], t);
                ++k;
            }
        }
        Callbacks r;
        r.rawWorstMs = rawWorst;
        r.count = ms.size();
        double sum = 0.0;
        for (double v : ms)
            sum += v;
        r.meanMs = sum / (double) ms.size();
        std::sort (ms.begin(), ms.end());
        r.p999Ms = ms[(std::size_t) (0.999 * (double) (ms.size() - 1))];
        r.worstMs = ms.back();
        return { engine, rate, r };
    }

    void writeFile (const std::string& path, const std::string& text, bool append)
    {
        std::ofstream f (path, append ? std::ios::app : std::ios::trunc);
        if (! f)
            throw std::runtime_error ("cannot write " + path);
        f << text;
    }
} // namespace

int bench (const Args& args)
{
    const double seconds = args.number ("seconds", 20.0);
    const double margin = args.number ("margin", 1.0);
    const bool check = args.flag ("check");
    if (seconds < 2.0 || margin < 1.0)
        throw std::invalid_argument ("usage: bench [--seconds S >= 2] [--check] [--margin X >= 1] [--json-out f] [--markdown-out f]");

    std::vector<Share> shares;
    for (Config c : configs)
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
            shares.push_back (cpuShare (c, rate, seconds));
    const auto cb = callbacks (seconds, 5);
    // Three seconds each: every block waits for a design, so longer runs mostly wait.
    std::vector<EngineCallbacks> linear;
    for (Engine e : engines)
        for (double rate : { 44100.0, 48000.0 })
            linear.push_back (engineCallbacks (e, rate, std::min (seconds, 3.0), 5));

    // The gate: the limiter and the default chain within their shares at 44.1 and 48 kHz,
    // and the worst callback.
    bool cpuOk = true;
    for (const auto& s : shares)
    {
        const double limit = s.config == Config::limiter ? budget::limiterCpuPercent
                           : s.config == Config::chain   ? budget::chainCpuPercent
                                                         : 0.0;
        if (limit > 0.0 && s.rate <= 48000.0 && s.percent > limit * margin)
            cpuOk = false;
    }
    const bool callbackOk = cb.worstMs <= budget::worstCallbackMs * margin;
    bool linearOk = true;
    for (const auto& l : linear)
        linearOk = linearOk && l.timing.worstMs <= budget::worstCallbackMs * margin;
    const bool passed = cpuOk && callbackOk && linearOk;

    std::ostringstream md;
    char line[512];
    md << "### Performance gate (M1, #30)\n\n" << "Cirrus " << core::versionLabel() << ". Budgets: docs/performance.md";
    if (margin > 1.0)
        md << ", multiplied by " << margin << " for a shared machine";
    md << ".\n\n| Chain | 44.1 kHz | 48 kHz | 96 kHz | 192 kHz |\n|---|---|---|---|---|\n";
    for (Config c : configs)
    {
        md << "| " << name (c) << " |";
        for (const auto& s : shares)
            if (s.config == c)
            {
                std::snprintf (line, sizeof (line), " %.2f%% |", s.percent);
                md << line;
            }
        md << "\n";
    }
    std::snprintf (line, sizeof (line),
                   "\nShare of one core at 512-sample blocks, best of three %.0f s runs. Budgets at 44.1 and 48 kHz: "
                   "the delivery limiter under %.2g%%, the default chain under %.2g%%: **%s**.\n",
                   seconds, budget::limiterCpuPercent * margin, budget::chainCpuPercent * margin, cpuOk ? "met" : "MISSED");
    md << line;
    std::snprintf (line, sizeof (line),
                   "\nCallbacks at 64 samples, 48 kHz, full chain (%zu, each its fastest of 5 passes): mean %.4f ms, 99.9th percentile %.4f ms, "
                   "worst %.4f ms. Deadline %.3f ms; budget for the worst %.3f ms: **%s**. "
                   "Slowest single timing, interruptions included: %.4f ms.\n",
                   cb.count, cb.meanMs, cb.p999Ms, cb.worstMs, budget::deadlineMs, budget::worstCallbackMs * margin, callbackOk ? "met" : "MISSED",
                   cb.rawWorstMs);
    md << line;
    md << "\nLinear-phase engines (#92), designing on the worker pool while their settings move in every callback, "
          "64-sample callbacks over 3 s, each its fastest of 5 passes:\n\n| Engine | Rate | Mean | 99.9th percentile | Worst | Slowest single |\n|---|---|---|---|---|---|\n";
    for (const auto& l : linear)
    {
        std::snprintf (line, sizeof (line), "| %s | %.1f kHz | %.4f ms | %.4f ms | %.4f ms | %.4f ms |\n", name (l.engine), l.rate / 1000.0,
                       l.timing.meanMs, l.timing.p999Ms, l.timing.worstMs, l.timing.rawWorstMs);
        md << line;
    }
    std::snprintf (line, sizeof (line), "\nBudget for the worst callback of each engine %.3f ms: **%s**.\n", budget::worstCallbackMs * margin,
                   linearOk ? "met" : "MISSED");
    md << line;

    std::ostringstream js;
    js << "{\n  \"version\": \"" << core::versionLabel() << "\",\n  \"margin\": " << margin << ",\n  \"passed\": " << (passed ? "true" : "false")
       << ",\n  \"cpu_percent\": [";
    for (std::size_t i = 0; i < shares.size(); ++i)
        js << (i ? ", " : "") << "{\"chain\": \"" << key (shares[i].config) << "\", \"rate\": " << shares[i].rate
           << ", \"percent\": " << shares[i].percent << "}";
    js << "],\n  \"callback_ms\": {\"count\": " << cb.count << ", \"mean\": " << cb.meanMs << ", \"p999\": " << cb.p999Ms << ", \"worst\": " << cb.worstMs
       << ", \"raw_worst\": " << cb.rawWorstMs << "},\n  \"linear_callback_ms\": [";
    for (std::size_t i = 0; i < linear.size(); ++i)
    {
        const auto& l = linear[i];
        js << (i ? ", " : "") << "{\"engine\": \"" << key (l.engine) << "\", \"rate\": " << l.rate << ", \"mean\": " << l.timing.meanMs
           << ", \"p999\": " << l.timing.p999Ms << ", \"worst\": " << l.timing.worstMs << ", \"raw_worst\": " << l.timing.rawWorstMs << "}";
    }
    js << "]\n}\n";

    if (args.flag ("markdown-out"))
        writeFile (args.get ("markdown-out", ""), md.str() + "\n", true);
    if (args.flag ("json-out"))
        writeFile (args.get ("json-out", ""), js.str(), false);
    std::fputs (md.str().c_str(), stdout);
    return ! check || passed ? exitOk : exitMismatch;
}
} // namespace cirrus::cli
