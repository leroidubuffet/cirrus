#pragma once

#include <vector>

namespace cirrus::codec
{
/** Offline sample-rate conversion between integer rates, for codecs that run at a fixed rate
    (Opus: 48 kHz). Rational polyphase with a Kaiser-windowed sinc, zero phase: output sample m
    sits exactly at input time m * from / to, so a round trip adds no delay.

    Passes up to 20 kHz (or 0.45 of the lower rate, if that is less) within 0.001 dB and
    attenuates from the lower Nyquist by at least 110 dB. Not for the audio thread. */
std::vector<float> resample (const std::vector<float>& x, int fromRate, int toRate);
} // namespace cirrus::codec
