#pragma once

#include "Commands.h"

namespace cirrus::cli
{
/** codec: encode and decode a file in memory (issue #22) and report what the listener of
    that stream gets: encoder, bitrate, alignment, and the decoded true peak against a ceiling. */
int codecCheck (const Args& args);
} // namespace cirrus::cli
