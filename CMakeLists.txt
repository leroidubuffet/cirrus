cmake_minimum_required(VERSION 3.22)

project(Cirrus VERSION 0.1.0 LANGUAGES C CXX)

# Release label (docs/releasing.md): x.y.z for stable, x.y.z-beta.N or x.y.z-rc.N for beta, and
# x.y.z-dev[.<commit>] for everything else. The release workflow sets it from the tag; the
# channel, and so the feature flags a build offers, follow from it (core/.../Version.h).
set(CIRRUS_VERSION_LABEL "${PROJECT_VERSION}-dev" CACHE STRING "Release label, for example 0.1.0-beta.1")
string(REPLACE "." "\\." _cirrus_version_regex "${PROJECT_VERSION}")
if(NOT CIRRUS_VERSION_LABEL MATCHES "^${_cirrus_version_regex}(-[0-9A-Za-z][0-9A-Za-z.]*)?$")
    message(FATAL_ERROR "CIRRUS_VERSION_LABEL \"${CIRRUS_VERSION_LABEL}\" must be ${PROJECT_VERSION} "
                        "or ${PROJECT_VERSION}-<suffix>, matching project(Cirrus VERSION)")
endif()
message(STATUS "Cirrus ${CIRRUS_VERSION_LABEL}")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

option(CIRRUS_BUILD_PLUGIN "Build the JUCE plugin (needs JUCE and clap-juce-extensions)" ON)
option(CIRRUS_BUILD_TESTS "Build the unit tests" ON)
option(CIRRUS_BUILD_TOOLS "Build the offline tools (cirrus-cli)" ON)

include(cmake/Dependencies.cmake)

# Pure C++ DSP library. Must never depend on JUCE (ADR 0005).
add_subdirectory(core)

# Codec round trip (issue #22): AAC, Opus, Vorbis. Offline only, no JUCE.
if(CIRRUS_BUILD_TOOLS OR CIRRUS_BUILD_PLUGIN)
    add_subdirectory(codec)
    # Delivery report and platform targets (issue #23).
    add_subdirectory(delivery)
endif()

if(CIRRUS_BUILD_PLUGIN)
    add_subdirectory(plugin)
endif()

if(CIRRUS_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

if(CIRRUS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
