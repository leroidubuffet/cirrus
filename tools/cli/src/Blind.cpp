#include "Blind.h"

#include "Json.h"
#include "WavFile.h"

#include <cirrus/core/LoudnessMeter.h>
#include <cirrus/core/Version.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <random>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace cirrus::cli
{
namespace
{
namespace fs = std::filesystem;

constexpr double fadeSeconds = 0.02;      // raised-cosine edges on an excerpt, identical in every file
constexpr double matchToleranceLu = 0.01;  // after matching, A and B must read this close

double integratedLufs (const Audio& audio)
{
    core::LoudnessMeter meter;
    meter.prepare (audio.sampleRate, audio.numChannels(), false);
    std::vector<const float*> ptrs;
    for (const auto& c : audio.channels)
        ptrs.push_back (c.data());
    meter.process (ptrs.data(), audio.numFrames());
    return meter.integrated();
}

Audio excerpt (const Audio& in, double start, double seconds)
{
    const auto first = (std::size_t) std::llround (start * in.sampleRate);
    if (first >= (std::size_t) in.numFrames())
        throw std::invalid_argument ("blind make: --start is past the end of the audio");
    auto count = (std::size_t) in.numFrames() - first;
    if (seconds > 0.0)
        count = std::min (count, (std::size_t) std::llround (seconds * in.sampleRate));

    Audio out = in;
    for (auto& c : out.channels)
        c = std::vector<float> (c.begin() + (std::ptrdiff_t) first, c.begin() + (std::ptrdiff_t) (first + count));

    // Fade the cut edges so they do not click. Identical in A, B and every X.
    const auto fade = std::min (count / 2, (std::size_t) std::llround (fadeSeconds * in.sampleRate));
    for (auto& c : out.channels)
        for (std::size_t i = 0; i < fade; ++i)
        {
            const auto g = (float) (0.5 - 0.5 * std::cos (std::numbers::pi * (double) i / (double) fade));
            c[i] *= g;
            c[count - 1 - i] *= g;
        }
    return out;
}

void applyGain (Audio& audio, double db)
{
    const auto g = (float) std::pow (10.0, db / 20.0);
    for (auto& c : audio.channels)
        for (auto& s : c)
            s *= g;
}

std::string readFile (const fs::path& path)
{
    std::ifstream in (path, std::ios::binary);
    if (! in)
        throw std::runtime_error ("cannot read " + path.string());
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void writeFile (const fs::path& path, const std::string& text)
{
    std::ofstream out (path, std::ios::binary);
    if (! (out << text))
        throw std::runtime_error ("cannot write " + path.string());
}

std::string trialName (int i)
{
    char buf[16];
    std::snprintf (buf, sizeof (buf), "X%02d", i + 1);
    return buf;
}
} // namespace

double abxPValue (int correct, int trials)
{
    if (trials <= 0)
        return 1.0;
    correct = std::clamp (correct, 0, trials);
    // Sum C(n, i) / 2^n for i >= k, in logs so long tests do not overflow.
    double p = 0.0;
    for (int i = correct; i <= trials; ++i)
        p += std::exp (std::lgamma (trials + 1.0) - std::lgamma (i + 1.0) - std::lgamma (trials - i + 1.0)
                       - trials * std::numbers::ln2);
    return std::min (p, 1.0);
}

std::vector<char> readAnswers (const std::string& text, int trials)
{
    std::vector<char> answers ((std::size_t) trials, 0);
    std::istringstream in (text);
    std::string line;
    const std::regex pattern (R"(^\s*[xX]\s*0*([0-9]+)\s*[:=]?\s*([^\s#]*)\s*(#.*)?$)");
    while (std::getline (in, line))
    {
        if (! line.empty() && line.back() == '\r')
            line.pop_back();
        std::smatch m;
        if (! std::regex_match (line, m, pattern))
            continue;
        const int n = std::stoi (m[1].str());
        if (n < 1 || n > trials)
            throw std::invalid_argument ("answers: there is no trial X" + m[1].str());
        const auto value = m[2].str();
        if (value.empty())
            continue;
        const char c = (char) std::toupper ((unsigned char) value[0]);
        if (value.size() != 1 || (c != 'A' && c != 'B'))
            throw std::invalid_argument ("answers: " + trialName (n - 1) + " is \"" + value + "\"; write A or B");
        answers[(std::size_t) n - 1] = c;
    }
    std::string missing;
    for (int i = 0; i < trials; ++i)
        if (answers[(std::size_t) i] == 0)
            missing += (missing.empty() ? "" : ", ") + trialName (i);
    if (! missing.empty())
        throw std::invalid_argument ("answers: no answer for " + missing);
    return answers;
}

int blindMake (const Args& args)
{
    if (args.positional.size() != 3)
        throw std::invalid_argument (
            "usage: blind make <a.wav> <b.wav> <dir> [--trials N] [--start S] [--seconds S] [--seed N]");

    const int trials = (int) args.number ("trials", 16);
    if (trials < 1 || trials > 99)
        throw std::invalid_argument ("blind make: --trials must be 1 to 99");
    const double start = args.number ("start", 0.0);
    const double seconds = args.number ("seconds", 0.0);
    if (start < 0.0 || seconds < 0.0)
        throw std::invalid_argument ("blind make: --start and --seconds cannot be negative");
    const auto seed = args.flag ("seed") ? (std::uint64_t) std::stoull (args.get ("seed", "0"))
                                         : ((std::uint64_t) std::random_device {}() << 32) ^ std::random_device {}();

    auto a = readWav (args.positional[0]);
    auto b = readWav (args.positional[1]);
    if (a.sampleRate != b.sampleRate || a.numChannels() != b.numChannels())
        throw std::invalid_argument ("blind make: A and B must have the same sample rate and channel count");
    const int frames = std::min (a.numFrames(), b.numFrames());
    if (a.numFrames() != b.numFrames())
        std::fprintf (stderr, "note: A and B differ in length; both are cut to the shorter (%d frames)\n", frames);
    for (auto* x : { &a, &b })
        for (auto& c : x->channels)
            c.resize ((std::size_t) frames);

    a = excerpt (a, start, seconds);
    b = excerpt (b, start, seconds);

    // Loudness-match by turning the louder one down: never up, so nothing new can clip.
    const double la = integratedLufs (a), lb = integratedLufs (b);
    if (! std::isfinite (la) || ! std::isfinite (lb))
        throw std::invalid_argument ("blind make: A or B has no integrated loudness (silent, or under 0.4 s)");
    const double target = std::min (la, lb);
    const double gainA = target - la, gainB = target - lb;
    applyGain (a, gainA);
    applyGain (b, gainB);
    const double ma = integratedLufs (a), mb = integratedLufs (b);
    if (std::abs (ma - mb) > matchToleranceLu)
        throw std::runtime_error ("blind make: loudness match failed");

    // X is A or B with equal chance, independently for each trial, from a seeded generator
    // whose sequence the C++ standard fixes, so a seed reproduces a test on any machine.
    std::mt19937_64 rng (seed);
    std::string key;
    for (int i = 0; i < trials; ++i)
        key += (rng() >> 63) != 0 ? 'B' : 'A';

    const fs::path dir = args.positional[2];
    const fs::path listener = dir / "listener";
    if (fs::exists (dir / "key.json") || fs::exists (listener))
        throw std::invalid_argument ("blind make: " + dir.string() + " already holds a test; choose a new folder");
    fs::create_directories (listener);

    writeWav ((listener / "A.wav").string(), a);
    writeWav ((listener / "B.wav").string(), b);
    for (int i = 0; i < trials; ++i)
        writeWav ((listener / (trialName (i) + ".wav")).string(), key[(std::size_t) i] == 'A' ? a : b);

    std::string sheet = "# Cirrus blind test: " + std::to_string (trials) + " trials.\n"
                        "# A and B are loudness-matched. For each trial, listen to X and decide whether it is\n"
                        "# A or B. Write A or B after the colon, then return this file.\n\n";
    for (int i = 0; i < trials; ++i)
        sheet += trialName (i) + ": \n";
    writeFile (listener / "answers.txt", sheet);

    char seedText[32];
    std::snprintf (seedText, sizeof (seedText), "%llu", (unsigned long long) seed);
    JsonObject k;
    k.string ("a", fs::path (args.positional[0]).filename().string())
        .string ("b", fs::path (args.positional[1]).filename().string())
        .number ("start_seconds", start)
        .number ("seconds", (double) a.numFrames() / a.sampleRate)
        .number ("loudness_a_lufs", la)
        .number ("loudness_b_lufs", lb)
        .number ("gain_a_db", gainA)
        .number ("gain_b_db", gainB)
        .number ("matched_lufs", ma)
        .string ("seed", seedText)
        .integer ("trials", trials)
        .string ("key", key)
        .string ("cirrus", core::versionLabel());
    writeFile (dir / "key.json", k.str());

    std::printf ("Blind test: %d trials, %.1f s, A %s and B %s matched at %.2f LUFS (A %+.2f dB, B %+.2f dB).\n"
                 "Give the listener the folder %s. Keep %s: it holds the answers.\n",
                 trials, (double) a.numFrames() / a.sampleRate, args.positional[0].c_str(), args.positional[1].c_str(),
                 ma, gainA, gainB, listener.string().c_str(), (dir / "key.json").string().c_str());
    return exitOk;
}

int blindScore (const Args& args)
{
    if (args.positional.size() != 2)
        throw std::invalid_argument ("usage: blind score <key.json> <answers.txt> [--json]");

    const auto keyText = readFile (args.positional[0]);
    std::smatch m;
    if (! std::regex_search (keyText, m, std::regex (R"re("key":\s*"([AB]+)")re")))
        throw std::invalid_argument ("blind score: " + args.positional[0] + " is not a key file from blind make");
    const std::string key = m[1].str();
    const int trials = (int) key.size();
    const auto answers = readAnswers (readFile (args.positional[1]), trials);

    int correct = 0;
    for (int i = 0; i < trials; ++i)
        correct += answers[(std::size_t) i] == key[(std::size_t) i] ? 1 : 0;
    const double p = abxPValue (correct, trials);
    const bool heard = p < 0.05;

    if (args.flag ("json"))
    {
        std::printf ("%s", JsonObject()
                               .integer ("trials", trials)
                               .integer ("correct", correct)
                               .number ("p_value", p)
                               .boolean ("difference_heard", heard)
                               .str()
                               .c_str());
        return exitOk;
    }
    std::printf ("%d of %d correct. The chance of doing this well by guessing is %.3g (p).\n%s\n", correct, trials, p,
                 heard ? "The listener heard a difference (p < 0.05)."
                       : "No reliable difference heard (p >= 0.05). That is not proof there is none: "
                         "a longer test can detect smaller differences.");
    return exitOk;
}
} // namespace cirrus::cli
