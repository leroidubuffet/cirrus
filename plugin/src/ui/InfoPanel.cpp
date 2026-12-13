#include "InfoPanel.h"

#include "Theme.h"

#include <cmath>

namespace cirrus::ui
{
InfoPanel::InfoPanel()
{
    setWantsKeyboardFocus (true);
    close_.onClick = [this]
    {
        if (onClose)
            onClose();
    };
    addAndMakeVisible (close_);
}

void InfoPanel::setContent (const juce::String& title, const juce::String& body)
{
    title_ = title;
    body_ = body;
    setTitle (title);
    setDescription (body);  // read by screen readers
    repaint();
}

namespace
{
    constexpr int padX = 18, padY = 14, titleHeight = 24, titleGap = 8, footer = 36;

    juce::AttributedString bodyText (const juce::String& body)
    {
        juce::AttributedString text;
        text.append (body, juce::Font (font (13.0f)), colour::text);
        text.setLineSpacing (4.0f);
        text.setWordWrap (juce::AttributedString::byWord);
        return text;
    }
} // namespace

int InfoPanel::preferredHeight (int width) const
{
    juce::TextLayout layout;
    layout.createLayout (bodyText (body_), (float) (width - 2 * padX));
    return 2 * padY + titleHeight + titleGap + (int) std::ceil (layout.getHeight()) + footer;
}

void InfoPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (colour::raised);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (colour::accent.withAlpha (0.6f));
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);

    auto area = getLocalBounds().reduced (padX, padY);
    g.setColour (colour::text);
    g.setFont (font (15.0f, true));
    g.drawText (title_, area.removeFromTop (titleHeight), juce::Justification::centredLeft);
    area.removeFromTop (titleGap);
    area.removeFromBottom (footer);
    bodyText (body_).draw (g, area.toFloat());
}

void InfoPanel::resized()
{
    close_.setBounds (getLocalBounds().reduced (padX, padY).removeFromBottom (26).removeFromRight (80));
}

bool InfoPanel::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && onClose)
    {
        onClose();
        return true;
    }
    return false;
}
} // namespace cirrus::ui
