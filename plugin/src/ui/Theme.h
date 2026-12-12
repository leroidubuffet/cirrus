#pragma once

#include <cirrus/core/Issue.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace cirrus::ui
{
namespace colour
{
    inline const juce::Colour background { 0xff111316 };
    inline const juce::Colour panel { 0xff1a1d21 };
    inline const juce::Colour raised { 0xff23272c };
    inline const juce::Colour line { 0xff2e3338 };
    inline const juce::Colour text { 0xffe8eaed };
    inline const juce::Colour muted { 0xff9aa0a6 };
    inline const juce::Colour accent { 0xff6cb4ee };
    inline const juce::Colour ok { 0xff6fcf97 };
    inline const juce::Colour warning { 0xffe8b04a };
    inline const juce::Colour problem { 0xffe5646e };
    inline const juce::Colour info { 0xff8ab4f8 };
} // namespace colour

inline juce::Colour severityColour (core::Severity s)
{
    switch (s)
    {
        case core::Severity::problem: return colour::problem;
        case core::Severity::warning: return colour::warning;
        case core::Severity::info: return colour::info;
    }
    return colour::muted;
}

inline juce::FontOptions font (float size, bool bold = false)
{
    return juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain);
}

/** "-14.2" style, or a dash when there is nothing to show yet. */
inline juce::String number (double v, int decimals = 1)
{
    return std::isfinite (v) && v > -150.0 ? juce::String (v, decimals) : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93"));
}

class LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, colour::background);
        setColour (juce::Label::textColourId, colour::text);
        setColour (juce::Slider::backgroundColourId, colour::raised);
        setColour (juce::Slider::trackColourId, colour::accent);
        setColour (juce::Slider::thumbColourId, colour::text);
        setColour (juce::Slider::textBoxTextColourId, colour::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, colour::raised);
        setColour (juce::ComboBox::backgroundColourId, colour::raised);
        setColour (juce::ComboBox::outlineColourId, colour::line);
        setColour (juce::ComboBox::textColourId, colour::text);
        setColour (juce::ComboBox::arrowColourId, colour::muted);
        setColour (juce::PopupMenu::backgroundColourId, colour::raised);
        setColour (juce::PopupMenu::textColourId, colour::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, colour::accent.withAlpha (0.3f));
        setColour (juce::TextButton::buttonColourId, colour::raised);
        setColour (juce::TextButton::buttonOnColourId, colour::accent.withAlpha (0.35f));
        setColour (juce::TextButton::textColourOffId, colour::text);
        setColour (juce::TextButton::textColourOnId, colour::text);
        setColour (juce::ToggleButton::textColourId, colour::text);
        setColour (juce::ToggleButton::tickColourId, colour::accent);
        setColour (juce::ToggleButton::tickDisabledColourId, colour::muted);
        setColour (juce::ScrollBar::thumbColourId, colour::line);
        setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TextEditor::backgroundColourId, colour::raised);
        setColour (juce::TextEditor::outlineColourId, colour::line);
        setColour (juce::TextEditor::focusedOutlineColourId, colour::accent);
    }
};
} // namespace cirrus::ui
