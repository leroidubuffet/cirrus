#include "cirrus/codec/Codec.h"
#include "cirrus/codec/Resampler.h"

#include <stdexcept>

namespace cirrus::codec
{
const char* name (Kind kind) noexcept
{
    switch (kind)
    {
        case Kind::aac: return "AAC";
        case Kind::opus: return "Opus";
        case Kind::vorbis: return "Vorbis";
    }
    return "?";
}

bool available (Kind kind) noexcept
{
    return kind == Kind::aac ? aacAvailable() : true;
}

Result roundTrip (const std::vector<std::vector<float>>& input, int sampleRate, const Settings& settings)
{
    if (input.empty() || input.front().empty())
        throw std::invalid_argument ("codec round trip: no audio");
    for (const auto& ch : input)
        if (ch.size() != input.front().size())
            throw std::invalid_argument ("codec round trip: channels differ in length");
    if (settings.bitrateKbps < 16 || settings.bitrateKbps > 512)
        throw std::invalid_argument ("codec round trip: bitrate must be 16 to 512 kbps");

    if (settings.kind == Kind::opus)
        return opusRoundTrip (input, sampleRate, settings.bitrateKbps);  // resamples around its own 48 kHz

    // Streaming AAC and Vorbis run at 44.1 or 48 kHz, and the encoders refuse higher rates at
    // streaming bitrates. Convert a high-rate master first, as the platforms do, through the
    // zero-phase resampler, so the output still lines up with the input.
    const int codecRate = sampleRate <= 48000 ? sampleRate : (sampleRate % 44100 == 0 ? 44100 : 48000);
    std::vector<std::vector<float>> atCodecRate;
    if (codecRate != sampleRate)
        for (const auto& ch : input)
            atCodecRate.push_back (resample (ch, sampleRate, codecRate));
    const auto& in = codecRate != sampleRate ? atCodecRate : input;

    Result r = settings.kind == Kind::vorbis ? vorbisRoundTrip (in, codecRate, settings.bitrateKbps)
                                             : aacRoundTrip (in, codecRate, settings.bitrateKbps);
    if (codecRate != sampleRate)
        for (auto& ch : r.channels)
        {
            ch = resample (ch, codecRate, sampleRate);
            ch.resize (input.front().size(), 0.0f);
        }
    return r;
}
} // namespace cirrus::codec
