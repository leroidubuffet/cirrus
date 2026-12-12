#pragma once

// Plugin parameters (issue #24). IDs are part of saved state and host automation: never
// rename or reuse one (ADR 0004).

#include <juce_audio_processors/juce_audio_processors.h>

namespace cirrus::params
{
// Chain: saved with the session.
inline constexpr const char* limiterOn = "limiter_on";
inline constexpr const char* ceiling = "ceiling";
inline constexpr const char* lookahead = "lookahead";
inline constexpr const char* release = "release";
inline constexpr const char* adaptive = "adaptive";
inline constexpr const char* clipperOn = "clipper_on";
inline constexpr const char* clipperDrive = "clipper_drive";
inline constexpr const char* clipperCeiling = "clipper_ceiling";
inline constexpr const char* clipperKnee = "clipper_knee";
inline constexpr const char* outputFormat = "output_format";
inline constexpr const char* noiseShaping = "noise_shaping";


/** The parameters saved with the session, in a fixed order. */
inline constexpr const char* saved[] { limiterOn, ceiling, lookahead, release, adaptive, clipperOn,
                                       clipperDrive, clipperCeiling, clipperKnee, outputFormat, noiseShaping };
// Monitoring (Listen, Level, Preview platform, Freeze) is not a host parameter: it is not part of
// the sound, so it is neither automated nor saved. The editor sets it on the processor.

/** Listen choices, in order: matches core::MonitorSettings and core::Module. */
inline const juce::StringArray listenChoices { "Output (B)", "Input (A)", "Delta: clipper", "Delta: limiter", "Delta: dither" };
inline const juce::StringArray levelChoices { "Off", "Loudness match", "Platform preview" };
/** Platform choices: ids in cirrus::delivery::targets() with a playback normalization. */
inline const juce::StringArray platformChoices { "Spotify", "Apple Music" };
inline const char* const platformIds[] { "spotify", "apple-music" };
inline const juce::StringArray formatChoices { "Float 32-bit", "PCM 24-bit", "PCM 16-bit" };

juce::AudioProcessorValueTreeState::ParameterLayout layout();
} // namespace cirrus::params
