// M1 gate (issue #30): an instance loads in under 200 ms. Hidden from the default run, as
// timings mean nothing in Debug or under a sanitizer; ctest runs it as plugin_load_time,
// labelled perf, in Release. docs/performance.md lists the budgets.

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>

using namespace cirrus;

namespace
{
constexpr double loadBudgetMs = 200.0;

double msSince (std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
}
} // namespace

TEST_CASE ("An instance loads in under 200 ms", "[.][perf][plugin]")
{
    juce::ScopedJuceInitialiser_GUI gui;  // the host's, not the instance's

    // A saved session with a destination, so the load restores real state.
    juce::MemoryBlock session;
    {
        CirrusProcessor p;
        p.chooseDestination (1);
        p.getStateInformation (session);
    }

    // The first instance in a process pays for fonts and static tables: it counts too.
    double worstProcessor = 0.0, worstEditor = 0.0, worstTotal = 0.0;
    for (int instance = 0; instance < 8; ++instance)
    {
        const auto start = std::chrono::steady_clock::now();
        CirrusProcessor processor;
        processor.setStateInformation (session.getData(), (int) session.getSize());
        // The highest rate the gate covers: the longest lines and rings to allocate.
        processor.setPlayConfigDetails (2, 2, 192000.0, 1024);
        processor.prepareToPlay (192000.0, 1024);
        const double processorMs = msSince (start);

        const auto editorStart = std::chrono::steady_clock::now();
        {
            CirrusEditor editor (processor);
            const auto frame = editor.createComponentSnapshot (editor.getLocalBounds());  // first frame
            REQUIRE (frame.isValid());
        }
        const double editorMs = msSince (editorStart);

        worstProcessor = std::max (worstProcessor, processorMs);
        worstEditor = std::max (worstEditor, editorMs);
        worstTotal = std::max (worstTotal, processorMs + editorMs);
        REQUIRE (processor.chainReady());
    }

    std::printf ("Instance load, worst of 8: processor %.1f ms, editor and first frame %.1f ms, total %.1f ms "
                 "(budget %.0f ms)\n",
                 worstProcessor, worstEditor, worstTotal, loadBudgetMs);
    CHECK (worstTotal < loadBudgetMs);
}
