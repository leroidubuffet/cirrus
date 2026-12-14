// Version label, release channel and feature flags (issue #26, docs/releasing.md).

#include <cirrus/core/Version.h>

#include <catch2/catch_test_macros.hpp>

#include <cctype>
#include <cstring>
#include <set>
#include <string>
#include <string_view>

using namespace cirrus::core;

TEST_CASE ("Version string matches the project version", "[version]")
{
    CHECK (std::strcmp (versionString(), "0.1.0") == 0);
}

TEST_CASE ("The label starts with the version and names the channel", "[version]")
{
    const std::string_view label = versionLabel();
    const std::string_view version = versionString();
    REQUIRE (label.starts_with (version));
    CHECK ((label.size() == version.size() || label[version.size()] == '-'));
    CHECK (channel() == channelOf (label));
}

TEST_CASE ("Channels follow from the label", "[version]")
{
    CHECK (channelOf ("0.1.0") == Channel::stable);
    CHECK (channelOf ("1.12.3") == Channel::stable);
    CHECK (channelOf ("0.1.0-beta.1") == Channel::beta);
    CHECK (channelOf ("0.1.0-rc.2") == Channel::beta);
    CHECK (channelOf ("0.1.0-dev") == Channel::dev);
    CHECK (channelOf ("0.1.0-dev.1baa6a4c") == Channel::dev);
    CHECK (std::string (channelName (Channel::dev)) == "dev");
    CHECK (std::string (channelName (Channel::beta)) == "beta");
    CHECK (std::string (channelName (Channel::stable)) == "stable");
}

TEST_CASE ("Experiments never reach a stable build", "[version][features]")
{
    // Dev builds offer everything, beta builds what is ready for beta, stable builds only
    // what is stable.
    for (const auto build : { Channel::dev, Channel::beta, Channel::stable })
        CHECK (featureOffered (Channel::stable, build));
    CHECK (featureOffered (Channel::beta, Channel::dev));
    CHECK (featureOffered (Channel::beta, Channel::beta));
    CHECK_FALSE (featureOffered (Channel::beta, Channel::stable));
    CHECK (featureOffered (Channel::dev, Channel::dev));
    CHECK_FALSE (featureOffered (Channel::dev, Channel::beta));
    CHECK_FALSE (featureOffered (Channel::dev, Channel::stable));

    CHECK_FALSE (featureEnabled ("no-such-feature"));
}

TEST_CASE ("Feature flags are well formed", "[version][features]")
{
    std::set<std::string_view> ids;
    for (const auto& f : featureFlags)
    {
        INFO (std::string (f.id));
        CHECK (ids.insert (f.id).second);  // unique
        CHECK_FALSE (f.id.empty());
        for (const char c : f.id)
            CHECK ((std::islower ((unsigned char) c) || std::isdigit ((unsigned char) c) || c == '-'));
        CHECK_FALSE (f.description.empty());
        CHECK (featureEnabled (f.id) == featureOffered (f.readyFor, channel()));
    }
}
