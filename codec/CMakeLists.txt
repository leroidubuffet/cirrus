# Codec round trip (issue #22): encode and decode in memory, aligned to the input.
# Never on the audio thread (ADR 0003). No JUCE (ADR 0005).

add_library(cirrus_codec STATIC
    include/cirrus/codec/Codec.h
    include/cirrus/codec/Resampler.h
    src/Codec.cpp
    src/OpusCodec.cpp
    src/Resampler.cpp
    src/VorbisCodec.cpp)
add_library(cirrus::codec ALIAS cirrus_codec)

if(APPLE)
    target_sources(cirrus_codec PRIVATE src/AacAudioToolbox.cpp)
    target_link_libraries(cirrus_codec PRIVATE "-framework AudioToolbox" "-framework CoreFoundation")
elseif(WIN32)
    target_sources(cirrus_codec PRIVATE src/AacMediaFoundation.cpp)
    target_link_libraries(cirrus_codec PRIVATE mfplat mfuuid wmcodecdspuuid ole32)
else()
    target_sources(cirrus_codec PRIVATE src/AacUnavailable.cpp)
endif()

target_include_directories(cirrus_codec PUBLIC include)
target_link_libraries(cirrus_codec PRIVATE opus vorbis vorbisenc ogg)
target_compile_features(cirrus_codec PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(cirrus_codec PRIVATE /W4 /fp:precise)
else()
    target_compile_options(cirrus_codec PRIVATE -Wall -Wextra -Wpedantic -fno-fast-math)
endif()
