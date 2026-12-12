#include "cirrus/codec/Codec.h"

// AAC through Windows Media Foundation's AAC encoder and decoder MFTs (issue #22), in memory.
//
// Limits of the Windows encoder, reported rather than hidden: 16-bit PCM input,
// 44.1 or 48 kHz, mono or stereo, and four bitrates (96, 128, 160, 192 kbps). The
// requested bitrate is rounded down to the nearest of them; Result::bitrateKbps and
// Result::encoder say what was used. The encoder's delay is measured once per
// configuration with a calibration burst, then removed.

#ifndef NOMINMAX
    #define NOMINMAX
#endif
#include <windows.h>

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <wmcodecdsp.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <tuple>

using Microsoft::WRL::ComPtr;

namespace cirrus::codec
{
namespace
{
    void check (HRESULT hr, const char* what)
    {
        if (FAILED (hr))
        {
            char code[16];
            std::snprintf (code, sizeof (code), "0x%08lX", (unsigned long) hr);
            throw std::runtime_error (std::string ("AAC (Media Foundation): ") + what + " failed, " + code);
        }
    }

    /** COM and Media Foundation for the calling thread, for the duration of a round trip. */
    struct Session
    {
        bool uninitCom = false;
        Session()
        {
            const HRESULT hr = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
            uninitCom = SUCCEEDED (hr);  // RPC_E_CHANGED_MODE: the thread already has COM
            check (MFStartup (MF_VERSION, MFSTARTUP_LITE), "starting Media Foundation");
        }
        ~Session()
        {
            MFShutdown();
            if (uninitCom)
                CoUninitialize();
        }
    };

    constexpr int supportedKbps[] { 96, 128, 160, 192 };

    int windowsBitrate (int requested)
    {
        int chosen = supportedKbps[0];
        for (int k : supportedKbps)
            if (k <= requested)
                chosen = k;
        return chosen;
    }

    /** A sample with the data copied in. Media Foundation needs a time and a duration on
        every input sample (MF_E_NO_SAMPLE_DURATION otherwise), in 100 ns units. */
    ComPtr<IMFSample> makeSample (const void* data, DWORD bytes, LONGLONG time, LONGLONG duration)
    {
        ComPtr<IMFMediaBuffer> buffer;
        check (MFCreateMemoryBuffer (bytes, &buffer), "allocating a buffer");
        BYTE* dst = nullptr;
        check (buffer->Lock (&dst, nullptr, nullptr), "locking a buffer");
        std::memcpy (dst, data, bytes);
        buffer->Unlock();
        check (buffer->SetCurrentLength (bytes), "sizing a buffer");
        ComPtr<IMFSample> sample;
        check (MFCreateSample (&sample), "creating a sample");
        check (sample->AddBuffer (buffer.Get()), "adding a buffer");
        check (sample->SetSampleTime (time), "timing a sample");
        check (sample->SetSampleDuration (duration), "timing a sample");
        return sample;
    }

    /** Pulls every available output from an MFT; calls take (bytes, size, time, duration) for each. */
    template <typename Take>
    void drainOutput (IMFTransform* mft, Take&& take)
    {
        MFT_OUTPUT_STREAM_INFO info {};
        check (mft->GetOutputStreamInfo (0, &info), "reading output stream info");
        const bool providesSamples = (info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
        for (;;)
        {
            MFT_OUTPUT_DATA_BUFFER out {};
            ComPtr<IMFSample> sample;
            if (! providesSamples)
            {
                ComPtr<IMFMediaBuffer> buffer;
                check (MFCreateMemoryBuffer (std::max<DWORD> (info.cbSize, 1 << 16), &buffer), "allocating output");
                check (MFCreateSample (&sample), "creating an output sample");
                check (sample->AddBuffer (buffer.Get()), "adding an output buffer");
                out.pSample = sample.Get();
            }
            DWORD status = 0;
            const HRESULT hr = mft->ProcessOutput (0, 1, &out, &status);
            if (out.pEvents != nullptr)
                out.pEvents->Release();
            if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT)
                return;
            check (hr, "processing output");
            ComPtr<IMFSample> produced;
            produced.Attach (providesSamples ? out.pSample : nullptr);
            IMFSample* s = providesSamples ? produced.Get() : sample.Get();
            ComPtr<IMFMediaBuffer> contiguous;
            check (s->ConvertToContiguousBuffer (&contiguous), "reading output");
            BYTE* data = nullptr;
            DWORD length = 0;
            LONGLONG time = 0, duration = 0;
            s->GetSampleTime (&time);
            s->GetSampleDuration (&duration);
            check (contiguous->Lock (&data, nullptr, &length), "locking output");
            take (data, length, time, duration);
            contiguous->Unlock();
        }
    }

    /** Encodes 16-bit interleaved PCM and decodes it back to float; no alignment. */
    std::vector<float> encodeDecode (const std::vector<short>& pcm, int rate, int channels, int kbps)
    {
        ComPtr<IMFTransform> enc, dec;
        check (CoCreateInstance (CLSID_AACMFTEncoder, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&enc)), "creating the encoder");
        check (CoCreateInstance (CLSID_MSAACDecMFT, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&dec)), "creating the decoder");

        // The AAC encoder wants its output type set before its input type.
        ComPtr<IMFMediaType> aacType, pcmType;
        check (MFCreateMediaType (&aacType), "creating a media type");
        aacType->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        aacType->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_AAC);
        aacType->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        aacType->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) rate);
        aacType->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, (UINT32) channels);
        aacType->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) (kbps * 1000 / 8));
        aacType->SetUINT32 (MF_MT_AAC_PAYLOAD_TYPE, 0);
        aacType->SetUINT32 (MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION, 0x29);
        check (enc->SetOutputType (0, aacType.Get(), 0), "setting the encoder output type");

        check (MFCreateMediaType (&pcmType), "creating a media type");
        pcmType->SetGUID (MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        pcmType->SetGUID (MF_MT_SUBTYPE, MFAudioFormat_PCM);
        pcmType->SetUINT32 (MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        pcmType->SetUINT32 (MF_MT_AUDIO_SAMPLES_PER_SECOND, (UINT32) rate);
        pcmType->SetUINT32 (MF_MT_AUDIO_NUM_CHANNELS, (UINT32) channels);
        pcmType->SetUINT32 (MF_MT_AUDIO_BLOCK_ALIGNMENT, (UINT32) (2 * channels));
        pcmType->SetUINT32 (MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32) (2 * channels * rate));
        check (enc->SetInputType (0, pcmType.Get(), 0), "setting the encoder input type");

        // The decoder takes the encoder's output type as is (it carries the AudioSpecificConfig).
        ComPtr<IMFMediaType> encodedType;
        check (enc->GetOutputCurrentType (0, &encodedType), "reading the encoder output type");
        check (dec->SetInputType (0, encodedType.Get(), 0), "setting the decoder input type");
        bool floatOut = false;
        for (DWORD i = 0;; ++i)
        {
            ComPtr<IMFMediaType> t;
            if (FAILED (dec->GetOutputAvailableType (0, i, &t)))
                break;
            GUID sub {};
            t->GetGUID (MF_MT_SUBTYPE, &sub);
            if (sub == MFAudioFormat_Float)
            {
                check (dec->SetOutputType (0, t.Get(), 0), "setting the decoder output type");
                floatOut = true;
                break;
            }
        }
        if (! floatOut)
            throw std::runtime_error ("AAC (Media Foundation): the decoder offers no float output");

        enc->ProcessMessage (MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
        dec->ProcessMessage (MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);

        std::vector<float> decoded;
        auto takeDecoded = [&] (const BYTE* data, DWORD bytes, LONGLONG, LONGLONG)
        {
            const auto* f = reinterpret_cast<const float*> (data);
            decoded.insert (decoded.end(), f, f + bytes / sizeof (float));
        };
        // The encoded packets keep the times the encoder gave them.
        auto takeEncoded = [&] (const BYTE* data, DWORD bytes, LONGLONG time, LONGLONG duration)
        {
            auto sample = makeSample (data, bytes, time, duration);
            HRESULT hr = dec->ProcessInput (0, sample.Get(), 0);
            if (hr == MF_E_NOTACCEPTING)
            {
                drainOutput (dec.Get(), takeDecoded);
                hr = dec->ProcessInput (0, sample.Get(), 0);
            }
            check (hr, "decoding");
            drainOutput (dec.Get(), takeDecoded);
        };

        const std::size_t chunk = 1024 * (std::size_t) channels;
        for (std::size_t start = 0; start < pcm.size(); start += chunk)
        {
            const std::size_t n = std::min (chunk, pcm.size() - start);
            const auto frame = (LONGLONG) (start / (std::size_t) channels);
            const auto count = (LONGLONG) (n / (std::size_t) channels);
            auto sample = makeSample (pcm.data() + start, (DWORD) (n * sizeof (short)),
                                      frame * 10000000LL / rate, count * 10000000LL / rate);
            HRESULT hr = enc->ProcessInput (0, sample.Get(), 0);
            if (hr == MF_E_NOTACCEPTING)
            {
                drainOutput (enc.Get(), takeEncoded);
                hr = enc->ProcessInput (0, sample.Get(), 0);
            }
            check (hr, "encoding");
            drainOutput (enc.Get(), takeEncoded);
        }
        enc->ProcessMessage (MFT_MESSAGE_COMMAND_DRAIN, 0);
        drainOutput (enc.Get(), takeEncoded);
        dec->ProcessMessage (MFT_MESSAGE_COMMAND_DRAIN, 0);
        drainOutput (dec.Get(), takeDecoded);
        return decoded;
    }

    std::vector<short> toPcm16 (const std::vector<std::vector<float>>& input, std::size_t padFrames)
    {
        const std::size_t channels = input.size(), frames = input.front().size();
        std::vector<short> pcm ((frames + padFrames) * channels, 0);
        for (std::size_t i = 0; i < frames; ++i)
            for (std::size_t c = 0; c < channels; ++c)
                pcm[i * channels + c] = (short) std::clamp (std::lround ((double) input[c][i] * 32768.0), -32768L, 32767L);
        return pcm;
    }

    /** The encoder-plus-decoder delay for a configuration, measured once with a noise burst. */
    int measuredDelay (int rate, int channels, int kbps)
    {
        static std::mutex mutex;
        static std::map<std::tuple<int, int, int>, int> cache;
        const std::lock_guard lock (mutex);
        const auto key = std::make_tuple (rate, channels, kbps);
        if (const auto it = cache.find (key); it != cache.end())
            return it->second;

        std::vector<std::vector<float>> burst ((std::size_t) channels, std::vector<float> ((std::size_t) rate / 2, 0.0f));
        std::uint32_t s = 12345u;
        for (int i = 4096; i < 4096 + 2048; ++i)
        {
            s = 1664525u * s + 1013904223u;
            const float v = 0.5f * ((float) (s >> 8) / 16777216.0f - 0.5f);
            for (auto& ch : burst)
                ch[(std::size_t) i] = v;
        }
        const auto decoded = encodeDecode (toPcm16 (burst, 8192), rate, channels, kbps);
        const auto& ref = burst[0];
        double best = -1.0;
        int bestLag = 0;
        const std::size_t frames = decoded.size() / (std::size_t) channels;
        for (int lag = 0; lag <= 8192; ++lag)
        {
            double acc = 0.0;
            for (int i = 4096; i < 4096 + 2048; ++i)
            {
                const std::size_t k = (std::size_t) (i + lag);
                if (k < frames)
                    acc += (double) ref[(std::size_t) i] * decoded[k * (std::size_t) channels];
            }
            if (acc > best)
            {
                best = acc;
                bestLag = lag;
            }
        }
        cache[key] = bestLag;
        return bestLag;
    }
} // namespace

bool aacAvailable() noexcept
{
    try
    {
        Session session;
        ComPtr<IMFTransform> enc;
        return SUCCEEDED (CoCreateInstance (CLSID_AACMFTEncoder, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&enc)));
    }
    catch (...)
    {
        return false;
    }
}

Result aacRoundTrip (const std::vector<std::vector<float>>& input, int sampleRate, int bitrateKbps)
{
    const int channels = (int) input.size();
    if (channels > 2)
        throw std::invalid_argument ("AAC round trip: mono or stereo only");
    if (sampleRate != 44100 && sampleRate != 48000)
        throw std::invalid_argument ("AAC round trip on Windows: 44.1 or 48 kHz only");

    Session session;
    const int kbps = windowsBitrate (bitrateKbps);
    const int delay = measuredDelay (sampleRate, channels, kbps);
    const auto decoded = encodeDecode (toPcm16 (input, (std::size_t) delay + 4096), sampleRate, channels, kbps);

    Result r;
    r.encoder = "Microsoft Media Foundation AAC-LC";
    if (kbps != bitrateKbps)
        r.encoder += " (" + std::to_string (bitrateKbps) + " kbps requested; this encoder offers 96, 128, 160 or 192)";
    r.bitrateKbps = kbps;
    r.codecRate = sampleRate;
    r.removedDelay = delay;
    const std::size_t frames = input.front().size();
    const std::size_t available = decoded.size() / (std::size_t) channels;
    r.channels.assign ((std::size_t) channels, std::vector<float> (frames, 0.0f));
    for (std::size_t i = 0; i < frames && i + (std::size_t) delay < available; ++i)
        for (std::size_t c = 0; c < (std::size_t) channels; ++c)
            r.channels[c][i] = decoded[(i + (std::size_t) delay) * (std::size_t) channels + c];
    return r;
}
} // namespace cirrus::codec
