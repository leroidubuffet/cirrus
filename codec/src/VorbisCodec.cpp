#include "cirrus/codec/Codec.h"

#include <vorbis/codec.h>
#include <vorbis/vorbisenc.h>

#include <algorithm>
#include <stdexcept>
#include <string>

namespace cirrus::codec
{
namespace
{
    /** libvorbis state for one encode-decode pass, released in reverse order. */
    struct Vorbis
    {
        vorbis_info info {}, decodeInfo {};
        vorbis_comment comment {}, decodeComment {};
        vorbis_dsp_state encoder {}, decoder {};
        vorbis_block encodeBlock {}, decodeBlock {};
        bool encoderReady = false, decoderReady = false;

        Vorbis()
        {
            vorbis_info_init (&info);
            vorbis_info_init (&decodeInfo);
            vorbis_comment_init (&comment);
            vorbis_comment_init (&decodeComment);
        }
        ~Vorbis()
        {
            if (decoderReady)
            {
                vorbis_block_clear (&decodeBlock);
                vorbis_dsp_clear (&decoder);
            }
            if (encoderReady)
            {
                vorbis_block_clear (&encodeBlock);
                vorbis_dsp_clear (&encoder);
            }
            vorbis_comment_clear (&decodeComment);
            vorbis_comment_clear (&comment);
            vorbis_info_clear (&decodeInfo);
            vorbis_info_clear (&info);
        }
        Vorbis (const Vorbis&) = delete;
        Vorbis& operator= (const Vorbis&) = delete;
    };
} // namespace

Result vorbisRoundTrip (const std::vector<std::vector<float>>& input, int sampleRate, int bitrateKbps)
{
    const int channels = (int) input.size();
    const auto frames = (long) input.front().size();
    Vorbis v;

    // Managed average bitrate, the mode streaming services' Vorbis tiers use.
    if (vorbis_encode_init (&v.info, channels, sampleRate, -1, bitrateKbps * 1000, -1) != 0)
        throw std::runtime_error ("Vorbis: unsupported channels, rate or bitrate");
    vorbis_analysis_init (&v.encoder, &v.info);
    vorbis_block_init (&v.encoder, &v.encodeBlock);
    v.encoderReady = true;

    ogg_packet header, headerComment, headerCode;
    vorbis_analysis_headerout (&v.encoder, &v.comment, &header, &headerComment, &headerCode);
    for (ogg_packet* p : { &header, &headerComment, &headerCode })
        if (vorbis_synthesis_headerin (&v.decodeInfo, &v.decodeComment, p) != 0)
            throw std::runtime_error ("Vorbis: decoder rejected a header");
    vorbis_synthesis_init (&v.decoder, &v.decodeInfo);
    vorbis_block_init (&v.decoder, &v.decodeBlock);
    v.decoderReady = true;

    std::vector<std::vector<float>> out ((std::size_t) channels);
    auto drain = [&]
    {
        ogg_packet packet;
        while (vorbis_analysis_blockout (&v.encoder, &v.encodeBlock) == 1)
        {
            vorbis_analysis (&v.encodeBlock, nullptr);
            vorbis_bitrate_addblock (&v.encodeBlock);
            while (vorbis_bitrate_flushpacket (&v.encoder, &packet) == 1)
            {
                if (vorbis_synthesis (&v.decodeBlock, &packet) == 0)
                    vorbis_synthesis_blockin (&v.decoder, &v.decodeBlock);
                float** pcm = nullptr;
                int n;
                while ((n = vorbis_synthesis_pcmout (&v.decoder, &pcm)) > 0)
                {
                    for (int c = 0; c < channels; ++c)
                        out[(std::size_t) c].insert (out[(std::size_t) c].end(), pcm[c], pcm[c] + n);
                    vorbis_synthesis_read (&v.decoder, n);
                }
            }
        }
    };

    constexpr long chunk = 4096;
    for (long start = 0; start < frames; start += chunk)
    {
        const long n = std::min (chunk, frames - start);
        float** buffer = vorbis_analysis_buffer (&v.encoder, (int) n);
        for (int c = 0; c < channels; ++c)
            std::copy_n (input[(std::size_t) c].begin() + start, n, buffer[c]);
        vorbis_analysis_wrote (&v.encoder, (int) n);
        drain();
    }
    vorbis_analysis_wrote (&v.encoder, 0);
    drain();

    Result r;
    r.encoder = vorbis_version_string();
    r.bitrateKbps = bitrateKbps;
    r.codecRate = sampleRate;
    r.removedDelay = 0;  // the decoder already starts at the first input sample
    for (auto& ch : out)
    {
        ch.resize ((std::size_t) frames, 0.0f);
        r.channels.push_back (std::move (ch));
    }
    return r;
}
} // namespace cirrus::codec
