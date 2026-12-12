#pragma once

// Frame pacing for the editor (issue #25): draw on the display's vertical blank, at most
// 60 frames a second while the host is the foreground app and 15 when it is not.
// JUCE-free, so it is tested without a display.

namespace cirrus
{
class FramePacer
{
public:
    static constexpr double focusedFps = 60.0;
    static constexpr double unfocusedFps = 15.0;

    /** Called on every vertical blank with its time in seconds. True: draw this frame. */
    bool shouldDraw (double nowSeconds, bool focused) noexcept
    {
        const double interval = 1.0 / (focused ? focusedFps : unfocusedFps);
        if (next_ < 0.0 || nowSeconds >= next_ + interval)
        {
            next_ = nowSeconds + interval;  // first frame, or fell behind: start a new cadence
            return true;
        }
        // A blank close to the scheduled time counts: vertical blanks jitter by a fraction of
        // a millisecond, and a 60 Hz display must give 60 frames, not 30.
        if (nowSeconds < next_ - tolerance)
            return false;
        next_ += interval;
        return true;
    }

    void reset() noexcept { next_ = -1.0; }

private:
    static constexpr double tolerance = 0.002;
    double next_ = -1.0;
};
} // namespace cirrus
