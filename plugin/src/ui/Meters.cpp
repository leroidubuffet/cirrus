#include "Meters.h"
#include "Theme.h"

#include <limits>

namespace cirrus::ui
{
namespace
{
    double toDb (float linear) { return linear > 0.0f ? 20.0 * std::log10 ((double) linear) : -200.0; }

    /** y for a level in dB, 0 dB at the top of the area. */
    float yFor (double db, juce::Rectangle<float> area, double floorDb)
    {
        const double t = juce::jlimit (0.0, 1.0, (db - floorDb) / -floorDb);
        return area.getBottom() - (float) t * area.getHeight();
    }
} // namespace

void PeakMeter::update (std::array<float, 2> peaks, double dt)
{
    bool moved = false;
    for (std::size_t c = 0; c < 2; ++c)
    {
        const double db = juce::jmax (floorDb, toDb (peaks[c]));
        const double fallen = juce::jmax (floorDb, level_[c] - fallDbPerSecond * dt);
        const double next = juce::jmax (db, fallen);
        holdAge_[c] += dt;
        double hold = hold_[c];
        if (db >= hold || holdAge_[c] > holdSeconds)
        {
            hold = db;
            holdAge_[c] = 0.0;
        }
        moved = moved || std::abs (next - level_[c]) > 0.05 || std::abs (hold - hold_[c]) > 0.01;
        level_[c] = next;
        hold_[c] = hold;
    }
    if (moved)
        repaint();
}

void PeakMeter::setMarker (double db)
{
    const bool same = std::isnan (db) ? std::isnan (marker_) : std::abs (db - marker_) < 1e-9;
    if (! same)
    {
        marker_ = db;
        repaint();
    }
}

void PeakMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (colour::muted);
    g.setFont (font (12.0f, true));
    g.drawText (label_, area.removeFromBottom (18.0f), juce::Justification::centred);
    area.removeFromBottom (4.0f);

    const float barWidth = (area.getWidth() - 4.0f) / 2.0f;
    for (std::size_t c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (area.getX() + (float) c * (barWidth + 4.0f), area.getY(), barWidth, area.getHeight());
        g.setColour (colour::raised);
        g.fillRoundedRectangle (bar, 2.0f);
        const float top = yFor (level_[c], bar, floorDb);
        const auto filled = bar.withTop (top);
        g.setGradientFill (juce::ColourGradient (colour::problem, bar.getX(), bar.getY(), colour::accent, bar.getX(), yFor (-12.0, bar, floorDb), false));
        g.fillRoundedRectangle (filled, 2.0f);
        if (hold_[c] > floorDb)
        {
            g.setColour (hold_[c] > -0.1 ? colour::problem : colour::text);
            g.fillRect (bar.getX(), yFor (hold_[c], bar, floorDb) - 1.0f, bar.getWidth(), 2.0f);
        }
    }
    if (std::isfinite (marker_))
    {
        const float y = yFor (marker_, area, floorDb);
        g.setColour (colour::warning);
        g.drawHorizontalLine ((int) y, area.getX() - 3.0f, area.getRight() + 3.0f);
    }
}

void ReductionMeter::update (double reductionDb, double dt)
{
    // Shows the most reduction at once, and recovers at 24 dB/s so short events stay visible.
    const double next = juce::jmin (0.0, juce::jmin (reductionDb, shown_ + 24.0 * dt));
    if (std::abs (next - shown_) > 0.05)
    {
        shown_ = next;
        repaint();
    }
}

void ReductionMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (colour::muted);
    g.setFont (font (12.0f, true));
    g.drawText ("GR", area.removeFromBottom (18.0f), juce::Justification::centred);
    area.removeFromBottom (4.0f);
    g.setColour (colour::raised);
    g.fillRoundedRectangle (area, 2.0f);
    const float depth = (float) juce::jlimit (0.0, 1.0, -shown_ / rangeDb) * area.getHeight();
    g.setColour (colour::warning);
    g.fillRoundedRectangle (area.withHeight (depth), 2.0f);
    g.setColour (colour::muted);
    g.setFont (font (10.0f));
    g.drawText (shown_ < -0.05 ? juce::String (shown_, 1) : "0", area.removeFromTop (14.0f), juce::Justification::centred);
}

Readouts::Readouts()
{
    for (int i = 0; i < 5; ++i)
        values_.add (number (-std::numeric_limits<double>::infinity()));
}

void Readouts::update (const Readings& r)
{
    juce::StringArray next { number (r.outShortTerm), number (r.outIntegrated), number (r.outTruePeak), number (r.inIntegrated),
                             number (r.inTruePeak) };
    if (next != values_)
    {
        values_ = next;
        repaint();
    }
}

void Readouts::paint (juce::Graphics& g)
{
    static const char* labels[] { "Short-term", "Integrated", "True peak", "Input integrated", "Input true peak" };
    static const char* units[] { "LUFS", "LUFS", "dBTP", "LUFS", "dBTP" };
    auto area = getLocalBounds();
    const int row = 22;
    for (int i = 0; i < values_.size(); ++i)
    {
        if (i == 3)
            area.removeFromTop (8);
        auto r = area.removeFromTop (row);
        const bool main = i < 3;
        g.setColour (colour::muted);
        g.setFont (font (12.0f));
        g.drawText (labels[i], r, juce::Justification::centredLeft);
        g.setFont (font (main ? 15.0f : 12.0f, main));
        g.setColour (main ? colour::text : colour::muted);
        g.drawText (values_[i] + " " + units[i], r, juce::Justification::centredRight);
    }
}
} // namespace cirrus::ui
