#pragma once

// Stress signals for true-peak limiting (issues #20 and #28), shared by the unit tests and
// cirrus-cli truepeak-gate. In the spirit of reference/cirrus_ref/stress.py: each is 1 s of
// stereo, driven 6 to 25 dB over a -1 dBTP ceiling, faded in and out over 10 ms (an abrupt edge
// is itself a full-band event that no two meters read alike) and followed by 2048 samples of
// silence so a limiter's output is flushed.

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace cirrus::test
{
using Planar = std::vector<std::vector<float>>;

inline Planar framed (std::vector<float> l, std::vector<float> r, int rate)
{
    const int fade = rate / 100;
    for (auto* ch : { &l, &r })
    {
        for (int i = 0; i < fade; ++i)
        {
            const float w = (float) (0.5 - 0.5 * std::cos (std::numbers::pi * i / fade));
            (*ch)[(std::size_t) i] *= w;
            (*ch)[ch->size() - 1 - (std::size_t) i] *= w;
        }
        ch->resize (ch->size() + 2048, 0.0f);
    }
    return { l, r };
}

/** The stress suite, in a fixed order: name and signal. */
inline std::vector<std::pair<std::string, Planar>> stressSignals (int rate)
{
    std::vector<std::pair<std::string, Planar>> s;
    auto mono = [&] (const std::function<double (int)>& f)
    {
        std::vector<float> x ((std::size_t) rate);
        for (int i = 0; i < rate; ++i)
            x[(std::size_t) i] = (float) f (i);
        return framed (x, x, rate);
    };
    for (double f : { 997.0, 10000.0, 19000.0, 20000.0, 21500.0 })
        s.emplace_back ("sine " + std::to_string ((int) f) + " Hz",
                        mono ([=] (int i) { return 2.0 * std::sin (2.0 * std::numbers::pi * f * i / rate + 0.3); }));
    s.emplace_back ("quarter-rate pattern", mono ([] (int i) { return (i % 4) < 2 ? 2.0 : -2.0; }));
    for (double f : { 1000.0, 7000.0 })
        s.emplace_back ("square " + std::to_string ((int) f) + " Hz",
                        mono ([=] (int i) { return std::sin (2.0 * std::numbers::pi * f * i / rate + 0.1) >= 0.0 ? 2.0 : -2.0; }));
    s.emplace_back ("chirp to Nyquist", mono ([=] (int i)
    {
        const double t = (double) i / rate, top = 0.497 * rate;
        return 3.0 * std::sin (2.0 * std::numbers::pi * (20.0 * t + (top - 20.0) / 2.0 * t * t));
    }));

    std::mt19937 rng (11);
    std::normal_distribution<double> normal (0.0, 1.0);
    std::vector<float> l ((std::size_t) rate), r ((std::size_t) rate), cl ((std::size_t) rate), cr ((std::size_t) rate);
    for (int i = 0; i < rate; ++i)
    {
        l[(std::size_t) i] = (float) (4.0 * normal (rng));
        r[(std::size_t) i] = (float) (4.0 * normal (rng));
        cl[(std::size_t) i] = (float) (4.0 * std::clamp (normal (rng), -0.5, 0.5));
        cr[(std::size_t) i] = (float) (4.0 * std::clamp (normal (rng), -0.5, 0.5));
    }
    s.emplace_back ("white noise", framed (l, r, rate));
    s.emplace_back ("clipped noise", framed (cl, cr, rate));

    std::vector<float> imp ((std::size_t) rate, 0.0f), bursts ((std::size_t) rate, 0.0f);
    for (int i = 997; i < rate; i += 4801)
        imp[(std::size_t) i] = 4.0f;
    for (int k = 0; k < 10; ++k)
        for (int i = 0; i < rate / 250; ++i)
            bursts[(std::size_t) (k * rate / 10 + 37 * k + i)] = (float) (3.0 * std::sin (2.0 * std::numbers::pi * (19000.0 + 200.0 * k) * i / rate + k));
    s.emplace_back ("impulses", framed (imp, imp, rate));
    s.emplace_back ("HF tone bursts", framed (bursts, bursts, rate));
    return s;
}
} // namespace cirrus::test
