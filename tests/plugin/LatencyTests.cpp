// Host-independent groundwork for the M1 latency gate (issue #29) and render parity (#53):
// the processor itself proves that the latency it reports is the delay it applies, that the
// delay never moves, and that offline and realtime renders, in any block sizes, are identical.
// docs/host-qa.md covers what only a host can show.

#include "Parameters.h"
#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <vector>

using namespace cirrus;

namespace
{
using Planar = std::vector<std::vector<float>>;

constexpr double rates[] { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };

void set (CirrusProcessor& p, const char* id, float plainValue)
{
    auto* param = p.parameters().getParameter (id);
    REQUIRE (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

struct Session
{
    double rate = 48000.0;
    int maxBlock = 512;
    bool nonRealtime = false;
    std::function<void (CirrusProcessor&)> setup;
};

/** Block sizes a host might send: fixed, or varying from 1 sample up to the prepared size. */
using Blocks = std::function<int (int index)>;

Blocks fixedBlocks (int n)
{
    return [n] (int) { return n; };
}

Blocks varyingBlocks (int maxBlock, unsigned seed)
{
    auto rng = std::make_shared<std::mt19937> (seed);
    return [rng, maxBlock] (int index)
    {
        if (index % 7 == 3)
            return 1;  // single samples, as some hosts send around loop points and automation
        return std::uniform_int_distribution<int> (1, maxBlock) (*rng);
    };
}

/** Runs the input through a fresh processor and returns the output. `between` runs before each
    block with the sample position, for settings changes mid-stream. */
Planar render (const Session& s, const Planar& in, const Blocks& blocks, int* latency = nullptr,
               const std::function<void (CirrusProcessor&, int)>& between = {}, bool bypassed = false)
{
    CirrusProcessor p;
    p.setNonRealtime (s.nonRealtime);
    p.setPlayConfigDetails (2, 2, s.rate, s.maxBlock);
    if (s.setup)
        s.setup (p);
    p.prepareToPlay (s.rate, s.maxBlock);
    REQUIRE (p.chainReady());
    if (latency != nullptr)
        *latency = p.getLatencySamples();

    const int total = (int) in[0].size();
    Planar out (2, std::vector<float> ((std::size_t) total));
    juce::AudioBuffer<float> buffer (2, s.maxBlock);
    juce::MidiBuffer midi;
    int at = 0;
    for (int index = 0; at < total; ++index)
    {
        const int n = std::min (blocks (index), total - at);
        if (between)
            between (p, at);
        buffer.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            std::copy_n (in[(std::size_t) c].data() + at, n, buffer.getWritePointer (c));
        if (bypassed)
            p.processBlockBypassed (buffer, midi);
        else
            p.processBlock (buffer, midi);
        for (int c = 0; c < 2; ++c)
            std::copy_n (buffer.getReadPointer (c), n, out[(std::size_t) c].data() + at);
        at += n;
    }
    return out;
}

/** Pulses of the given amplitude at each position: L positive, R negative. Band-limited to
    16 kHz (a Hann-windowed sinc), so no module's anti-aliasing can lower the peak: a bare
    one-sample impulse is mostly ultrasonic at high rates, and the clipper's filters remove that. */
Planar impulses (double rate, int total, const std::vector<int>& at, float amplitude)
{
    constexpr int half = 64;
    const double fc = 16000.0 / rate;  // cycles per sample
    Planar x (2, std::vector<float> ((std::size_t) total, 0.0f));
    for (int centre : at)
        for (int k = -half; k <= half; ++k)
        {
            const double t = 2.0 * fc * k;
            const double sinc = k == 0 ? 1.0 : std::sin (3.141592653589793 * t) / (3.141592653589793 * t);
            const double hann = 0.5 + 0.5 * std::cos (3.141592653589793 * k / half);
            const auto v = (float) (amplitude * sinc * hann);
            x[0][(std::size_t) (centre + k)] += v;
            x[1][(std::size_t) (centre + k)] -= v;
        }
    return x;
}

/** Largest |sample| in [from, to), skipping `guard` samples either side of `except`. */
float largestElsewhere (const std::vector<float>& x, int from, int to, int except, int guard)
{
    float m = 0.0f;
    for (int i = from; i < to; ++i)
        if (std::abs (i - except) > guard)
            m = std::max (m, std::abs (x[(std::size_t) i]));
    return m;
}

/** Music-like stereo test audio, hot enough that the limiter works hard. */
Planar programme (double rate, double seconds, unsigned seed)
{
    const auto n = (std::size_t) (rate * seconds);
    Planar x (2, std::vector<float> (n));
    std::mt19937 rng (seed);
    std::normal_distribution<float> noise (0.0f, 0.4f);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / rate;
        const float bass = (float) (0.6 * std::sin (2.0 * 3.141592653589793 * 55.0 * t));
        const float env = (float) (0.6 + 0.4 * std::sin (2.0 * 3.141592653589793 * 1.3 * t));
        x[0][i] = env * noise (rng) + bass;
        x[1][i] = env * noise (rng) + bass * 0.8f;
    }
    return x;
}

/** Index of the largest |sample| in [from, to). */
int peakIndex (const std::vector<float>& x, int from, int to)
{
    int best = from;
    for (int i = from; i < to; ++i)
        if (std::abs (x[(std::size_t) i]) > std::abs (x[(std::size_t) best]))
            best = i;
    return best;
}

bool identical (const Planar& a, const Planar& b)
{
    return a == b;  // bit for bit: no tolerance
}

/** Every chain configuration a user can reach, as settings applied before prepare. */
struct Config
{
    std::string name;
    std::function<void (CirrusProcessor&)> setup;
};

std::vector<Config> configs()
{
    return {
        { "defaults", {} },
        { "limiter off", [] (CirrusProcessor& p) { set (p, params::limiterOn, 0.0f); } },
        { "clipper on", [] (CirrusProcessor& p) { set (p, params::clipperOn, 1.0f); } },
        { "clipper on, limiter off", [] (CirrusProcessor& p) { set (p, params::clipperOn, 1.0f); set (p, params::limiterOn, 0.0f); } },
        { "shortest lookahead", [] (CirrusProcessor& p) { set (p, params::lookahead, p.parameters().getParameter (params::lookahead)->convertFrom0to1 (0.0f)); } },
        { "longest lookahead", [] (CirrusProcessor& p) { set (p, params::lookahead, p.parameters().getParameter (params::lookahead)->convertFrom0to1 (1.0f)); } },
        { "16-bit output", [] (CirrusProcessor& p) { set (p, params::outputFormat, 2.0f); set (p, params::noiseShaping, 1.0f); } },
        { "24-bit output", [] (CirrusProcessor& p) { set (p, params::outputFormat, 1.0f); } },
    };
}
} // namespace

TEST_CASE ("The reported latency is the delay, in every configuration and at every rate", "[plugin][latency]")
{
    for (double rate : rates)
        for (const auto& config : configs())
        {
            INFO (rate << " Hz, " << config.name);
            const int total = (int) (rate * 0.5);
            const int first = 1000;
            const auto x = impulses (rate, total, { first }, 0.1f);  // -20 dBFS: no limiting, no clipping
            int latency = -1;
            const auto y = render ({ rate, 512, false, config.setup }, x, fixedBlocks (512), &latency);
            REQUIRE (latency > 0);
            REQUIRE (first + latency < total);
            CHECK (peakIndex (y[0], 0, total) == first + latency);
            CHECK (peakIndex (y[1], 0, total) == first + latency);
            CHECK (std::abs (y[0][(std::size_t) (first + latency)] - 0.1f) < 0.002f);
        }
}

TEST_CASE ("Latency does not depend on settings, block size or the monitor", "[plugin][latency]")
{
    for (double rate : rates)
    {
        INFO (rate << " Hz");
        int reference = -1;
        for (const auto& config : configs())
            for (int block : { 32, 64, 512, 2048 })
            {
                CirrusProcessor p;
                p.setPlayConfigDetails (2, 2, rate, block);
                if (config.setup)
                    config.setup (p);
                p.prepareToPlay (rate, block);
                if (reference < 0)
                    reference = p.getLatencySamples();
                INFO (config.name << ", block " << block);
                CHECK (p.getLatencySamples() == reference);
            }
    }
}

namespace
{
/** Pulses every `spacing` samples while something is switched on and off between, and at,
    them. Each must come out exactly `latency` later, whole: nothing dropped, nothing replayed. */
void checkPulsesSurvive (double rate, int spacing, const std::function<void (CirrusProcessor&, int)>& change, bool bypassToggles)
{
    std::vector<int> at;
    for (int k = 1; k <= 24; ++k)
        at.push_back (k * spacing + (k * 37) % (spacing / 3));  // pulses fall at every point of a switch
    const int total = 26 * spacing;
    const auto x = impulses (rate, total, at, 0.1f);

    // The processor renders block by block; bypass toggles at block starts, as hosts do.
    CirrusProcessor p;
    p.setPlayConfigDetails (2, 2, rate, 256);
    p.prepareToPlay (rate, 256);
    const int latency = p.getLatencySamples();
    Planar y (2, std::vector<float> ((std::size_t) total));
    juce::AudioBuffer<float> buffer (2, 256);
    juce::MidiBuffer midi;
    auto blocks = varyingBlocks (256, 29);
    for (int index = 0, pos = 0; pos < total; ++index)
    {
        const int n = std::min (blocks (index), total - pos);
        change (p, pos);
        buffer.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c)
            std::copy_n (x[(std::size_t) c].data() + pos, n, buffer.getWritePointer (c));
        const bool bypassed = bypassToggles && (pos / (spacing / 2)) % 3 == 1;
        if (bypassed)
            p.processBlockBypassed (buffer, midi);
        else
            p.processBlock (buffer, midi);
        for (int c = 0; c < 2; ++c)
            std::copy_n (buffer.getReadPointer (c), n, y[(std::size_t) c].data() + pos);
        pos += n;
    }

    for (int i : at)
    {
        INFO ("pulse at " << i);
        const int expected = i + latency;
        CHECK (peakIndex (y[0], expected - spacing / 2, expected + spacing / 2) == expected);
        CHECK (std::abs (y[0][(std::size_t) expected] - 0.1f) < 0.002f);
        CHECK (std::abs (y[1][(std::size_t) expected] + 0.1f) < 0.002f);
        // Nothing else of any size nearby: a replayed copy would be about 0.1.
        CHECK (largestElsewhere (y[0], expected - spacing / 2, expected + spacing / 2, expected, 80) < 0.005f);
    }
}
} // namespace

TEST_CASE ("Changing settings mid-stream never moves the audio", "[plugin][latency]")
{
    // Switching modules on and off and changing the lookahead and output format, the way
    // automation or a user would during playback.
    constexpr double rate = 48000.0;
    const int spacing = 6000;
    const auto change = [] (CirrusProcessor& p, int position)
    {
        switch ((position / 2500) % 6)
        {
            case 0: set (p, params::clipperOn, 1.0f); break;
            case 1: set (p, params::lookahead, p.parameters().getParameter (params::lookahead)->convertFrom0to1 (0.0f)); break;
            case 2: set (p, params::limiterOn, 0.0f); break;
            case 3: set (p, params::outputFormat, 2.0f); break;
            case 4: set (p, params::limiterOn, 1.0f); set (p, params::clipperOn, 0.0f); break;
            default: set (p, params::lookahead, p.parameters().getParameter (params::lookahead)->convertFrom0to1 (1.0f)); set (p, params::outputFormat, 0.0f); break;
        }
    };
    checkPulsesSurvive (rate, spacing, change, false);
}

TEST_CASE ("Host bypass can be switched at any time without losing audio", "[plugin][latency]")
{
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        INFO (rate << " Hz");
        checkPulsesSurvive (rate, (int) (rate / 8.0), [] (CirrusProcessor& p, int position)
                            { set (p, params::clipperOn, (position / 9000) % 2 == 0 ? 1.0f : 0.0f); }, true);
    }
}

TEST_CASE ("Bypass keeps the same delay as processing", "[plugin][latency]")
{
    for (double rate : rates)
    {
        INFO (rate << " Hz");
        const int total = (int) (rate * 0.25);
        const auto x = impulses (rate, total, { 777 }, 0.5f);
        int latency = -1;
        const auto y = render ({ rate, 512, false, {} }, x, varyingBlocks (512, 5), &latency, {}, true);
        CHECK (std::memcmp (&y[0][(std::size_t) (777 + latency)], &x[0][777], sizeof (float)) == 0);  // bit for bit
        CHECK (peakIndex (y[0], 0, total) == 777 + latency);
    }
}

TEST_CASE ("Offline and realtime renders are identical, in any block sizes", "[plugin][parity]")
{
    // What a host's null test checks (#53): bounce against playback. The processor has no
    // offline-only path, so both must be bit-identical, and so must any way of cutting the
    // audio into blocks: hosts vary block sizes freely, most of all when bouncing.
    const auto everything = [] (CirrusProcessor& p)
    {
        set (p, params::clipperOn, 1.0f);
        set (p, params::clipperDrive, 4.0f);
        set (p, params::outputFormat, 1.0f);
        set (p, params::noiseShaping, 1.0f);
    };
    for (double rate : rates)
        for (const auto& setup : { std::function<void (CirrusProcessor&)> {}, std::function<void (CirrusProcessor&)> (everything) })
        {
            INFO (rate << " Hz, " << (setup ? "every module" : "defaults"));
            const auto x = programme (rate, 1.5, 41);
            const auto realtime = render ({ rate, 512, false, setup }, x, fixedBlocks (512));
            CHECK (identical (render ({ rate, 512, true, setup }, x, fixedBlocks (512)), realtime));
            CHECK (identical (render ({ rate, 512, true, setup }, x, varyingBlocks (512, 7)), realtime));
            CHECK (identical (render ({ rate, 4096, true, setup }, x, fixedBlocks (4096)), realtime));
            CHECK (identical (render ({ rate, 64, false, setup }, x, fixedBlocks (64)), realtime));
        }
}
