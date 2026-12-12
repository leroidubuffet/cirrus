#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace cirrus
{

class CirrusProcessor;

/** Interim editor until the M1 UI (issue #25): the monitoring controls (issue #24), which are
    not host parameters. The chain's own controls are in the host's parameter view. */
class CirrusEditor final : public juce::AudioProcessorEditor
{
public:
    explicit CirrusEditor (CirrusProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void push();

    CirrusProcessor& processor_;
    juce::ComboBox listen_, level_, platform_;
    juce::ToggleButton freeze_ { "Freeze level" }, mono_ { "Mono" };
    juce::Label listenLabel_ { {}, "Listen" }, levelLabel_ { {}, "Level" }, platformLabel_ { {}, "Platform" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CirrusEditor)
};

} // namespace cirrus
