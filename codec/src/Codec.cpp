#include "cirrus/codec/Codec.h"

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

    switch (settings.kind)
    {
        case Kind::opus: return opusRoundTrip (input, sampleRate, settings.bitrateKbps);
        case Kind::vorbis: return vorbisRoundTrip (input, sampleRate, settings.bitrateKbps);
        case Kind::aac: return aacRoundTrip (input, sampleRate, settings.bitrateKbps);
    }
    throw std::invalid_argument ("codec round trip: unknown codec");
}
} // namespace cirrus::codec
