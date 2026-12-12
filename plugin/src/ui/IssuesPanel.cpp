#include "IssuesPanel.h"
#include "Theme.h"

namespace cirrus::ui
{
class IssuesPanel::Row final : public juce::Component
{
public:
    Row (IssuesPanel& owner, const core::Issue& issue) : owner_ (owner) { set (issue); }

    /** Same issue, new numbers: keeps the buttons. Returns false if the buttons would change. */
    bool set (const core::Issue& issue)
    {
        if (initialised_ && ! sameRemedies (issue))
            return false;
        const bool first = ! initialised_;
        initialised_ = true;
        issue_ = issue;
        if (first)
        {
            for (const auto& r : issue.remedies)
            {
                if (! r.available)
                {
                    unavailable_ += (unavailable_.isEmpty() ? "" : ", ") + juce::String (r.label);
                    continue;
                }
                auto b = std::make_unique<juce::TextButton> (r.label);
                b->setTooltip ("Show the control");
                b->onClick = [this, r] { if (owner_.onFix) owner_.onFix (r); };
                addAndMakeVisible (*b);
                buttons_.push_back (std::move (b));
            }
            if (unavailable_.isNotEmpty())
                unavailable_ += ": coming in M2";
        }
        repaint();
        return true;
    }

    static constexpr int height = 92;

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat().reduced (0.0f, 4.0f);
        g.setColour (colour::raised);
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (severityColour (issue_.severity));
        g.fillRoundedRectangle (area.removeFromLeft (4.0f), 2.0f);

        auto text = getLocalBounds().reduced (16, 10);
        auto top = text.removeFromTop (20);
        g.setFont (font (11.0f, true));
        g.drawText (juce::String (core::severityName (issue_.severity)).toUpperCase(), top.removeFromRight (70), juce::Justification::centredRight);
        g.setColour (colour::text);
        g.setFont (font (15.0f, true));
        g.drawText (issue_.title, top, juce::Justification::centredLeft, true);
        g.setColour (colour::muted);
        g.setFont (font (12.0f));
        auto measured = juce::String (issue_.measured);
        measured = measured.substring (0, 1).toUpperCase() + measured.substring (1);
        g.drawText (measured + ". Limit: " + issue_.threshold + ".", text.removeFromTop (18), juce::Justification::centredLeft, true);
        if (unavailable_.isNotEmpty())
            g.drawText (unavailable_, text.removeFromBottom (26).withTrimmedLeft (buttonsWidth() + 8), juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (16, 10).removeFromBottom (26);
        for (auto& b : buttons_)
        {
            const int w = juce::GlyphArrangement::getStringWidthInt (juce::Font (font (13.0f)), b->getButtonText()) + 24;
            b->setBounds (area.removeFromLeft (w));
            area.removeFromLeft (8);
        }
    }

    const core::Issue& issue() const noexcept { return issue_; }
    juce::TextButton* button (std::size_t i) const { return i < buttons_.size() ? buttons_[i].get() : nullptr; }

private:
    bool sameRemedies (const core::Issue& other) const
    {
        if (other.remedies.size() != issue_.remedies.size())
            return false;
        for (std::size_t i = 0; i < other.remedies.size(); ++i)
            if (other.remedies[i].module != issue_.remedies[i].module || other.remedies[i].control != issue_.remedies[i].control
                || other.remedies[i].label != issue_.remedies[i].label)
                return false;
        return true;
    }

    int buttonsWidth() const
    {
        return buttons_.empty() ? 0 : buttons_.back()->getRight() - getLocalBounds().reduced (16, 10).getX();
    }

    IssuesPanel& owner_;
    bool initialised_ = false;
    core::Issue issue_;
    std::vector<std::unique_ptr<juce::TextButton>> buttons_;
    juce::String unavailable_;
};

IssuesPanel::IssuesPanel()
{
    viewport_.setViewedComponent (&list_, false);
    viewport_.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport_);
}

IssuesPanel::~IssuesPanel() = default;

void IssuesPanel::setIssues (std::vector<core::Issue> issues, const juce::String& emptyMessage, bool emptyIsGood)
{
    const bool emptyChanged = emptyMessage != empty_ || emptyIsGood != emptyIsGood_;
    empty_ = emptyMessage;
    emptyIsGood_ = emptyIsGood;

    // Keep a row while its issue stays in the same place: no flicker, buttons keep focus.
    bool rebuild = issues.size() != rows_.size();
    for (std::size_t i = 0; ! rebuild && i < issues.size(); ++i)
        rebuild = rows_[i]->issue().id != issues[i].id || ! rows_[i]->set (issues[i]);
    issues_ = std::move (issues);

    if (rebuild)
    {
        rows_.clear();
        for (const auto& issue : issues_)
        {
            rows_.push_back (std::make_unique<Row> (*this, issue));
            list_.addAndMakeVisible (*rows_.back());
        }
        resized();
    }
    if (rebuild || emptyChanged)
        repaint();
}

void IssuesPanel::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    g.setColour (colour::text);
    g.setFont (font (13.0f, true));
    auto header = area.removeFromTop (28);
    g.drawText ("ISSUES", header, juce::Justification::centredLeft);
    if (! issues_.empty())
    {
        g.setColour (colour::muted);
        g.setFont (font (12.0f));
        g.drawText (juce::String ((int) issues_.size()) + (issues_.size() == 1 ? " issue" : " issues"), header, juce::Justification::centredRight);
        return;
    }
    auto box = area.withHeight (56).toFloat();
    g.setColour (colour::raised);
    g.fillRoundedRectangle (box, 6.0f);
    g.setColour (emptyIsGood_ ? colour::ok : colour::muted);
    g.fillEllipse (box.getX() + 16.0f, box.getCentreY() - 4.0f, 8.0f, 8.0f);
    g.setColour (colour::text);
    g.setFont (font (14.0f));
    g.drawText (empty_, box.withTrimmedLeft (36.0f).toNearestInt(), juce::Justification::centredLeft, true);
}

void IssuesPanel::resized()
{
    auto area = getLocalBounds().withTrimmedTop (28);
    viewport_.setBounds (area);
    const int width = area.getWidth() - (rows_.size() * Row::height > (std::size_t) area.getHeight() ? viewport_.getScrollBarThickness() : 0);
    list_.setSize (width, (int) rows_.size() * Row::height);
    for (std::size_t i = 0; i < rows_.size(); ++i)
        rows_[i]->setBounds (0, (int) i * Row::height, width, Row::height);
}
} // namespace cirrus::ui
