cmake_minimum_required(VERSION 3.22)

project(Cirrus VERSION 0.1.0 LANGUAGES C CXX)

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
