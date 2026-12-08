# Third-party dependencies, pinned by version (ADR 0005).
# All of them must be AGPLv3-compatible.

include(FetchContent)

# JUCE 9, used under its AGPLv3 option.
set(CIRRUS_JUCE_VERSION 9.0.7)
# clap-juce-extensions (MIT). Pinned to a commit: tagged releases lag behind JUCE 9 support.
set(CIRRUS_CLAP_JUCE_EXTENSIONS_COMMIT 1a1f724153f7fe9960804b045d8d708f3eb29ac3)
# Catch2 (BSL-1.0), unit tests only.
set(CIRRUS_CATCH2_VERSION v3.16.1)

if(CIRRUS_BUILD_PLUGIN)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${CIRRUS_JUCE_VERSION}
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(juce)

    FetchContent_Declare(clap_juce_extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG        ${CIRRUS_CLAP_JUCE_EXTENSIONS_COMMIT}
        GIT_SUBMODULES_RECURSE TRUE)
    FetchContent_MakeAvailable(clap_juce_extensions)
endif()

if(CIRRUS_BUILD_TESTS)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        ${CIRRUS_CATCH2_VERSION}
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(Catch2)
endif()
