#include "WavFile.h"

#define DR_WAV_IMPLEMENTATION
#include <dr_wav.h>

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
    drwav_uninit (&wav);
    if (got != frames)
        throw std::runtime_error ("WAV file ended early: " + path);

    audio.channels.assign (channels, std::vector<float> (frames));
    for (std::size_t i = 0; i < frames; ++i)
        for (std::size_t c = 0; c < channels; ++c)
            audio.channels[c][i] = interleaved[i * channels + c];
    return audio;
}

void writeWav (const std::string& path, const Audio& audio)
{
    drwav_data_format format {};
    format.container = drwav_container_riff;
    format.format = DR_WAVE_FORMAT_IEEE_FLOAT;
    format.channels = (drwav_uint32) audio.numChannels();
    format.sampleRate = (drwav_uint32) audio.sampleRate;
    format.bitsPerSample = 32;

    drwav wav;
    if (! drwav_init_file_write (&wav, path.c_str(), &format, nullptr))
        throw std::runtime_error ("cannot write WAV file: " + path);

    const auto channels = (std::size_t) audio.numChannels();
    const auto frames = (std::size_t) audio.numFrames();
    std::vector<float> interleaved (channels * frames);
    for (std::size_t i = 0; i < frames; ++i)
        for (std::size_t c = 0; c < channels; ++c)
            interleaved[i * channels + c] = audio.channels[c][i];
    const auto written = (std::size_t) drwav_write_pcm_frames (&wav, frames, interleaved.data());
    drwav_uninit (&wav);
    if (written != frames)
        throw std::runtime_error ("could not write all frames to " + path);
}
} // namespace cirrus::cli
