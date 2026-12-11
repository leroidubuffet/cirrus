#include "CodecCheck.h"

#include "Json.h"
#include "WavFile.h"

#include <cirrus/codec/Codec.h>
#include <cirrus/core/LoudnessMeter.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace cirrus::cli
{
namespace
{
    struct Reading
    {
        double integrated, truePeak, samplePeak;
    };

    Reading measureAudio (const Audio& a)
    {
        core::LoudnessMeter meter;
        meter.prepare (a.sampleRate, a.numChannels());
        std::vector<const float*> ptrs;
        for (const auto& c : a.channels)
            ptrs.push_back (c.data());
        meter.process (ptrs.data(), a.numFrames());
        return { meter.integrated(), meter.truePeak(), meter.samplePeak() };
    }

    codec::Kind parseKind (const std::string& s)
    {
        if (s == "aac")
            return codec::Kind::aac;
        if (s == "opus")
            return codec::Kind::opus;
        if (s == "vorbis")
            return codec::Kind::vorbis;
        throw std::invalid_argument ("--codec must be aac, opus or vorbis");
    }
} // namespace

int codecCheck (const Args& args)
{
    if (args.positional.size() != 1)
        throw std::invalid_argument ("usage: codec <in.wav> --codec aac|opus|vorbis [--bitrate KBPS] [--ceiling dBTP] "
                                     "[--decoded out.wav] [--delta out.wav] [--json]");
    const auto kind = parseKind (args.get ("codec", ""));
    const int bitrate = (int) args.number ("bitrate", 256);
    const double ceiling = args.number ("ceiling", -1.0);
    if (! codec::available (kind))
        throw std::runtime_error (std::string (codec::name (kind)) + " is not available on this platform");

    const auto in = readWav (args.positional[0]);
    const auto result = codec::roundTrip (in.channels, (int) std::lround (in.sampleRate), { kind, bitrate });

    Audio decoded { in.sampleRate, result.channels };
    const auto before = measureAudio (in);
    const auto after = measureAudio (decoded);
    const double overBy = after.truePeak - ceiling;
    const bool over = overBy > 0.0;

    if (args.flag ("decoded"))
        writeWav (args.get ("decoded", ""), decoded);
    if (args.flag ("delta"))
    {
        Audio delta = decoded;
        for (std::size_t c = 0; c < delta.channels.size(); ++c)
            for (std::size_t i = 0; i < delta.channels[c].size(); ++i)
                delta.channels[c][i] -= in.channels[c][i];
        writeWav (args.get ("delta", ""), delta);
    }

    if (args.flag ("json"))
    {
        JsonObject j;
        j.string ("codec", codec::name (kind))
            .string ("encoder", result.encoder)
            .integer ("bitrate_kbps", result.bitrateKbps)
            .integer ("codec_rate", result.codecRate)
            .integer ("removed_delay", result.removedDelay)
            .number ("ceiling_dbtp", ceiling)
            .number ("true_peak_before", before.truePeak)
            .number ("true_peak_after", after.truePeak)
            .number ("integrated_before", before.integrated)
            .number ("integrated_after", after.integrated)
            .boolean ("over", over);
        std::printf ("%s\n", j.str().c_str());
    }
    else
    {
        std::printf ("%-20s %s\n", "Codec", codec::name (kind));
        std::printf ("%-20s %s\n", "Encoder", result.encoder.c_str());
        std::printf ("%-20s %d kbps\n", "Bitrate", result.bitrateKbps);
        std::printf ("%-20s %d Hz\n", "Codec rate", result.codecRate);
        std::printf ("%-20s %d samples (removed; output aligned to input)\n", "Encoder delay", result.removedDelay);
        std::printf ("%-20s %9.2f dBTP -> %.2f dBTP\n", "True peak", before.truePeak, after.truePeak);
        std::printf ("%-20s %9.2f LUFS -> %.2f LUFS\n", "Integrated", before.integrated, after.integrated);
        if (over)
            std::printf ("OVER: decoded true peak is %.2f dB above the %.2f dBTP ceiling\n", overBy, ceiling);
        else
            std::printf ("OK: decoded true peak is %.2f dB under the %.2f dBTP ceiling\n", -overBy, ceiling);
    }
    return over ? exitMismatch : exitOk;
}
} // namespace cirrus::cli
