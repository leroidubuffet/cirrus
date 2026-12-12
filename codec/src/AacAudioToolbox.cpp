#include "cirrus/codec/Codec.h"

#include <AudioToolbox/AudioToolbox.h>

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

// AAC through Apple's AudioToolbox encoder and decoder (issue #22), in memory.
namespace cirrus::codec
{
namespace
{
    void check (OSStatus status, const char* what)
    {
        if (status != noErr)
            throw std::runtime_error (std::string ("AAC (AudioToolbox): ") + what + " failed, status " + std::to_string ((int) status));
    }

    struct Converter
    {
        AudioConverterRef ref = nullptr;
        ~Converter()
        {
            if (ref != nullptr)
                AudioConverterDispose (ref);
        }
    };

    AudioStreamBasicDescription pcmFormat (int sampleRate, int channels)
    {
        AudioStreamBasicDescription f {};
        f.mSampleRate = sampleRate;
        f.mFormatID = kAudioFormatLinearPCM;
        f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
        f.mChannelsPerFrame = (UInt32) channels;
        f.mBitsPerChannel = 32;
        f.mFramesPerPacket = 1;
        f.mBytesPerFrame = f.mBytesPerPacket = (UInt32) (4 * channels);
        return f;
    }

    AudioStreamBasicDescription aacFormat (int sampleRate, int channels)
    {
        AudioStreamBasicDescription f {};
        f.mSampleRate = sampleRate;
        f.mFormatID = kAudioFormatMPEG4AAC;
        f.mFormatFlags = kMPEG4Object_AAC_LC;
        f.mChannelsPerFrame = (UInt32) channels;
        f.mFramesPerPacket = 1024;
        return f;
    }

    struct PcmSource
    {
        const float* data;  // interleaved
        UInt32 channels;
        UInt32 frames;
        UInt32 position = 0;
    };

    OSStatus providePcm (AudioConverterRef, UInt32* ioPackets, AudioBufferList* io, AudioStreamPacketDescription**, void* user)
    {
        auto& s = *static_cast<PcmSource*> (user);
        const UInt32 n = std::min (*ioPackets, s.frames - s.position);
        io->mBuffers[0].mData = const_cast<float*> (s.data + (std::size_t) s.position * s.channels);
        io->mBuffers[0].mDataByteSize = n * s.channels * 4;
        io->mBuffers[0].mNumberChannels = s.channels;
        *ioPackets = n;
        s.position += n;
        return noErr;
    }

    struct PacketSource
    {
        const std::vector<unsigned char>* bytes;
        const std::vector<AudioStreamPacketDescription>* descriptions;
        std::size_t next = 0;
        AudioStreamPacketDescription current {};
        UInt32 channels;
    };

    OSStatus providePackets (AudioConverterRef, UInt32* ioPackets, AudioBufferList* io, AudioStreamPacketDescription** desc, void* user)
    {
        auto& s = *static_cast<PacketSource*> (user);
        if (s.next >= s.descriptions->size())
        {
            *ioPackets = 0;
            io->mBuffers[0].mData = nullptr;
            io->mBuffers[0].mDataByteSize = 0;
            return noErr;
        }
        const auto& d = (*s.descriptions)[s.next++];
        s.current = d;
        s.current.mStartOffset = 0;
        io->mBuffers[0].mData = const_cast<unsigned char*> (s.bytes->data() + d.mStartOffset);
        io->mBuffers[0].mDataByteSize = d.mDataByteSize;
        io->mBuffers[0].mNumberChannels = s.channels;
        if (desc != nullptr)
            *desc = &s.current;
        *ioPackets = 1;
        return noErr;
    }
} // namespace

bool aacAvailable() noexcept
{
    return true;
}

Result aacRoundTrip (const std::vector<std::vector<float>>& input, int sampleRate, int bitrateKbps)
{
    const int channels = (int) input.size();
    const auto frames = (UInt32) input.front().size();
    if (channels > 2)
        throw std::invalid_argument ("AAC round trip: mono or stereo only");

    std::vector<float> interleaved ((std::size_t) frames * (std::size_t) channels);
    for (UInt32 i = 0; i < frames; ++i)
        for (int c = 0; c < channels; ++c)
            interleaved[(std::size_t) i * (std::size_t) channels + (std::size_t) c] = input[(std::size_t) c][i];

    const auto pcm = pcmFormat (sampleRate, channels);
    const auto aac = aacFormat (sampleRate, channels);

    // ---- Encode ----
    Converter enc;
    check (AudioConverterNew (&pcm, &aac, &enc.ref), "creating the encoder");
    UInt32 bitrate = (UInt32) bitrateKbps * 1000;
    check (AudioConverterSetProperty (enc.ref, kAudioConverterEncodeBitRate, sizeof (bitrate), &bitrate), "setting the bitrate");
    UInt32 quality = kAudioConverterQuality_Max;
    AudioConverterSetProperty (enc.ref, kAudioConverterCodecQuality, sizeof (quality), &quality);  // best effort

    AudioConverterPrimeInfo prime {};
    UInt32 size = sizeof (prime);
    check (AudioConverterGetProperty (enc.ref, kAudioConverterPrimeInfo, &size, &prime), "reading the priming");
    UInt32 maxPacket = 0;
    size = sizeof (maxPacket);
    check (AudioConverterGetProperty (enc.ref, kAudioConverterPropertyMaximumOutputPacketSize, &size, &maxPacket), "reading the packet size");

    // Silence after the end flushes the encoder's delay out.
    const UInt32 padded = frames + prime.leadingFrames + 2048;
    std::vector<float> source ((std::size_t) padded * (std::size_t) channels, 0.0f);
    std::copy (interleaved.begin(), interleaved.end(), source.begin());
    PcmSource pcmSource { source.data(), (UInt32) channels, padded };

    std::vector<unsigned char> bytes;
    std::vector<AudioStreamPacketDescription> descriptions;
    std::vector<unsigned char> packetBuffer (maxPacket);
    for (;;)
    {
        AudioBufferList out {};
        out.mNumberBuffers = 1;
        out.mBuffers[0].mNumberChannels = (UInt32) channels;
        out.mBuffers[0].mDataByteSize = maxPacket;
        out.mBuffers[0].mData = packetBuffer.data();
        UInt32 packets = 1;
        AudioStreamPacketDescription d {};
        check (AudioConverterFillComplexBuffer (enc.ref, providePcm, &pcmSource, &packets, &out, &d), "encoding");
        if (packets == 0)
            break;
        d.mStartOffset = (SInt64) bytes.size();
        bytes.insert (bytes.end(), packetBuffer.begin(), packetBuffer.begin() + d.mDataByteSize);
        descriptions.push_back (d);
    }

    UInt32 cookieSize = 0;
    std::vector<unsigned char> cookie;
    if (AudioConverterGetPropertyInfo (enc.ref, kAudioConverterCompressionMagicCookie, &cookieSize, nullptr) == noErr && cookieSize > 0)
    {
        cookie.resize (cookieSize);
        check (AudioConverterGetProperty (enc.ref, kAudioConverterCompressionMagicCookie, &cookieSize, cookie.data()), "reading the cookie");
    }

    // ---- Decode ----
    Converter dec;
    check (AudioConverterNew (&aac, &pcm, &dec.ref), "creating the decoder");
    if (! cookie.empty())
        check (AudioConverterSetProperty (dec.ref, kAudioConverterDecompressionMagicCookie, (UInt32) cookie.size(), cookie.data()), "setting the cookie");

    PacketSource packetSource { &bytes, &descriptions, 0, {}, (UInt32) channels };
    std::vector<float> decoded;
    std::vector<float> block (4096 * (std::size_t) channels);
    for (;;)
    {
        AudioBufferList out {};
        out.mNumberBuffers = 1;
        out.mBuffers[0].mNumberChannels = (UInt32) channels;
        out.mBuffers[0].mDataByteSize = (UInt32) (block.size() * 4);
        out.mBuffers[0].mData = block.data();
        UInt32 got = 4096;
        check (AudioConverterFillComplexBuffer (dec.ref, providePackets, &packetSource, &got, &out, nullptr), "decoding");
        if (got == 0)
            break;
        decoded.insert (decoded.end(), block.begin(), block.begin() + (std::ptrdiff_t) got * channels);
    }

    Result r;
    r.encoder = "Apple AudioToolbox AAC-LC";
    r.bitrateKbps = bitrateKbps;
    r.codecRate = sampleRate;
    r.removedDelay = (int) prime.leadingFrames;
    r.channels.assign ((std::size_t) channels, std::vector<float> (frames, 0.0f));
    const std::size_t available = decoded.size() / (std::size_t) channels;
    for (UInt32 i = 0; i < frames; ++i)
    {
        const std::size_t k = (std::size_t) i + prime.leadingFrames;
        if (k >= available)
            break;
        for (int c = 0; c < channels; ++c)
            r.channels[(std::size_t) c][i] = decoded[k * (std::size_t) channels + (std::size_t) c];
    }
    return r;
}
} // namespace cirrus::codec
