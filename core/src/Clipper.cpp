#include "cirrus/core/Clipper.h"

#include <algorithm>
#include <cmath>

namespace cirrus::core
{
namespace
{
    // Must match reference/cirrus_ref/clipper.py.
    constexpr double adaaEpsilon = 1e-6;
    constexpr double compensation[6] { 0.03744858822244519, -0.23638068418177016, 0.6989320963094838,
                                       0.6989320963094838,  -0.23638068418177016, 0.03744858822244519 };
} // namespace

void Clipper::prepare (int numChannels)
{
    channels_.assign ((std::size_t) std::max (numChannels, 0), ChannelState {});
    setSettings (settings_);
}

void Clipper::setSettings (const ClipperSettings& s) noexcept
{
    settings_.ceilingDb = std::clamp (s.ceilingDb, -60.0, 0.0);
    settings_.knee = std::clamp (s.knee, 0.0, 1.0);
    settings_.driveDb = std::clamp (s.driveDb, -24.0, 36.0);

    ceiling_ = std::pow (10.0, settings_.ceilingDb / 20.0);
    knee_ = settings_.knee;
    drive_ = std::pow (10.0, settings_.driveDb / 20.0);
    a_ = ceiling_ * (1.0 - knee_);
    b_ = a_ + 2.0 * ceiling_ * knee_;
    fAtB_ = b_ * b_ / 2.0 - (knee_ > 0.0 ? (2.0 * ceiling_ * knee_) * (2.0 * ceiling_ * knee_) * (2.0 * ceiling_ * knee_)
                                                / (12.0 * ceiling_ * knee_)
                                          : 0.0);
}

void Clipper::reset() noexcept
{
    for (auto& c : channels_)
        c = ChannelState {};
}

double Clipper::shape (double x) const noexcept
{
    const double ax = std::abs (x);
    double y;
    if (ax <= a_)
        y = ax;
    else if (ax < b_)
    {
        const double d = ax - a_;
        y = ax - d * d / (4.0 * ceiling_ * knee_);
    }
    else
        y = ceiling_;
    return x < 0.0 ? -y : y;
}

double Clipper::antiderivative (double x) const noexcept
{
    const double ax = std::abs (x);
    if (ax <= a_)
        return ax * ax / 2.0;
    if (ax < b_)
    {
        const double d = ax - a_;
        return ax * ax / 2.0 - d * d * d / (12.0 * ceiling_ * knee_);
    }
    return fAtB_ + ceiling_ * (ax - b_);
}

void Clipper::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    const int nch = std::min (numChannels, (int) channels_.size());
    for (int ch = 0; ch < nch; ++ch)
    {
        auto& st = channels_[(std::size_t) ch];
        float* io = channels[ch];
        for (int i = 0; i < numSamples; ++i)
        {
            // Drive, then the droop-compensation FIR.
            const double in = drive_ * (double) io[i];
            double x = compensation[0] * in;
            for (int k = 0; k < 5; ++k)
                x += compensation[k + 1] * st.fir[k];
            for (int k = 4; k > 0; --k)
                st.fir[k] = st.fir[k - 1];
            st.fir[0] = in;

            // First-order ADAA, with the midpoint fallback.
            const double dx = x - st.prev;
            double y = std::abs (dx) < adaaEpsilon ? shape (0.5 * (x + st.prev))
                                                   : (antiderivative (x) - antiderivative (st.prev)) / dx;
            st.prev = x;
            y = std::clamp (y, -ceiling_, ceiling_);
            io[i] = (float) y;
        }
    }
}
} // namespace cirrus::core
