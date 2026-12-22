#include "cirrus/core/Equalizer.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <stdexcept>

namespace cirrus::core
{
namespace
{
    constexpr double maxPoleW = 0.9 * std::numbers::pi;  // eq.MAX_POLE_W

    /** The analogue prototype at s, normalised to the centre (eq.analog). */
    std::complex<double> analog (EqKind kind, std::complex<double> s, double a, double q) noexcept
    {
        const std::complex<double> one (1.0, 0.0);
        switch (kind)
        {
            case EqKind::bell: return (s * s + s * a / q + one) / (s * s + s / (a * q) + one);
            case EqKind::lowPass: return one / (s * s + s / q + one);
            case EqKind::highPass: return s * s / (s * s + s / q + one);
            case EqKind::lowShelf:
            case EqKind::highShelf: break;  // designed by shelf()
        }
        return one;
    }

    Biquad shelf (EqKind kind, double freq, double gainDb, double q, double sampleRate) noexcept
    {
        const double a = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * std::numbers::pi * freq / sampleRate;
        const double c = std::cos (w);
        const double r = 2.0 * std::sqrt (a) * std::sin (w) / (2.0 * q);
        double b0, b1, b2, d0, d1, d2;
        if (kind == EqKind::lowShelf)
        {
            b0 = a * ((a + 1.0) - (a - 1.0) * c + r);
            b1 = 2.0 * a * ((a - 1.0) - (a + 1.0) * c);
            b2 = a * ((a + 1.0) - (a - 1.0) * c - r);
            d0 = (a + 1.0) + (a - 1.0) * c + r;
            d1 = -2.0 * ((a - 1.0) + (a + 1.0) * c);
            d2 = (a + 1.0) + (a - 1.0) * c - r;
        }
        else
        {
            b0 = a * ((a + 1.0) + (a - 1.0) * c + r);
            b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * c);
            b2 = a * ((a + 1.0) + (a - 1.0) * c - r);
            d0 = (a + 1.0) - (a - 1.0) * c + r;
            d1 = 2.0 * ((a - 1.0) - (a + 1.0) * c);
            d2 = (a + 1.0) - (a - 1.0) * c - r;
        }
        return { b0 / d0, b1 / d0, b2 / d0, d1 / d0, d2 / d0 };
    }
} // namespace

Biquad Equalizer::design (EqKind kind, double freq, double gainDb, double q, double sampleRate) noexcept
{
    // eq.design, step for step.
    if (kind == EqKind::lowShelf || kind == EqKind::highShelf)
        return shelf (kind, freq, gainDb, q, sampleRate);
    if (kind == EqKind::bell && gainDb < 0.0)
    {
        const auto boost = design (kind, freq, -gainDb, q, sampleRate);
        return { 1.0 / boost.b0, boost.a1 / boost.b0, boost.a2 / boost.b0, boost.b1 / boost.b0, boost.b2 / boost.b0 };
    }
    const double a = std::pow (10.0, gainDb / 40.0);
    const double w0 = 2.0 * std::numbers::pi * freq / sampleRate;
    const double qp = kind == EqKind::bell ? a * q : q;
    const double wp = std::min (w0, maxPoleW);
    const double zeta = 1.0 / (2.0 * qp);
    const double a1 = zeta <= 1.0 ? -2.0 * std::exp (-zeta * wp) * std::cos (std::sqrt (1.0 - zeta * zeta) * wp)
                                  : -2.0 * std::exp (-zeta * wp) * std::cosh (std::sqrt (zeta * zeta - 1.0) * wp);
    const double a2 = std::exp (-2.0 * zeta * wp);

    const auto target = [&] (double w)
    {
        const double m = std::abs (analog (kind, std::complex<double> (0.0, w / w0), a, q));
        return m * m;
    };
    const double bigA0 = (1.0 + a1 + a2) * (1.0 + a1 + a2), bigA1 = (1.0 - a1 + a2) * (1.0 - a1 + a2), bigA2 = -4.0 * a2;

    if (kind == EqKind::highPass)
    {
        const double s = std::sin (w0 / 2.0);
        const double p1 = s * s, p0 = 1.0 - p1;
        const double den = std::sqrt (bigA0 * p0 + bigA1 * p1 + bigA2 * 4.0 * p0 * p1);
        const double g = std::sqrt (target (w0)) * den / (4.0 * p1);
        return { g, -2.0 * g, g, a1, a2 };
    }

    const double bigB0 = target (0.0) * bigA0;
    const double bigB1 = target (std::numbers::pi) * bigA1;
    const double wm = std::min (w0, std::numbers::pi / 2.0);
    const double sm = std::sin (wm / 2.0);
    const double p1 = sm * sm, p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;
    double bigB2 = (target (wm) * (bigA0 * p0 + bigA1 * p1 + bigA2 * p2) - bigB0 * p0 - bigB1 * p1) / p2;

    const double r0 = std::sqrt (bigB0), r1 = std::sqrt (bigB1);
    const double w = (r0 + r1) / 2.0;
    bigB2 = std::max (bigB2, -w * w);
    const double b0 = (w + std::sqrt (w * w + bigB2)) / 2.0;
    return { b0, (r0 - r1) / 2.0, -bigB2 / (4.0 * b0), a1, a2 };
}

void Equalizer::prepare (double sampleRate, int numChannels, EqPhase phase, DesignMode mode)
{
    if (! (sampleRate > 0.0))
        throw std::invalid_argument ("Equalizer: sample rate must be positive");
    if (numChannels < 1 || numChannels > 2)
        throw std::invalid_argument ("Equalizer: mono or stereo only");
    sampleRate_ = sampleRate;
    numChannels_ = numChannels;
    phase_ = phase;
    if (phase == EqPhase::linear)
    {
        linear_.prepare (sampleRate, numChannels, mode);
        badRing_.assign ((std::size_t) linear_.latencySamples(), 0);
    }
    for (auto& b : bands_)
        b.state.assign ((std::size_t) numChannels, {});
    work_.assign ((std::size_t) numChannels * chunk, 0.0);
    mid_.assign ((std::size_t) chunk, 0.0);
    side_.assign ((std::size_t) chunk, 0.0);
    // Minimum phase steps every updateInterval samples, linear phase once per block.
    const int step = phase == EqPhase::linear ? linear_.blockSize() : updateInterval;
    rampSteps_ = std::max (1, (int) std::lround (rampMs * sampleRate / 1000.0 / step));
    setSettings (settings_);
    reset();
}

Equalizer::Params Equalizer::targetFor (const EqBand& band) const noexcept
{
    return { band.freqHz, hasGain (band.kind) && band.enabled ? band.gainDb : 0.0, band.q };
}

void Equalizer::setSettings (const EqSettings& s) noexcept
{
    const double top = std::min (20000.0, 0.49 * sampleRate_);
    for (std::size_t i = 0; i < bands_.size(); ++i)
    {
        EqBand band = s.bands[i];
        band.freqHz = std::clamp (band.freqHz, 20.0, top);
        band.gainDb = std::clamp (band.gainDb, -24.0, 24.0);
        band.q = std::clamp (band.q, 0.1, 18.0);
        const EqBand old = settings_.bands[i];
        settings_.bands[i] = band;

        auto& b = bands_[i];
        const Params previous = b.target;
        b.target = targetFor (band);
        const bool retarget = b.target.freq != previous.freq || b.target.gain != previous.gain || b.target.q != previous.q;
        const bool snap = band.kind != old.kind || band.placement != old.placement
                          || (! hasGain (band.kind) && band.enabled != old.enabled);
        if (snap)
        {
            b.current = b.target;
            b.rampLeft = 0;
            for (auto& st : b.state)
                st = {};
            b.section = design (band.kind, b.current.freq, b.current.gain, b.current.q, sampleRate_);
        }
        else if (retarget && (b.current.freq != b.target.freq || b.current.gain != b.target.gain || b.current.q != b.target.q))
        {
            // Only a new target restarts the glide; the same settings again leave it running.
            b.ratio.freq = std::pow (b.target.freq / b.current.freq, 1.0 / rampSteps_);
            b.ratio.q = std::pow (b.target.q / b.current.q, 1.0 / rampSteps_);
            b.ratio.gain = (b.target.gain - b.current.gain) / rampSteps_;
            b.rampLeft = rampSteps_;
        }
        const bool wasActive = b.active;
        b.active = hasGain (band.kind) ? (b.current.gain != 0.0 || b.target.gain != 0.0) : band.enabled;
        if (b.active && ! wasActive)
            for (auto& st : b.state)
                st = {};
        if (snap || b.active != wasActive)
            dirty_ = true;  // linear phase designs again at the next block; glides step there
    }
}

LinearPhaseEqualizer::Bands Equalizer::linearBands() const noexcept
{
    LinearPhaseEqualizer::Bands out;
    for (std::size_t i = 0; i < bands_.size(); ++i)
    {
        const auto& b = bands_[i];
        out[i] = { b.active, settings_.bands[i].kind, settings_.bands[i].placement, b.current.freq, b.current.gain, b.current.q };
    }
    return out;
}

bool Equalizer::stepGlides (bool designSections) noexcept
{
    bool changed = false;
    for (std::size_t i = 0; i < bands_.size(); ++i)
    {
        auto& b = bands_[i];
        if (b.rampLeft == 0)
            continue;
        changed = true;
        const auto kind = settings_.bands[i].kind;
        if (--b.rampLeft == 0)
            b.current = b.target;
        else
            b.current = { b.current.freq * b.ratio.freq, b.current.gain + b.ratio.gain, b.current.q * b.ratio.q };
        if (designSections)
            b.section = design (kind, b.current.freq, b.current.gain, b.current.q, sampleRate_);
        if (b.rampLeft == 0 && hasGain (kind) && b.current.gain == 0.0)
        {
            b.active = false;  // glided to 0 dB: skip it from now on
            for (auto& st : b.state)
                st = {};
        }
    }
    return changed;
}

void Equalizer::reset() noexcept
{
    for (std::size_t i = 0; i < bands_.size(); ++i)
    {
        auto& b = bands_[i];
        const auto& band = settings_.bands[i];
        b.current = b.target = targetFor (band);
        b.rampLeft = 0;
        b.active = hasGain (band.kind) ? b.current.gain != 0.0 : band.enabled;
        b.section = design (band.kind, b.current.freq, b.current.gain, b.current.q, sampleRate_);
        for (auto& st : b.state)
            st = {};
    }
    untilUpdate_ = 0;
    dirty_ = false;
    if (phase_ == EqPhase::linear)
    {
        linear_.reset (linearBands());
        linearPos_ = badPos_ = 0;
        std::fill (badRing_.begin(), badRing_.end(), 0);
    }
}

void Equalizer::runBand (BandState& b, const EqBand& band, int nch, int offset, int n) noexcept
{
    if (! b.active)
        return;
    const auto& sec = b.section;
    const auto filter = [&] (double* x, Biquad::State& st)
    {
        for (int i = 0; i < n; ++i)
            x[i] = sec.run (x[i], st);
    };
    double* left = work_.data() + offset;
    double* right = nch > 1 ? work_.data() + chunk + offset : nullptr;
    switch (band.placement)
    {
        case EqPlacement::stereo:
            for (int ch = 0; ch < nch; ++ch)
                filter (work_.data() + (std::size_t) ch * chunk + offset, b.state[(std::size_t) ch]);
            break;
        case EqPlacement::left:
            filter (left, b.state[0]);
            break;
        case EqPlacement::right:
            if (right != nullptr)
                filter (right, b.state[1]);
            break;
        case EqPlacement::mid:
        case EqPlacement::side:
            if (right == nullptr)
            {
                if (band.placement == EqPlacement::mid)
                    filter (left, b.state[0]);
                break;
            }
            for (int i = 0; i < n; ++i)
            {
                mid_[(std::size_t) i] = (left[i] + right[i]) * 0.5;
                side_[(std::size_t) i] = (left[i] - right[i]) * 0.5;
            }
            filter (band.placement == EqPlacement::mid ? mid_.data() : side_.data(), b.state[0]);
            for (int i = 0; i < n; ++i)
            {
                left[i] = mid_[(std::size_t) i] + side_[(std::size_t) i];
                right[i] = mid_[(std::size_t) i] - side_[(std::size_t) i];
            }
            break;
    }
}

void Equalizer::processLinear (float* const* channels, int nch, int numSamples) noexcept
{
    const int p = linear_.blockSize();
    const int ring = (int) badRing_.size();
    for (int start = 0; start < numSamples;)
    {
        const int n = std::min (numSamples - start, p - linearPos_);
        const double* out[2] { linear_.output (0), linear_.output (numChannels_ - 1) };
        for (int i = start; i < start + n; ++i)
        {
            const int at = linearPos_ + i - start;
            bool finite = true;
            for (int ch = 0; ch < nch; ++ch)
                finite = finite && std::isfinite (channels[ch][i]);
            for (int ch = 0; ch < numChannels_; ++ch)
                linear_.input (ch)[at] = finite && ch < nch ? (double) channels[ch][i] : 0.0;
            // A non-finite frame went in as silence; its place in the output, the latency
            // later, is muted.
            const bool mute = badRing_[(std::size_t) badPos_] != 0;
            badRing_[(std::size_t) badPos_] = (unsigned char) ! finite;
            badPos_ = (badPos_ + 1) % ring;
            for (int ch = 0; ch < nch; ++ch)
                channels[ch][i] = mute ? 0.0f : (float) out[ch][at];
        }
        start += n;
        linearPos_ += n;
        if (linearPos_ < p)
        {
            linear_.work (linearPos_);  // the previous block's convolution, a slice at a time
            continue;
        }
        const bool changed = stepGlides (false) || dirty_;
        dirty_ = false;
        linear_.endBlock (linearBands(), changed);
        linearPos_ = 0;
    }
}

void Equalizer::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    const int nch = std::min (numChannels, numChannels_);
    if (phase_ == EqPhase::linear)
    {
        processLinear (channels, nch, numSamples);
        return;
    }
    for (int start = 0; start < numSamples; start += chunk)
    {
        const int len = std::min (chunk, numSamples - start);
        // A frame with a non-finite sample becomes silence, and is output as 0.
        for (int i = 0; i < len; ++i)
        {
            bool finite = true;
            for (int ch = 0; ch < nch; ++ch)
                finite = finite && std::isfinite (channels[ch][start + i]);
            bad_[(std::size_t) i] = (unsigned char) ! finite;
            for (int ch = 0; ch < nch; ++ch)
                work_[(std::size_t) (ch * chunk + i)] = finite ? (double) channels[ch][start + i] : 0.0;
        }

        for (int offset = 0; offset < len;)
        {
            if (untilUpdate_ == 0)
            {
                stepGlides (true);
                untilUpdate_ = updateInterval;
            }
            const int n = std::min (len - offset, untilUpdate_);
            untilUpdate_ -= n;
            for (std::size_t i = 0; i < bands_.size(); ++i)
                runBand (bands_[i], settings_.bands[i], nch, offset, n);
            offset += n;
        }

        for (int ch = 0; ch < nch; ++ch)
            for (int i = 0; i < len; ++i)
                channels[ch][start + i] = bad_[(std::size_t) i] ? 0.0f : (float) work_[(std::size_t) (ch * chunk + i)];
    }
}
} // namespace cirrus::core
