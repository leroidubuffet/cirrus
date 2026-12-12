#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <cirrus/core/Version.h>

namespace cirrus
{

CirrusEditor::CirrusEditor (CirrusProcessor& p)
    : AudioProcessorEditor (p)
{
    setSize (480, 240);
}

void CirrusEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff15171a));
    g.setColour (juce::Colour (0xffe8eaed));
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("CIRRUS", getLocalBounds().withTrimmedBottom (40), juce::Justification::centred);
    g.setFont (juce::FontOptions (14.0f));
    g.setColour (juce::Colour (0xffa0a6ae));
    g.drawText (juce::String ("M1 build ") + core::versionString() + ": controls are in the host's parameter view",
                getLocalBounds().withTrimmedTop (60), juce::Justification::centred);
}

} // namespace cirrus
