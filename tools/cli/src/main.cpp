// cirrus-cli: run the Cirrus DSP core offline on WAV files (issue #11).

#include "Aliasing.h"
#include "Bench.h"
#include "Blind.h"
#include "CodecCheck.h"
#include "Commands.h"
#include "Conformance.h"
#include "DeliveryReport.h"
#include "TruePeakGate.h"
#include "TruePeakError.h"

#include <cirrus/core/Version.h>

#include <cstdio>
#include <exception>
#include <string>
#include <vector>

namespace
{
const char* usage = R"(cirrus-cli %s: run the Cirrus DSP core offline.

Usage:
  cirrus-cli render <module> <in.wav> <out.wav> [--block-size N]
      Process a file with a core module. Output is 32-bit float WAV, aligned
      with the input (module latency is removed). Default block size 512.
  cirrus-cli measure <in.wav> [--json] [--weights w1,w2,...]
                     [--expect golden.json [--tolerance X]]
      Loudness (BS.1770-5), loudness range, true peak, PLR and PSR.
      Weights are BS.1770 channel weights, e.g. 1,1,1,0,1.41,1.41 for 5.1.
      --expect checks the readings against a golden values file instead of
      printing them; exit code 1 if any differs by more than X (default 0.02).
  cirrus-cli compare <actual.wav> <expected.wav> [--tolerance-db X] [--json]
      Pass if no sample differs by more than X dBFS (default: identical).
      Exit code 0 on pass, 1 on fail.
  cirrus-cli generate <program|sine|noise|silence> <out.wav>
      [--rate R] [--seconds S] [--channels N] [--freq F] [--level dBFS] [--seed N]
      Test signals. "program" is the 20 s signal the meter goldens use.
  cirrus-cli conformance [--rate R] [--ebu-dir DIR] [--json-out F] [--markdown-out F]
      EBU Tech 3341 and 3342 minimum-requirement tests for the meter. Without
      --ebu-dir, the cases are synthesized from the specifications (default
      48000 Hz). With --ebu-dir, the official EBU files in DIR are measured;
      they are licensed for internal R&D only, so keep them out of the repo.
      --markdown-out appends a summary table (for $GITHUB_STEP_SUMMARY).
  cirrus-cli truepeak-error [--rate R] [--json-out F] [--markdown-out F] [--check]
      Measures the true-peak meter's worst under- and over-read per frequency
      for an isolated peak at 32 positions per sample (docs/true-peak.md).
      --check fails (exit 1) if the meter is worse than its published figure.
  cirrus-cli codec <in.wav> --codec aac|opus|vorbis [--bitrate KBPS]
                   [--ceiling dBTP] [--decoded out.wav] [--delta out.wav] [--json]
      Encode and decode in memory, as a streaming listener would hear it.
      Reports encoder, bitrate and removed delay, and the decoded true peak
      against the ceiling (default -1 dBTP): exit code 1 if it is over.
      --decoded and --delta write the decoded file and decoded minus input,
      both aligned to the input sample for sample. AAC uses AudioToolbox on
      macOS and Media Foundation on Windows. Default bitrate 256 kbps.
  cirrus-cli deliver <master.wav> [--target spotify,apple-music,apple-atmos]
                     [--weights w1,w2,...] [--no-codecs] [--json]
                     [--json-out F] [--markdown-out F]
      Delivery report: checks the master against each platform's published
      limits (loudness, true peak, format) and encodes it with the codecs the
      platform uses to check the decoded audio does not clip. Every figure
      says whether it is the platform's own, third-party or Cirrus's. Without
      --target, every target that fits the file. Exit code 1 if any fails.
  cirrus-cli truepeak-gate [--rate R] [--ceiling dBTP] [--no-codecs]
                           [--json-out F] [--markdown-out F]
      M1 gate (#28): the stress suite (near-Nyquist sines, squares, clipped
      and dense content) through the true-peak limiter at 44.1, 48 and
      96 kHz. Exit code 1 if any output reads over the ceiling (default
      -1 dBTP). Also reports each limited output's decoded true peak after
      AAC 256 and Vorbis 320. --markdown-out appends a table.
  cirrus-cli bench [--seconds S] [--check] [--margin X] [--json-out F]
                   [--markdown-out F]
      M1 gate (#30): the share of one core the delivery limiter and the
      chain take at each rate, and the worst callback at 64 samples and
      48 kHz. With --check, exit code 1
      over budget (docs/performance.md); --margin X multiplies the budgets
      for shared machines.
  cirrus-cli aliasing [--check] [--json-out F] [--markdown-out F]
      The worst alias each nonlinear module makes for a sine 7 dB over its
      ceiling at 1, 5 and 9 kHz (docs/metrics.md). --check fails (exit 1)
      if a module is worse than its limit.
  cirrus-cli modules
      List the modules render can run.
  cirrus-cli blind make <a.wav> <b.wav> <dir> [--trials N] [--start S]
                        [--seconds S] [--seed N]
      Blind ABX test (docs/listening.md). Cuts the same excerpt from two
      renders, matches their loudness by turning the louder down, and writes
      <dir>/listener/ (A, B, X01... and answers.txt) for the listener and
      <dir>/key.json for you. Default 16 trials, whole file.
  cirrus-cli blind score <dir>/key.json <answers.txt> [--json]
      Counts correct answers and the chance of that score by guessing.
  cirrus-cli version [--json]
      Version label, release channel and the feature flags this build
      offers (docs/releasing.md).

Exit codes: 0 success, 1 comparison failed, 2 usage or I/O error.
)";
}

int main (int argc, char** argv)
{
    using namespace cirrus::cli;

    if (argc < 2 || std::string (argv[1]) == "--help" || std::string (argv[1]) == "-h")
    {
        std::printf (usage, cirrus::core::versionLabel());
        return argc < 2 ? exitError : exitOk;
    }

    const std::string command = argv[1];
    try
    {
        const auto args = parseArgs (std::vector<std::string> (argv + 2, argv + argc));
        if (command == "render")
            return render (args);
        if (command == "measure")
            return measure (args);
        if (command == "compare")
            return compare (args);
        if (command == "generate")
            return generate (args);
        if (command == "conformance")
            return conformance (args);
        if (command == "truepeak-error")
            return truePeakError (args);
        if (command == "bench")
            return bench (args);
        if (command == "truepeak-gate")
            return truePeakGate (args);
        if (command == "deliver")
            return deliveryReport (args);
        if (command == "codec")
            return codecCheck (args);
        if (command == "aliasing")
            return aliasing (args);
        if (command == "modules")
            return modules (args);
        if (command == "version")
            return version (args);
        if (command == "blind" && ! args.positional.empty())
        {
            auto rest = args;
            const auto sub = rest.positional.front();
            rest.positional.erase (rest.positional.begin());
            if (sub == "make")
                return blindMake (rest);
            if (sub == "score")
                return blindScore (rest);
        }
        std::fprintf (stderr, "unknown command '%s'; run cirrus-cli --help\n", command.c_str());
    }
    catch (const std::exception& e)
    {
        std::fprintf (stderr, "error: %s\n", e.what());
    }
    return exitError;
}
