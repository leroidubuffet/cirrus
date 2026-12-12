#include "PluginEditor.h"
#include "Parameters.h"
#include "PluginProcessor.h"

#include <cirrus/core/Version.h>

namespace cirrus
{

CirrusEditor::CirrusEditor (CirrusProcessor& p)
    : AudioProcessorEditor (p), processor_ (p)
{
    const auto now = p.monitoring();
    auto setUp = [this] (juce::ComboBox& box, juce::Label& label, const juce::StringArray& items, int selected)
    {
        box.addItemList (items, 1);
        box.setSelectedItemIndex (selected, juce::dontSendNotification);
        box.onChange = [this] { push(); };
        label.attachToComponent (&box, true);
        label.setColour (juce::Label::textColourId, juce::Colour (0xffa0a6ae));
        addAndMakeVisible (box);
    };
    setUp (listen_, listenLabel_, params::listenChoices, now.listen);
    setUp (level_, levelLabel_, params::levelChoices, now.level);
    setUp (platform_, platformLabel_, params::platformChoices, now.platform);
    for (auto [button, on] : { std::pair { &freeze_, now.freeze }, std::pair { &mono_, now.mono } })
    {
        button->setToggleState (on, juce::dontSendNotification);
        button->onClick = [this] { push(); };
        addAndMakeVisible (*button);
    }
    setSize (480, 300);
}

void CirrusEditor::push()
{
    processor_.setMonitoring ({ listen_.getSelectedItemIndex(), level_.getSelectedItemIndex(),
                                platform_.getSelectedItemIndex(), freeze_.getToggleState(), mono_.getToggleState() });
}

void CirrusEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff15171a));
    g.setColour (juce::Colour (0xffe8eaed));
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText ("CIRRUS", getLocalBounds().removeFromTop (56), juce::Justification::centred);
    g.setFont (juce::FontOptions (12.0f));
    g.setColour (juce::Colour (0xffa0a6ae));
    g.drawText (juce::String ("M1 build ") + core::versionString() + ". Chain controls are in the host's parameter view.",
                getLocalBounds().removeFromBottom (32), juce::Justification::centred);
}

void CirrusEditor::resized()
{
    auto area = getLocalBounds().reduced (24).withTrimmedTop (40).withTrimmedBottom (24).withTrimmedLeft (80);
    for (auto* box : { &listen_, &level_, &platform_ })
    {
        box->setBounds (area.removeFromTop (28));
        area.removeFromTop (12);
    }
    auto row = area.removeFromTop (28);
    freeze_.setBounds (row.removeFromLeft (row.getWidth() / 2));
    mono_.setBounds (row);
}

} // namespace cirrus
