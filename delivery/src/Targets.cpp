#include "cirrus/delivery/Targets.h"

// Sources, read on 2026-12-12. Quotes are in docs/delivery-report.md.
//
//   Spotify for Artists, "Loudness normalization on Spotify"
//   Spotify, "Audio quality"
//   Apple Video and Audio Asset Guide 5.3.19 (September 2026), Dolby Atmos music deliverables
//   Apple Digital Masters (PDF), "Loudness, Dynamic Range, and Clipping" and the encoding tools
//
// When a platform changes a figure, change it here and in the doc, and say when.

namespace cirrus::delivery
{
namespace
{
    const std::string spotifyLoudnessUrl = "https://support.spotify.com/us/artists/article/loudness-normalization/";
    const std::string spotifyQualityUrl = "https://support.spotify.com/us/article/audio-quality/";
    const std::string appleAssetGuideUrl = "https://help.apple.com/itc/videoaudioassetguide/en.lproj/static.html";
    const std::string appleDigitalMastersUrl = "https://www.apple.com/apple-music/apple-digital-masters/docs/apple-digital-masters.pdf";

    Source official (std::string citation, const std::string& url) { return { Basis::official, std::move (citation), url }; }

    std::vector<Target> makeTargets()
    {
        std::vector<Target> t;

        {
            Target s;
            s.id = "spotify";
            s.name = "Spotify";
            s.maxTruePeakDbtp = { -1.0, official ("Spotify: keep it below -1 dB TP max; best for lossy formats (Ogg/Vorbis and AAC)", spotifyLoudnessUrl) };
            s.loudTruePeakDbtp = Limit { -2.0, official ("Spotify: if your master is louder than -14 dB integrated LUFS, keep True Peak below -2 dB", spotifyLoudnessUrl) };
            s.loudAboveLufs = -14.0;
            s.normalization = Normalization { { -14.0, true, 1.0 },
                                              official ("Spotify: tracks are adjusted to -14 dB LUFS (ITU 1770); quiet tracks are raised leaving 1 dB headroom for lossy encodings", spotifyLoudnessUrl) };
            s.codecs.push_back ({ codec::Kind::vorbis, 320,
                                  { Basis::cirrus, "Spotify names Ogg/Vorbis as a lossy format and its Very high quality as about 320 kbit/s; the clipping criterion is Cirrus's", spotifyQualityUrl } });
            s.codecs.push_back ({ codec::Kind::aac, 256,
                                  { Basis::cirrus, "Spotify's web player streams AAC at 256 kbit/s on Premium; the clipping criterion is Cirrus's", spotifyQualityUrl } });
            s.notes.push_back ("Spotify does not publish a maximum loudness: louder masters are turned down to -14 LUFS (Normal), -11 LUFS (Loud) or -19 LUFS (Quiet).");
            t.push_back (std::move (s));
        }

        {
            Target a;
            a.id = "apple-music";
            a.name = "Apple Music";
            a.maxTruePeakDbtp = { -1.0, official ("Apple Digital Masters: leave at least 1 dB of headroom, because 4x oversampling on playback can clip", appleDigitalMastersUrl) };
            a.bitsPerSample = 24;
            a.bitsAdvisory = true;  // Apple Music takes 16-bit too; the Apple Digital Masters badge needs 24
            a.formatSource = official ("Apple asset guide 5.3.19: Apple Digital Masters audio must be delivered at 24-bit resolution "
                                       "(Apple Music also accepts 16-bit, without the badge)", appleAssetGuideUrl);
            a.normalization = Normalization { { -16.0, false, 0.0 },
                                              { Basis::thirdParty, "Sound Check's reference level of about -16 LUFS is measured by third parties; Apple does not publish it", "https://www.production-expert.com/production-expert-1/apple-choose-16lufs-loudness-level-for-apple-music-heres-why" } };
            a.codecs.push_back ({ codec::Kind::aac, 256,
                                  official ("Apple Digital Masters: audition the 256 kbps AAC encode so that it does not clip (afclip)", appleDigitalMastersUrl) });
            a.notes.push_back ("Apple publishes no loudness target for stereo music.");
            a.notes.push_back ("Apple's AAC encode starts from a 32-bit float sample-rate conversion; Cirrus encodes with the system AAC encoder at the master's rate, which is close but not identical.");
            t.push_back (std::move (a));
        }

        {
            Target d;
            d.id = "apple-atmos";
            d.name = "Apple Music, Dolby Atmos";
            d.maxIntegratedLufs = Limit { -18.0, official ("Apple asset guide 5.3.19: integrated loudness must not exceed -18 LKFS, measured per ITU-R BS.1770-4", appleAssetGuideUrl) };
            d.maxTruePeakDbtp = { -1.0, official ("Apple asset guide 5.3.19: true-peak level must not exceed -1 dB TP, measured per ITU-R BS.1770-4", appleAssetGuideUrl) };
            d.sampleRates = { 48000, 96000 };
            d.bitsPerSample = 24;
            d.formatSource = official ("Apple asset guide 5.3.19: 24-bit LPCM at 48 kHz or 96 kHz, delivered as BWF ADM", appleAssetGuideUrl);
            d.minChannels = 3;
            d.notes.push_back ("Cirrus measures the channels it is given, with BS.1770 weights (pass --weights for surrounds and LFE). "
                               "An Atmos deliverable is a BWF ADM file; measure a channel-based render of it here.");
            d.notes.push_back ("Apple rejects Atmos mixes made from a stereo master: they must come from multitracks or stems.");
            t.push_back (std::move (d));
        }

        return t;
    }
} // namespace

const char* basisName (Basis b) noexcept
{
    switch (b)
    {
        case Basis::official: return "official";
        case Basis::thirdParty: return "third-party";
        case Basis::cirrus: return "Cirrus criterion";
    }
    return "?";
}

const std::vector<Target>& targets()
{
    static const std::vector<Target> all = makeTargets();
    return all;
}

const Target* findTarget (const std::string& id)
{
    for (const auto& t : targets())
        if (t.id == id)
            return &t;
    return nullptr;
}
} // namespace cirrus::delivery
