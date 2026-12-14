#include "cirrus/core/Version.h"

namespace cirrus::core
{

const char* versionString() noexcept
{
    return CIRRUS_VERSION_STRING;
}

const char* versionLabel() noexcept
{
    return CIRRUS_VERSION_LABEL;
}

Channel channel() noexcept
{
    static constexpr Channel c = channelOf (CIRRUS_VERSION_LABEL);
    return c;
}

const char* channelName (Channel c) noexcept
{
    switch (c)
    {
        case Channel::dev: return "dev";
        case Channel::beta: return "beta";
        case Channel::stable: return "stable";
    }
    return "dev";
}

bool featureEnabled (std::string_view id) noexcept
{
    for (const auto& f : featureFlags)
        if (f.id == id)
            return featureOffered (f.readyFor, channel());
    return false;
}

} // namespace cirrus::core
