#pragma once

#include <string>
#include <vector>

namespace cirrus::codec
{
/** The lossy formats Cirrus checks a master against (issue #22). */
enum class Kind
{
    aac,    ///< AudioToolbox on macOS, Media Foundation on Windows
    opus,   ///< libopus
    vorbis  ///< libvorbis
};

const char* name (Kind kind) noexcept;

/** Whether this build and platform can run the codec. */
bool available (Kind kind) noexcept;

struct Settings
{
    Kind kind = Kind::aac;
    int bitrateKbps = 256;  ///< total for all channels
};

/** A decoded round trip, aligned to the input sample for sample. */
struct Result
{
    std::vector<std::vector<float>> channels;  ///< same rate and length as the input
    std::string encoder;                       ///< encoder name and version, for display
    int bitrateKbps = 0;                       ///< as requested
    int codecRate = 0;                         ///< the rate the codec ran at (Opus: always 48000;
                                               ///< AAC and Vorbis: 44100 or 48000 above 48 kHz)
    int removedDelay = 0;                      ///< encoder delay removed, in codec-rate samples
};

/** Encodes and decodes planar float audio in memory, removes the encoder's delay (Opus
    pre-skip, AAC priming) and any resampling delay, and returns audio aligned to the input,
    so the two can be subtracted for delta listening. Not for the audio thread (ADR 0003).
    Throws std::invalid_argument for unsupported input and std::runtime_error if the codec fails. */
Result roundTrip (const std::vector<std::vector<float>>& input, int sampleRate, const Settings& settings);

// Per-codec implementations, used by roundTrip.
Result opusRoundTrip (const std::vector<std::vector<float>>& input, int sampleRate, int bitrateKbps);
Result vorbisRoundTrip (const std::vector<std::vector<float>>& input, int sampleRate, int bitrateKbps);
Result aacRoundTrip (const std::vector<std::vector<float>>& input, int sampleRate, int bitrateKbps);
bool aacAvailable() noexcept;
} // namespace cirrus::codec
