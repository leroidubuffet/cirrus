#pragma once

#include "../Readings.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace cirrus::ui
{
/** Two peak bars (left, right) in dBFS with a falling bar and a held peak. */
class PeakMeter final : public juce::Component
{
public:
    explicit PeakMeter (juce::String label) : label_ (std::move (label)) {}

    /** Linear peaks since the last frame, and the seconds since then. Repaints if it moved. */
    void update (std::array<float, 2> peaks, double dt);
    /** A marker on the scale, e.g. the destination's true-peak limit. NaN for none. */
    void setMarker (double db);

    void paint (juce::Graphics&) override;

    static constexpr double floorDb = -60.0;
    static constexpr double fallDbPerSecond = 24.0;
    static constexpr double holdSeconds = 1.5;

private:
    juce::String label_;
    std::array<double, 2> level_ { floorDb, floorDb }, hold_ { floorDb, floorDb }, holdAge_ {};
    double marker_ = std::nan ("");
};

/** The limiter's gain reduction, drawn down from 0 dB. */
class ReductionMeter final : public juce::Component
{
public:
    void update (double reductionDb, double dt);
    void paint (juce::Graphics&) override;
    static constexpr double rangeDb = 12.0;

private:
    double shown_ = 0.0;
};

/** Loudness and true peak, as numbers: what the delivery limits are written in. */
class Readouts final : public juce::Component
{
public:
    Readouts();  // dashes until the first readings, so the rows and their labels show at once
    void update (const Readings&);
    void paint (juce::Graphics&) override;

private:
    juce::StringArray values_;
};
} // namespace cirrus::ui
