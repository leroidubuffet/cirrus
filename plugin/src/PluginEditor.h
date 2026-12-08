#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace cirrus
{

class CirrusProcessor;

/** Placeholder editor until the M1 UI spec exists. */
class CirrusEditor final : public juce::AudioProcessorEditor
{
public:
    explicit CirrusEditor (CirrusProcessor&);

    void paint (juce::Graphics&) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CirrusEditor)
};

} // namespace cirrus
