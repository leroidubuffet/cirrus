add_library(cirrus_core STATIC
    src/Chain.cpp
    src/Clipper.cpp
    src/Compressor.cpp
    src/Crossover.cpp
    src/DelayLine.cpp
    src/Dither.cpp
    src/Fft.cpp
    src/Equalizer.cpp
    src/Limiter.cpp
    src/LinearPhaseCrossover.cpp
    src/LinearPhaseEqualizer.cpp
    src/PartitionedConvolution.cpp
    src/MultibandCompressor.cpp
    src/LoudnessMeter.cpp
    src/OversampledBlock.cpp
    src/Playback.cpp
    src/Issue.cpp
    src/Translation.cpp
    src/TruePeakLimiter.cpp
    src/Version.cpp
    src/WorkerPool.cpp
    include/cirrus/core/Chain.h
    include/cirrus/core/Clipper.h
    include/cirrus/core/Compressor.h
    include/cirrus/core/Crossover.h
    include/cirrus/core/DelayLine.h
    include/cirrus/core/Dither.h
    include/cirrus/core/Fft.h
    include/cirrus/core/Equalizer.h
    include/cirrus/core/Limiter.h
    include/cirrus/core/LinearPhaseCrossover.h
    include/cirrus/core/LinearPhaseEqualizer.h
    include/cirrus/core/PartitionedConvolution.h
    include/cirrus/core/MultibandCompressor.h
    include/cirrus/core/LoudnessMeter.h
    include/cirrus/core/OversampledBlock.h
    include/cirrus/core/Playback.h
    include/cirrus/core/Issue.h
    include/cirrus/core/Translation.h
    include/cirrus/core/TruePeakLimiter.h
    include/cirrus/core/Realtime.h
    include/cirrus/core/Version.h
    include/cirrus/core/WorkerPool.h)
add_library(cirrus::core ALIAS cirrus_core)

target_include_directories(cirrus_core PUBLIC include)
find_package(Threads REQUIRED)
target_link_libraries(cirrus_core PUBLIC Threads::Threads)
target_compile_features(cirrus_core PUBLIC cxx_std_20)
target_compile_definitions(cirrus_core PRIVATE
    CIRRUS_VERSION_STRING="${PROJECT_VERSION}"
    CIRRUS_VERSION_LABEL="${CIRRUS_VERSION_LABEL}")

# Bit-for-bit recall (ADR 0004): no fast-math on audio paths.
if(MSVC)
    target_compile_options(cirrus_core PRIVATE /W4 /fp:precise)
else()
    target_compile_options(cirrus_core PRIVATE -Wall -Wextra -Wpedantic -fno-fast-math)
endif()
