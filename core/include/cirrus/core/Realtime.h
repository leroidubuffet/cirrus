#pragma once

/** Marks a function that must never block: no allocation, locks or I/O (ADR 0003).

    With clang 20 or later this expands to [[clang::nonblocking]], which the
    RealtimeSanitizer (-fsanitize=realtime) checks at run time. Elsewhere it expands
    to nothing.
*/
#if defined(__has_cpp_attribute)
    #if __has_cpp_attribute(clang::nonblocking)
        #define CIRRUS_NONBLOCKING [[clang::nonblocking]]
    #endif
#endif

#ifndef CIRRUS_NONBLOCKING
    #define CIRRUS_NONBLOCKING
#endif
