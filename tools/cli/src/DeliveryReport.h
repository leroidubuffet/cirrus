#pragma once

#include "Commands.h"

namespace cirrus::cli
{
/** deliver: the delivery report (issue #23), pass or fail per platform target. */
int deliveryReport (const Args& args);
} // namespace cirrus::cli
