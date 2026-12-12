#include "cirrus/codec/Codec.h"
#include "cirrus/codec/Resampler.h"

#include <opus.h>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>

namespace cirrus::codec
{
namespace
{
    constexpr int opusRate = 48000;
    constexpr int frameSize = 960;  // 20 ms, the usual streaming frame
    constexpr int maxPacket = 4000;

    struct EncoderDeleter
    {
        void operator() (OpusEncoder* e) const noexcept { opus_encoder_destroy (e); }
    };
    struct DecoderDeleter
    {
        void operator() (OpusDecoder* d) const noexcept { opus_decoder_destroy (d); }
    };

    void check (int result, const char* what)
    {
        if (result < 0)
            throw std::runtime_error (std::string ("Opus: ") + what + ": " + opus_strerror (result));
    }
} // namespace

Result opusRoundTrip (const std::vector<std::vector<float>>& input, int sampleRate, int bitrateKbps)
{
    const int channels = (int) input.size();
    if (channels > 2)
        throw std::invalid_argument ("Opus round trip: mono or stereo only");

    // Opus runs at 48 kHz: resample around it.
    std::vector<std::vector<float>> in48;
    for (const auto& ch : input)
        in48.push_back (resample (ch, sampleRate, opusRate));
    const int frames = (int) in48.front().size();

    int error = 0;
    std::unique_ptr<OpusEncoder, EncoderDeleter> enc (opus_encoder_create (opusRate, channels, OPUS_APPLICATION_AUDIO, &error));
    check (error, "creating the encoder");
    std::unique_ptr<OpusDecoder, DecoderDeleter> dec (opus_decoder_create (opusRate, channels, &error));
    check (error, "creating the decoder");
    check (opus_encoder_ctl (enc.get(), OPUS_SET_BITRATE (bitrateKbps * 1000)), "setting the bitrate");
    check (opus_encoder_ctl (enc.get(), OPUS_SET_COMPLEXITY (10)), "setting the complexity");
    check (opus_encoder_ctl (enc.get(), OPUS_SET_VBR (1)), "setting VBR");
    opus_int32 lookahead = 0;
    check (opus_encoder_ctl (enc.get(), OPUS_GET_LOOKAHEAD (&lookahead)), "reading the lookahead");

    // Pad with silence so the lookahead and the last partial frame come out.
    const int total = ((frames + lookahead + frameSize - 1) / frameSize) * frameSize;
    std::vector<float> interleaved ((std::size_t) (frameSize * channels));
    std::vector<float> decoded ((std::size_t) (frameSize * channels));
    std::vector<std::vector<float>> out48 ((std::size_t) channels);
    for (auto& ch : out48)
        ch.reserve ((std::size_t) total);
    unsigned char packet[maxPacket];

    for (int start = 0; start < total; start += frameSize)
    {
        for (int i = 0; i < frameSize; ++i)
            for (int c = 0; c < channels; ++c)
            {
                const int k = start + i;
                interleaved[(std::size_t) (i * channels + c)] = k < frames ? in48[(std::size_t) c][(std::size_t) k] : 0.0f;
            }
        const int bytes = opus_encode_float (enc.get(), interleaved.data(), frameSize, packet, maxPacket);
        check (bytes, "encoding");
        const int got = opus_decode_float (dec.get(), packet, bytes, decoded.data(), frameSize, 0);
        check (got, "decoding");
        for (int i = 0; i < got; ++i)
            for (int c = 0; c < channels; ++c)
                out48[(std::size_t) c].push_back (decoded[(std::size_t) (i * channels + c)]);
    }

    Result r;
    r.encoder = opus_get_version_string();
    r.bitrateKbps = bitrateKbps;
    r.codecRate = opusRate;
    r.removedDelay = lookahead;
    for (auto& ch : out48)
    {
        std::vector<float> aligned (ch.begin() + lookahead, ch.begin() + lookahead + frames);
        auto back = resample (aligned, opusRate, sampleRate);
        back.resize (input.front().size(), 0.0f);
        r.channels.push_back (std::move (back));
    }
    return r;
}
} // namespace cirrus::codec
