#include "PluginEditor.h"
#include "Parameters.h"
#include "PluginProcessor.h"

#include <cirrus/core/LoudnessMeter.h>
#include <cirrus/core/Version.h>
#include <cirrus/delivery/LiveIssues.h>

namespace cirrus
{
namespace
{
    double nowSeconds() { return juce::Time::getMillisecondCounterHiRes() / 1000.0; }

    constexpr int width = 1000, height = 660;
    constexpr int topBar = 56, controlsHeight = 206, gap = 12;

    const delivery::Target* destinationTarget (int index)
    {
        return index >= 0 && index < (int) std::size (params::platformIds) ? delivery::findTarget (params::platformIds[index]) : nullptr;
    }
} // namespace

/** Destination first (issue #25): before anything else, where the master is going. */
class CirrusEditor::Picker final : public juce::Component
{
public:
    explicit Picker (CirrusEditor& editor)
    {
        for (int i = 0; i < params::platformChoices.size(); ++i)
        {
            auto* b = buttons_.add (new juce::TextButton (params::platformChoices[i]));
            b->onClick = [&editor, i] { editor.chooseDestination (i); };
            addAndMakeVisible (b);
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (ui::colour::background.withAlpha (0.96f));
        auto area = getLocalBounds().reduced (40).withSizeKeepingCentre (560, 260);
        g.setColour (ui::colour::text);
        g.setFont (ui::font (26.0f, true));
        g.drawText ("Where is this master going?", area.removeFromTop (44), juce::Justification::centred);
        g.setColour (ui::colour::muted);
        g.setFont (ui::font (14.0f));
        g.drawFittedText ("Cirrus checks it against that platform's published limits and shows what to fix. "
                          "You can change it any time at the top.",
                          area.removeFromTop (48), juce::Justification::centred, 2);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (40).withSizeKeepingCentre (560, 260).withTrimmedTop (120).removeFromTop (56);
        const int w = 200;
        auto row = area.withSizeKeepingCentre (buttons_.size() * w + (buttons_.size() - 1) * 16, 56);
        for (auto* b : buttons_)
        {
            b->setBounds (row.removeFromLeft (w));
            row.removeFromLeft (16);
        }
    }

private:
    juce::OwnedArray<juce::TextButton> buttons_;
};

CirrusEditor::CirrusEditor (CirrusProcessor& p)
    : AudioProcessorEditor (p),
      processor_ (p),
      picker_ (std::make_unique<Picker> (*this)),
      vblank_ (this, [this] (double t) { frame (t); })
{
    setLookAndFeel (&lookAndFeel_);
    auto& apvts = p.parameters();

    // Top bar: the destination, always visible and changeable.
    destinationLabel_.setColour (juce::Label::textColourId, ui::colour::muted);
    addAndMakeVisible (destinationLabel_);
    for (int i = 0; i < params::platformChoices.size(); ++i)
    {
        auto* b = destinations_.add (new juce::TextButton (params::platformChoices[i]));
        b->setClickingTogglesState (false);
        b->onClick = [this, i] { chooseDestination (i); };
        addAndMakeVisible (b);
    }
    resetMeters_.setTooltip ("Start loudness, true peak and the translation checks again");
    resetMeters_.onClick = [this] { processor_.resetMeters(); };
    addAndMakeVisible (resetMeters_);

    for (auto* c : std::initializer_list<juce::Component*> { &inMeter_, &outMeter_, &reduction_, &readouts_, &issues_ })
        addAndMakeVisible (c);
    issues_.onFix = [this] (const core::Remedy& r) { applyRemedy (r); };

    // How the true peak is measured (issue #50): a glass box shows its own meter's method.
    truePeakInfoButton_.setTooltip ("How true peak is measured, and how far it can be off");
    truePeakInfoButton_.setTitle ("True-peak method");
    truePeakInfoButton_.onClick = [this] { showTruePeakMethod (! truePeakInfo_.isVisible()); };
    addAndMakeVisible (truePeakInfoButton_);
    truePeakInfo_.onClose = [this] { showTruePeakMethod (false); };
    addChildComponent (truePeakInfo_);

    // Chain controls, attached to the host parameters.
    auto slider = [this, &apvts] (juce::Slider& s, const char* id, const char* label, const std::string& control)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
        sliderAttachments_.add (new SliderAttachment (apvts, id, s));
        auto* l = labels_.add (new juce::Label ({}, label));
        l->setColour (juce::Label::textColourId, ui::colour::muted);
        l->setFont (ui::font (12.0f));
        l->attachToComponent (&s, true);
        addControl (control, s);
    };
    auto toggle = [this, &apvts] (juce::ToggleButton& b, const char* id, const std::string& control)
    {
        buttonAttachments_.add (new ButtonAttachment (apvts, id, b));
        addControl (control, b);
    };
    toggle (limiterOn_, params::limiterOn, "limiter.on");
    slider (ceiling_, params::ceiling, "Ceiling", "limiter.ceiling");
    slider (release_, params::release, "Release", "limiter.release");
    slider (lookahead_, params::lookahead, "Lookahead", "limiter.lookahead");
    slider (adaptive_, params::adaptive, "Adaptive", "limiter.adaptive");
    toggle (clipperOn_, params::clipperOn, "clipper.on");
    slider (drive_, params::clipperDrive, "Drive", "clipper.drive");
    slider (clipCeiling_, params::clipperCeiling, "Ceiling", "clipper.ceiling");
    slider (knee_, params::clipperKnee, "Knee", "clipper.knee");
    format_.addItemList (params::formatChoices, 1);
    formatAttachment_ = std::make_unique<ComboAttachment> (apvts, params::outputFormat, format_);
    addControl ("output.format", format_);
    toggle (noiseShaping_, params::noiseShaping, "output.noise_shaping");

    // Monitoring: not host parameters (issue #24). The platform preview follows the destination.
    const auto now = p.monitoring();
    listen_.addItemList (params::listenChoices, 1);
    listen_.setSelectedItemIndex (now.listen, juce::dontSendNotification);
    level_.addItemList (params::levelChoices, 1);
    level_.setSelectedItemIndex (now.level, juce::dontSendNotification);
    for (auto* box : { &listen_, &level_ })
        box->onChange = [this] { pushMonitoring(); };
    for (auto [button, on] : { std::pair { &freeze_, now.freeze }, std::pair { &mono_, now.mono } })
    {
        button->setToggleState (on, juce::dontSendNotification);
        button->onClick = [this] { pushMonitoring(); };
    }
    addControl ("monitor.listen", listen_);
    addControl ("monitor.level", level_);
    addControl ("monitor.platform", level_);  // the Platform preview choice of Level
    addControl ("monitor.freeze", freeze_);
    addControl ("monitor.mono", mono_);
    mono_.setTooltip ("Hear the fold-down: (L + R) / 2 on both sides");

    addChildComponent (*picker_);
    syncDestination();
    setSize (width, height);
    refreshIssues();
}

CirrusEditor::~CirrusEditor()
{
    setLookAndFeel (nullptr);
}

void CirrusEditor::addControl (const std::string& id, juce::Component& c)
{
    controls_[id] = &c;
    if (c.getParentComponent() == nullptr)
        addAndMakeVisible (c);
}

juce::Component* CirrusEditor::controlFor (const std::string& module, const std::string& control) const
{
    const auto it = controls_.find (module + "." + control);
    return it == controls_.end() ? nullptr : it->second;
}

bool CirrusEditor::destinationPickerVisible() const noexcept
{
    return picker_->isVisible();
}

void CirrusEditor::layoutTruePeakInfo()
{
    // Over the top of the Issues panel, as tall as its text.
    const auto area = issuesArea_.reduced (12);
    truePeakInfo_.setBounds (area.withHeight (std::min (area.getHeight(), truePeakInfo_.preferredHeight (area.getWidth()))));
}

void CirrusEditor::showTruePeakMethod (bool show)
{
    if (show)
    {
        // The figures depend on the rate; before the host prepares, describe 48 kHz.
        const double rate = processor_.getSampleRate() > 0.0 ? processor_.getSampleRate() : 48000.0;
        truePeakInfo_.setContent ("How true peak is measured", core::describe (core::truePeakMethod (rate)));
    }
    layoutTruePeakInfo();
    truePeakInfo_.setVisible (show);
    truePeakInfoButton_.setToggleState (show, juce::dontSendNotification);
    if (show)
    {
        truePeakInfo_.toFront (true);
        if (picker_->isVisible())
            picker_->toFront (false);
    }
}

void CirrusEditor::pushMonitoring()
{
    processor_.setMonitoring ({ listen_.getSelectedItemIndex(), level_.getSelectedItemIndex(), juce::jmax (0, processor_.destination()),
                                freeze_.getToggleState(), mono_.getToggleState() });
}

void CirrusEditor::chooseDestination (int index)
{
    processor_.chooseDestination (index);
    syncDestination();
    pushMonitoring();
    refreshIssues();
}

void CirrusEditor::syncDestination()
{
    const int d = processor_.destination();
    for (int i = 0; i < destinations_.size(); ++i)
        destinations_[i]->setToggleState (i == d, juce::dontSendNotification);
    picker_->setVisible (d < 0);
    if (d < 0)
        picker_->toFront (false);
}

void CirrusEditor::applyRemedy (const core::Remedy& r)
{
    // Remedies that are a switch are switched on: one click to hear or fix it.
    if (r.module == "monitor" && r.control == "mono")
        mono_.setToggleState (true, juce::dontSendNotification);
    else if (r.module == "monitor" && r.control == "platform")
        level_.setSelectedItemIndex (2, juce::dontSendNotification);
    else if (r.module == "limiter" && r.control == "on")
        limiterOn_.setToggleState (true, juce::sendNotificationSync);
    if (r.module == "monitor")
        pushMonitoring();

    if (auto* c = controlFor (r.module, r.control))
    {
        highlighted_ = c;
        highlightStart_ = nowSeconds();
        if (c->getWantsKeyboardFocus())
            c->grabKeyboardFocus();
        repaint();
    }
}

void CirrusEditor::frame (double t)
{
    if (! pacer_.shouldDraw (t, juce::Process::isForegroundProcess()))
        return;
    const double dt = lastFrame_ < 0.0 ? 0.0 : juce::jmin (0.25, t - lastFrame_);
    lastFrame_ = t;
    ++framesDrawn_;

    last_ = processor_.takeReadings();
    inMeter_.update (last_.inPeak, dt);
    outMeter_.update (last_.outPeak, dt);
    reduction_.update (last_.reductionDb, dt);
    readouts_.update (last_);
    if (const auto* target = destinationTarget (processor_.destination()))
        outMeter_.setMarker (delivery::applicableTruePeakLimit (*target, last_.outIntegrated));
    else
        outMeter_.setMarker (std::nan (""));

    if (lastIssues_ < 0.0 || t - lastIssues_ >= 0.25)
    {
        lastIssues_ = t;
        refreshIssues();
    }

    if (highlightStart_ >= 0.0)
    {
        if (nowSeconds() - highlightStart_ > highlightSeconds)
            highlightStart_ = -1.0;
        if (highlighted_ != nullptr)
            repaint (getLocalArea (highlighted_->getParentComponent(), highlighted_->getBounds()).expanded (8));
    }
}

void CirrusEditor::refreshIssues()
{
    const auto* target = destinationTarget (processor_.destination());
    if (target == nullptr)
    {
        issues_.setIssues ({}, "Choose a destination to check this master against.", false);
        return;
    }
    auto& apvts = processor_.parameters();
    delivery::LiveReading r;
    r.integratedLufs = last_.outIntegrated;
    r.truePeakDbtp = last_.outTruePeak;
    r.seconds = last_.seconds;
    r.limiterOn = apvts.getRawParameterValue (params::limiterOn)->load() > 0.5f;
    r.ceilingDbtp = apvts.getRawParameterValue (params::ceiling)->load();
    r.translation = last_.translation;
    const bool measured = std::isfinite (r.integratedLufs);
    issues_.setIssues (delivery::liveIssues (*target, r),
                       measured ? juce::String ("No issues for ") + target->name + " so far."
                                : juce::String ("Play the track: Cirrus checks it for ") + target->name + " as it plays.",
                       measured);
}

void CirrusEditor::paint (juce::Graphics& g)
{
    using namespace ui;
    g.fillAll (colour::background);

    auto top = getLocalBounds().removeFromTop (topBar).reduced (20, 0);
    g.setColour (colour::text);
    g.setFont (font (20.0f, true));
    g.drawText ("CIRRUS", top.removeFromLeft (100), juce::Justification::centredLeft);
    g.setColour (colour::muted);
    g.setFont (font (11.0f));
    // The full label, so a beta or dev build is never mistaken for a release (#26).
    if (core::channel() != core::Channel::stable)
        g.setColour (colour::warning);
    g.drawText (juce::String ("M1 ") + core::versionLabel(), top.removeFromLeft (200), juce::Justification::centredLeft);
    g.setColour (colour::line);
    g.drawHorizontalLine (topBar - 1, 0.0f, (float) getWidth());

    g.setColour (colour::panel);
    g.fillRoundedRectangle (meterArea_.toFloat(), 8.0f);
    g.fillRoundedRectangle (issuesArea_.toFloat(), 8.0f);
    static const char* names[] { "LIMITER", "CLIPPER", "OUTPUT", "MONITOR" };
    for (std::size_t i = 0; i < sections_.size(); ++i)
    {
        g.setColour (colour::panel);
        g.fillRoundedRectangle (sections_[i].toFloat(), 8.0f);
        g.setColour (colour::muted);
        g.setFont (font (11.0f, true));
        g.drawText (names[i], sections_[i].reduced (14, 8).removeFromTop (16), juce::Justification::centredLeft);
    }
}

void CirrusEditor::paintOverChildren (juce::Graphics& g)
{
    if (highlightStart_ < 0.0 || highlighted_ == nullptr)
        return;
    const double t = (nowSeconds() - highlightStart_) / highlightSeconds;
    const float pulse = (float) (0.5 + 0.5 * std::cos (t * juce::MathConstants<double>::twoPi * 2.0));
    const float alpha = (float) juce::jlimit (0.0, 1.0, 1.0 - t) * (0.4f + 0.6f * pulse);
    const auto r = getLocalArea (highlighted_->getParentComponent(), highlighted_->getBounds()).toFloat().expanded (4.0f);
    g.setColour (ui::colour::accent.withAlpha (alpha));
    g.drawRoundedRectangle (r, 5.0f, 2.0f);
}

void CirrusEditor::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (topBar).reduced (20, 12);
    resetMeters_.setBounds (top.removeFromRight (120));
    for (int i = destinations_.size(); --i >= 0;)
    {
        destinations_[i]->setBounds (top.removeFromRight (120));
        top.removeFromRight (6);
    }
    destinationLabel_.setBounds (top.removeFromRight (90));

    area.reduce (gap, gap);
    auto controls = area.removeFromBottom (controlsHeight);
    area.removeFromBottom (gap);
    picker_->setBounds (getLocalBounds().withTrimmedTop (topBar));

    meterArea_ = area.removeFromLeft (300);
    area.removeFromLeft (gap);
    issuesArea_ = area;
    issues_.setBounds (issuesArea_.reduced (16, 12));

    auto m = meterArea_.reduced (16, 14);
    auto bars = m.removeFromTop (m.getHeight() - 5 * 22 - 18);
    m.removeFromTop (10);
    readouts_.setBounds (m);
    // The info button sits on the output true-peak row (the third), after its label.
    truePeakInfoButton_.setBounds (m.getX() + 62, m.getY() + 2 * 22 + 2, 18, 18);
    layoutTruePeakInfo();
    const int barWidth = (bars.getWidth() - 2 * 20) * 2 / 5;
    inMeter_.setBounds (bars.removeFromLeft (barWidth));
    bars.removeFromLeft (20);
    outMeter_.setBounds (bars.removeFromLeft (barWidth));
    bars.removeFromLeft (20);
    reduction_.setBounds (bars);

    // Four sections across the bottom.
    const int sectionWidth = (controls.getWidth() - 3 * gap) / 4;
    for (std::size_t i = 0; i < sections_.size(); ++i)
    {
        sections_[i] = controls.removeFromLeft (sectionWidth);
        controls.removeFromLeft (gap);
    }
    auto rows = [this] (std::size_t section) { return sections_[section].reduced (14, 8).withTrimmedTop (22); };
    auto place = [] (juce::Rectangle<int>& r, juce::Component& c, int labelWidth)
    {
        c.setBounds (r.removeFromTop (26).withTrimmedLeft (labelWidth));
        r.removeFromTop (8);
    };

    auto limiter = rows (0);
    place (limiter, limiterOn_, 0);
    for (auto* s : { &ceiling_, &release_, &lookahead_, &adaptive_ })
        place (limiter, *s, 68);
    auto clipper = rows (1);
    place (clipper, clipperOn_, 0);
    for (auto* s : { &drive_, &clipCeiling_, &knee_ })
        place (clipper, *s, 68);
    auto output = rows (2);
    place (output, format_, 0);
    place (output, noiseShaping_, 0);
    auto monitor = rows (3);
    place (monitor, listen_, 0);
    place (monitor, level_, 0);
    auto row = monitor.removeFromTop (26);
    freeze_.setBounds (row.removeFromLeft (row.getWidth() / 2));
    mono_.setBounds (row);
}

} // namespace cirrus
