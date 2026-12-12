#include "WavFile.h"

#define DR_WAV_IMPLEMENTATION
#include <dr_wav.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>

namespace cirrus::cli
{
Audio readWav (const std::string& path)
{
    drwav wav;
    if (! drwav_init_file (&wav, path.c_str(), nullptr))
        throw std::runtime_error ("cannot read WAV file: " + path);

    const auto channels = (std::size_t) wav.channels;
    const auto frames = (std::size_t) wav.totalPCMFrameCount;
    std::vector<float> interleaved (channels * frames);
    const auto got = (std::size_t) drwav_read_pcm_frames_f32 (&wav, frames, interleaved.data());
    Audio audio;
    audio.sampleRate = (double) wav.sampleRate;
    audio.bitsPerSample = (int) wav.bitsPerSample;
    audio.isFloat = wav.translatedFormatTag == DR_WAVE_FORMAT_IEEE_FLOAT;
    drwav_uninit (&wav);
    if (got != frames)
        throw std::runtime_error ("WAV file ended early: " + path);

    audio.channels.assign (channels, std::vector<float> (frames));
    for (std::size_t i = 0; i < frames; ++i)
        for (std::size_t c = 0; c < channels; ++c)
            audio.channels[c][i] = interleaved[i * channels + c];
    return audio;
}

void writeWav (const std::string& path, const Audio& audio, int bitsPerSample)
{
    if (bitsPerSample != 16 && bitsPerSample != 24 && bitsPerSample != 32)
        throw std::invalid_argument ("WAV output must be 16, 24 or 32 (float) bits");
    const bool pcm = bitsPerSample != 32;

    drwav_data_format format {};
    format.container = drwav_container_riff;
    format.format = pcm ? DR_WAVE_FORMAT_PCM : DR_WAVE_FORMAT_IEEE_FLOAT;
    format.channels = (drwav_uint32) audio.numChannels();
    format.sampleRate = (drwav_uint32) audio.sampleRate;
    format.bitsPerSample = (drwav_uint32) bitsPerSample;

    drwav wav;
    if (! drwav_init_file_write (&wav, path.c_str(), &format, nullptr))
        throw std::runtime_error ("cannot write WAV file: " + path);

    const auto channels = (std::size_t) audio.numChannels();
    const auto frames = (std::size_t) audio.numFrames();
    const auto bytesPerSample = (std::size_t) bitsPerSample / 8;
    std::vector<unsigned char> bytes (channels * frames * bytesPerSample);
    const double scale = std::ldexp (1.0, bitsPerSample - 1);
    for (std::size_t i = 0; i < frames; ++i)
        for (std::size_t c = 0; c < channels; ++c)
        {
            unsigned char* out = bytes.data() + (i * channels + c) * bytesPerSample;
            const float v = audio.channels[c][i];
            if (! pcm)
            {
                std::memcpy (out, &v, sizeof (float));
                continue;
            }
            const double q = std::clamp (std::round ((double) v * scale), -scale, scale - 1.0);
            const auto word = (std::uint32_t) (std::int32_t) q;
            for (std::size_t b = 0; b < bytesPerSample; ++b)
                out[b] = (unsigned char) ((word >> (8 * b)) & 0xFFu);  // little-endian
        }
    const auto written = (std::size_t) drwav_write_pcm_frames (&wav, frames, bytes.data());
    drwav_uninit (&wav);
    if (written != frames)
        throw std::runtime_error ("could not write all frames to " + path);
}
} // namespace cirrus::cli
