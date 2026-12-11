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
# Xiph codecs (BSD-3-Clause) for the codec round trip (issue #22): release tarballs pinned by hash,
# checked against downloads.xiph.org's SHA256SUMS.
set(CIRRUS_OPUS_VERSION 1.5.2)
set(CIRRUS_OPUS_SHA256 65c1d2f78b9f2fb20082c38cbe47c951ad5839345876e46941612ee87f9a7ce1)
set(CIRRUS_OGG_VERSION 1.3.6)
set(CIRRUS_OGG_SHA256 83e6704730683d004d20e21b8f7f55dcb3383cdf84c0daedf30bde175f774638)
set(CIRRUS_VORBIS_VERSION 1.3.7)
set(CIRRUS_VORBIS_SHA256 0e982409a9c3fc82ee06e08205b1355e5c6aa4c36bca58146ef399621b0ce5ab)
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

# The codec library is built with the tools: the CLI runs the round trip offline, the plugin will
# run it on its worker pool (ADR 0003).
if(CIRRUS_BUILD_TOOLS OR CIRRUS_BUILD_PLUGIN)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    set(INSTALL_DOCS OFF)
    set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(INSTALL_DOCS OFF CACHE BOOL "" FORCE)
    set(INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(INSTALL_CMAKE_PACKAGE_MODULE OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(opus
        URL      https://downloads.xiph.org/releases/opus/opus-${CIRRUS_OPUS_VERSION}.tar.gz
        URL_HASH SHA256=${CIRRUS_OPUS_SHA256})
    FetchContent_Declare(ogg
        URL      https://downloads.xiph.org/releases/ogg/libogg-${CIRRUS_OGG_VERSION}.tar.gz
        URL_HASH SHA256=${CIRRUS_OGG_SHA256})
    FetchContent_Declare(vorbis
        URL      https://downloads.xiph.org/releases/vorbis/libvorbis-${CIRRUS_VORBIS_VERSION}.tar.gz
        URL_HASH SHA256=${CIRRUS_VORBIS_SHA256})
    FetchContent_MakeAvailable(opus ogg)
    # libvorbis looks for Ogg with find_package; point it at the target just built.
    set(OGG_INCLUDE_DIR ${ogg_SOURCE_DIR}/include ${ogg_BINARY_DIR}/include)
    set(OGG_LIBRARY ogg)
    if(NOT TARGET Ogg::ogg)
        add_library(Ogg::ogg ALIAS ogg)
    endif()
    # libvorbis 1.3.7 asks for CMake 2.8.12, which CMake 4 refuses; its build works with 3.5 policies.
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
    FetchContent_MakeAvailable(vorbis)
    unset(CMAKE_POLICY_VERSION_MINIMUM)
    # UBSan reports two benign patterns in libvorbis 1.3.7's psychoacoustic setup (lib/psy.c):
    #  - line 319 shifts a negative integer left; every compiler we use gives the
    #    two's-complement result;
    #  - line 347 reads noiseoff[j][17] of a float[17] row when the band is clamped to the last
    #    one, and multiplies it by an interpolation weight of exactly 0; the read stays inside
    #    the struct (the next row or field), so ASan does not object.
    # Turn UBSan off for this third-party target only. ASan, TSan and RealtimeSanitizer still
    # cover it, and our own code keeps every check.
    target_compile_options(vorbis PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang,GNU>:-fno-sanitize=undefined>)
endif()
