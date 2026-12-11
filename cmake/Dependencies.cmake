# Third-party dependencies, pinned by version (ADR 0005).
# All of them must be AGPLv3-compatible.

include(FetchContent)

# JUCE 9, used under its AGPLv3 option.
set(CIRRUS_JUCE_VERSION 9.0.7)
# clap-juce-extensions (MIT). Pinned to a commit: tagged releases lag behind JUCE 9 support.
set(CIRRUS_CLAP_JUCE_EXTENSIONS_COMMIT 1a1f724153f7fe9960804b045d8d708f3eb29ac3)
# dr_wav (public domain or MIT-0), WAV I/O for the offline CLI. A single header, pinned by commit and hash.
set(CIRRUS_DR_LIBS_COMMIT dfbebc36e7a17a0f9511798c1bd77d96f0e74413)
set(CIRRUS_DR_WAV_SHA256 b5e762adf507b1d7ed02bc479475b5520a80522f32fa8e25701c4279e50f5969)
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

if(CIRRUS_BUILD_TOOLS)
    FetchContent_Declare(dr_wav
        URL      https://raw.githubusercontent.com/mackron/dr_libs/${CIRRUS_DR_LIBS_COMMIT}/dr_wav.h
        URL_HASH SHA256=${CIRRUS_DR_WAV_SHA256}
        DOWNLOAD_NO_EXTRACT TRUE)
    FetchContent_MakeAvailable(dr_wav)
endif()
