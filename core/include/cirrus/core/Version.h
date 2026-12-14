#pragma once

#include <array>
#include <string_view>

namespace cirrus::core
{

/** Version of the core library, for example "0.1.0": what hosts see. */
const char* versionString() noexcept;

/** Release channel of this build (docs/releasing.md). Ordered from least to most finished. */
enum class Channel
{
    dev,     // local and dry-run builds
    beta,    // tagged pre-releases: x.y.z-beta.N, x.y.z-rc.N
    stable,  // tagged releases: x.y.z
};

/** Full label of this build, for example "0.1.0-beta.1" or "0.1.0-dev.1baa6a4c". Shown to
    people and written to reports and saved sessions; versionString() stays numeric. */
const char* versionLabel() noexcept;

/** The channel this build was made for, derived from its label. */
Channel channel() noexcept;

/** Lower-case name: "dev", "beta" or "stable". */
const char* channelName (Channel) noexcept;

/** The channel a label belongs to: "x.y.z" is stable, a "-dev" suffix is dev, any other
    suffix is beta. Build-time validation and the tests use the same rule. */
constexpr Channel channelOf (std::string_view label) noexcept
{
    const auto dash = label.find ('-');
    if (dash == std::string_view::npos)
        return Channel::stable;
    return label.substr (dash + 1).starts_with ("dev") ? Channel::dev : Channel::beta;
}

//==============================================================================
// Feature flags (issue #26). A feature still being tried out is listed here with the least
// finished channel it is ready for, and the code asks featureEnabled before offering it.
// A dev build enables every feature, a beta build those ready for beta or stable, and a
// stable build only stable ones, so experiments never reach a stable release by accident.
// When a feature is finished, mark it stable; once a stable release has shipped it, remove
// the flag and the checks.

struct FeatureFlag
{
    std::string_view id;           // kebab-case, for example "codec-preview"
    Channel readyFor;              // the least finished channel that gets it
    std::string_view description;  // one line, for `cirrus-cli version`
};

/** Every feature flag. Empty while nothing is under trial. */
inline constexpr std::array<FeatureFlag, 0> featureFlags {};

/** Whether a build for `build` offers a feature ready for `readyFor`. */
constexpr bool featureOffered (Channel readyFor, Channel build) noexcept
{
    return static_cast<int> (build) <= static_cast<int> (readyFor);
}

/** Whether this build offers the feature `id`. False for an id that is not in featureFlags. */
bool featureEnabled (std::string_view id) noexcept;

} // namespace cirrus::core
