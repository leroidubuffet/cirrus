#pragma once

// Platform delivery targets (issue #23). Every figure carries where it comes from, so the
// report can say which limits are a platform's own and which are not.

#include <cirrus/codec/Codec.h>

#include <optional>
#include <string>
#include <vector>

namespace cirrus::delivery
{
/** Where a figure comes from. */
enum class Basis
{
    official,    ///< the platform's own published documentation
    thirdParty,  ///< measured or reported by others; the platform does not publish it
    cirrus       ///< Cirrus's own criterion, applied to a platform's published facts
};

const char* basisName (Basis) noexcept;

struct Source
{
    Basis basis = Basis::official;
    std::string citation;  ///< the document and what it says, short enough to print
    std::string url;
};

/** A limit with its source. */
struct Limit
{
    double value = 0.0;
    Source source;
};

/** A lossy encode the platform makes from the master, to check for clipping. */
struct CodecCheck
{
    codec::Kind kind = codec::Kind::aac;
    int bitrateKbps = 256;
    Source source;
};

/** How the platform sets playback level: informative, never pass or fail. */
struct Normalization
{
    double referenceLufs = -14.0;
    /** Whether quiet tracks are turned up, and if so the true-peak headroom left above them. */
    bool raisesQuietTracks = false;
    double headroomDb = 1.0;
    Source source;
};

struct Target
{
    std::string id;    ///< short name for the command line, e.g. "spotify"
    std::string name;  ///< for people, e.g. "Spotify"

    std::optional<Limit> maxIntegratedLufs;
    Limit maxTruePeakDbtp;
    /** A lower ceiling for masters louder than loudAboveLufs (Spotify: -2 dBTP above -14 LUFS). */
    std::optional<Limit> loudTruePeakDbtp;
    double loudAboveLufs = 0.0;

    std::vector<int> sampleRates;  ///< accepted rates; empty means any
    int bitsPerSample = 0;         ///< required PCM word length; 0 means any
    bool bitsAdvisory = false;     ///< true: a different word length is flagged but still accepted
    std::optional<Source> formatSource;
    std::optional<int> minChannels;  ///< e.g. Atmos needs more than stereo

    std::optional<Normalization> normalization;
    std::vector<CodecCheck> codecs;
    std::vector<std::string> notes;  ///< printed with the report, for what Cirrus cannot check
};

/** The built-in targets: Spotify, Apple Music, Apple Music Dolby Atmos. */
const std::vector<Target>& targets();

/** nullptr if there is no target with that id. */
const Target* findTarget (const std::string& id);
} // namespace cirrus::delivery
