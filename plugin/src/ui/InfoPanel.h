#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace cirrus::ui
{
/** A small panel that explains how something is measured (issue #50): a title, a few
    sentences and a close button. The editor lays it over the Issues panel. */
class InfoPanel final : public juce::Component
{
public:
    InfoPanel();

    void setContent (const juce::String& title, const juce::String& body);
    const juce::String& body() const noexcept { return body_; }
    /** The height that fits the title, the text and the close button at this width. */
    int preferredHeight (int width) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    std::function<void()> onClose;

private:
    juce::String title_, body_;
    juce::TextButton close_ { "Close" };
};
} // namespace cirrus::ui
