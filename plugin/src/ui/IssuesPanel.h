#pragma once

#include <cirrus/core/Issue.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace cirrus::ui
{
/** The Issues panel (issue #25): plain-language issues, worst first, each with buttons that
    take the user to the control that addresses it. */
class IssuesPanel final : public juce::Component
{
public:
    IssuesPanel();
    ~IssuesPanel() override;

    /** Called with the remedy when a fix button is pressed. */
    std::function<void (const core::Remedy&)> onFix;

    /** What to show when there are no issues, e.g. "Play the track to check it". */
    void setIssues (std::vector<core::Issue> issues, const juce::String& emptyMessage, bool emptyIsGood);
    const std::vector<core::Issue>& issues() const noexcept { return issues_; }

    void paint (juce::Graphics&) override;
    void resized() override;

    class Row;

private:
    std::vector<core::Issue> issues_;
    juce::String empty_;
    bool emptyIsGood_ = false;
    juce::Viewport viewport_;
    juce::Component list_;
    std::vector<std::unique_ptr<Row>> rows_;
};
} // namespace cirrus::ui
