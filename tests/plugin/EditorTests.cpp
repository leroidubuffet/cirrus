// The M1 editor (issue #25): frame pacing, readings handoff, destination first, and issues
// that lead to the controls that fix them.

#include "FramePacer.h"
#include "Parameters.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <cirrus/delivery/LiveIssues.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdlib>
#include <numbers>
#include <random>
#include <set>

using namespace cirrus;
using Catch::Approx;

namespace
{
/** Frames drawn in `seconds` of vertical blanks at `hz`, with a little timing jitter. */
int framesAt (double hz, bool focused, double seconds = 10.0)
{
    FramePacer pacer;
    std::mt19937 rng (3);
    std::uniform_real_distribution<double> jitter (-0.0005, 0.0005);
    int drawn = 0;
    for (int k = 0; k < (int) (seconds * hz); ++k)
        drawn += pacer.shouldDraw (1.0 + k / hz + jitter (rng), focused) ? 1 : 0;
    return drawn;
}

/** Plays `seconds` of 55 Hz bass and noise; with antiphase, the right bass is inverted. */
void play (CirrusProcessor& p, double seconds, bool antiphase, float gain)
{
    constexpr int block = 512;
    std::mt19937 rng (11);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    double phase = 0.0;
    for (int b = 0; b < (int) (seconds * 48000.0 / block); ++b)
    {
        for (int i = 0; i < block; ++i)
        {
            phase += 2.0 * std::numbers::pi * 55.0 / 48000.0;
            const float bass = (float) std::sin (phase);
            const float l = gain * (0.6f * bass + 0.2f * noise (rng));
            const float r = gain * ((antiphase ? -0.6f : 0.6f) * bass + 0.2f * noise (rng));
            buffer.setSample (0, i, l);
            buffer.setSample (1, i, r);
        }
        p.processBlock (buffer, midi);
    }
}

struct Fixture
{
    juce::ScopedJuceInitialiser_GUI gui;
    CirrusProcessor processor;
    Fixture()
    {
        processor.setPlayConfigDetails (2, 2, 48000.0, 512);
        processor.prepareToPlay (48000.0, 512);
    }
};
} // namespace

TEST_CASE ("Frames are paced to 60 per second in front and 15 behind", "[plugin][ui]")
{
    CHECK (framesAt (60.0, true) == 600);
    CHECK (framesAt (60.0, false) == 150);
    CHECK (framesAt (120.0, true) == 600);
    CHECK (framesAt (120.0, false) == 150);
    // 144 Hz cannot divide into 60: the pacer stays close without going over.
    const int at144 = framesAt (144.0, true);
    CHECK (at144 <= 600);
    CHECK (at144 >= 480);
    // A display slower than the target draws every blank.
    CHECK (framesAt (50.0, true) == 500);
}

TEST_CASE ("Readings reach the editor and the peak holds restart on each take", "[plugin][ui]")
{
    Fixture f;
    play (f.processor, 2.0, false, 0.5f);
    const auto r = f.processor.takeReadings();
    CHECK (r.seconds == Approx (2.0).margin (0.02));
    CHECK (r.outPeak[0] > 0.1f);
    CHECK (std::isfinite (r.outIntegrated));
    CHECK (r.translation.stereo);
    CHECK (f.processor.takeReadings().outPeak[0] <= 0.0f);  // taken: starts again

    f.processor.resetMeters();
    play (f.processor, 0.5, false, 0.5f);
    CHECK (f.processor.takeReadings().seconds == Approx (0.5).margin (0.02));
}

TEST_CASE ("The editor starts by asking where the master is going", "[plugin][ui]")
{
    Fixture f;
    REQUIRE (f.processor.destination() == -1);
    // A ceiling above every platform's limit is lowered when a destination is chosen.
    auto* ceiling = f.processor.parameters().getParameter (params::ceiling);
    ceiling->setValueNotifyingHost (ceiling->convertTo0to1 (0.0f));

    CirrusEditor editor (f.processor);
    CHECK (editor.destinationPickerVisible());
    editor.chooseDestination (0);
    CHECK_FALSE (editor.destinationPickerVisible());
    CHECK (f.processor.destination() == 0);
    CHECK (f.processor.parameters().getRawParameterValue (params::ceiling)->load() == Approx (-1.0f));
    CHECK (f.processor.monitoring().platform == 0);
}

TEST_CASE ("The destination is saved with the session", "[plugin][ui][state]")
{
    Fixture f;
    f.processor.chooseDestination (1);
    juce::MemoryBlock state;
    f.processor.getStateInformation (state);

    CirrusProcessor other;
    other.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (other.destination() == 1);
    CHECK (other.monitoring().platform == 1);

    // A session saved before the destination existed asks again.
    CirrusProcessor fresh;
    juce::MemoryBlock none;
    fresh.getStateInformation (none);
    other.setStateInformation (none.getData(), (int) none.getSize());
    CHECK (other.destination() == -1);
}

TEST_CASE ("Every issue's fix leads to a control in the editor", "[plugin][ui]")
{
    Fixture f;
    CirrusEditor editor (f.processor);

    // Every remedy any live issue can carry, for every destination, must have its control.
    std::vector<core::Issue> all;
    for (const char* id : params::platformIds)
    {
        const auto& t = *delivery::findTarget (id);
        delivery::LiveReading r;
        r.seconds = 60.0;
        r.translation = { true, 8.0, 12.0, -0.5, -20.0, 1.0, -0.2 };
        for (double lufs : { -30.0, -20.0, -14.0, -6.0 })
            for (bool limiter : { true, false })
            {
                r.integratedLufs = lufs;
                r.truePeakDbtp = limiter ? -6.0 : 0.5;
                r.limiterOn = limiter;
                r.ceilingDbtp = 0.0;
                for (auto& i : delivery::liveIssues (t, r))
                    all.push_back (i);
            }
    }
    std::set<std::string> seen;
    for (const auto& issue : all)
        for (const auto& remedy : issue.remedies)
        {
            seen.insert (issue.id);
            INFO (issue.id << " -> " << remedy.module << "." << remedy.control);
            if (remedy.available)
                CHECK (editor.controlFor (remedy.module, remedy.control) != nullptr);
            else
                CHECK (remedy.module == "imaging");  // Imaging arrives in M2 (#36)
        }
    for (const char* id : { "true_peak", "ceiling_above_limit", "turned_down", "quieter_than_others", "mono_fold_down", "low_end_phase", "stereo_width" })
    {
        INFO (id);
        CHECK (seen.count (id) == 1);
    }
}

TEST_CASE ("A fix button switches on monitoring remedies and shows the control", "[plugin][ui]")
{
    Fixture f;
    CirrusEditor editor (f.processor);
    editor.chooseDestination (0);

    editor.applyRemedy ({ "monitor", "mono", "Listen in mono", true });
    CHECK (f.processor.monitoring().mono);
    editor.applyRemedy ({ "monitor", "platform", "Hear it at Spotify's level", true });
    CHECK (f.processor.monitoring().level == 2);

    auto* on = f.processor.parameters().getParameter (params::limiterOn);
    on->setValueNotifyingHost (0.0f);
    editor.applyRemedy ({ "limiter", "on", "Turn the limiter on", true });
    CHECK (f.processor.parameters().getRawParameterValue (params::limiterOn)->load() > 0.5f);
}

TEST_CASE ("The Issues panel shows what the processor measured", "[plugin][ui]")
{
    Fixture f;
    CirrusEditor editor (f.processor);
    editor.chooseDestination (0);
    editor.frame (1.0);
    CHECK (editor.issuesPanel().issues().empty());

    // Loud, with the bass out of phase and the limiter off: problems, linked to their controls.
    f.processor.parameters().getParameter (params::limiterOn)->setValueNotifyingHost (0.0f);
    play (f.processor, 12.0, true, 1.5f);
    editor.frame (2.0);
    const auto& issues = editor.issuesPanel().issues();
    REQUIRE_FALSE (issues.empty());
    CHECK (issues.front().severity == core::Severity::problem);
    auto has = [&] (const char* id) { return std::any_of (issues.begin(), issues.end(), [&] (const core::Issue& i) { return i.id == id; }); };
    CHECK (has ("true_peak"));
    CHECK (has ("low_end_phase"));
    CHECK (has ("turned_down"));

    if (const char* path = std::getenv ("CIRRUS_UI_SNAPSHOT"))
    {
        juce::PNGImageFormat png;
        juce::File file (path);
        file.deleteFile();
        juce::FileOutputStream out (file);
        png.writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f), out);
    }
}

TEST_CASE ("The true-peak info panel shows the meter's method and error", "[plugin][ui][truepeak]")
{
    // Issue #50: the same description as the delivery report, at the session's rate.
    juce::ScopedJuceInitialiser_GUI gui;
    CirrusProcessor processor;
    processor.setPlayConfigDetails (2, 2, 44100.0, 512);
    processor.prepareToPlay (44100.0, 512);
    CirrusEditor editor (processor);

    CHECK_FALSE (editor.truePeakMethodVisible());
    editor.showTruePeakMethod (true);
    REQUIRE (editor.truePeakMethodVisible());
    const auto& body = editor.truePeakInfo().body();
    CHECK (body.toStdString() == core::describe (core::truePeakMethod (44100.0)));
    CHECK (body.contains ("19.8 kHz"));
    CHECK (body.contains ("0.56 dB low"));

    editor.showTruePeakMethod (false);
    CHECK_FALSE (editor.truePeakMethodVisible());
}
