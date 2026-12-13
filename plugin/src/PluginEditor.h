#pragma once

#include "FramePacer.h"
#include "Readings.h"
#include "ui/InfoPanel.h"
#include "ui/IssuesPanel.h"
#include "ui/Meters.h"
#include "ui/Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <memory>
#include <string>

namespace cirrus
{

class CirrusProcessor;

/** The M1 editor (issue #25, spec in docs/ui/m1-ui-spec.md): destination first, meters,
    the Issues panel, and the chain and monitoring controls. Each issue's fix buttons lead
    to the control that addresses it. Drawn on the display's vertical blank, at most 60
    frames a second with the host in front and 15 behind (FramePacer). */
class CirrusEditor final : public juce::AudioProcessorEditor
{
public:
    explicit CirrusEditor (CirrusProcessor&);
    ~CirrusEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    /** The component for a remedy's module and control, or nullptr if there is none. */
    juce::Component* controlFor (const std::string& module, const std::string& control) const;
    /** What a fix button does: monitoring remedies switch on, then the control is shown. */
    void applyRemedy (const core::Remedy&);
    /** One frame's work: readings in, meters and (four times a second) issues out. */
    void frame (double nowSeconds);
    void refreshIssues();
    const ui::IssuesPanel& issuesPanel() const noexcept { return issues_; }
    bool destinationPickerVisible() const noexcept;
    /** The true-peak info panel (issue #50): how the meter works and how far it can be off. */
    void showTruePeakMethod (bool show);
    bool truePeakMethodVisible() const noexcept { return truePeakInfo_.isVisible(); }
    const ui::InfoPanel& truePeakInfo() const noexcept { return truePeakInfo_; }
    void chooseDestination (int index);
    int framesDrawn() const noexcept { return framesDrawn_; }

private:
    class Picker;

    void pushMonitoring();
    void addControl (const std::string& id, juce::Component&);
    void syncDestination();
    void layoutTruePeakInfo();

    CirrusProcessor& processor_;
    ui::LookAndFeel lookAndFeel_;
    juce::TooltipWindow tooltips_ { this };

    // Top bar
    juce::Label destinationLabel_ { {}, "Destination" };
    juce::OwnedArray<juce::TextButton> destinations_;
    juce::TextButton resetMeters_ { "Reset meters" };

    // Meters and issues
    ui::PeakMeter inMeter_ { "IN" }, outMeter_ { "OUT" };
    ui::ReductionMeter reduction_;
    ui::Readouts readouts_;
    ui::IssuesPanel issues_;
    juce::TextButton truePeakInfoButton_ { "i" };
    ui::InfoPanel truePeakInfo_;
    Readings last_;

    // Controls
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    juce::ToggleButton limiterOn_ { "Limiter" }, clipperOn_ { "Clipper" }, noiseShaping_ { "Noise shaping" };
    juce::Slider ceiling_, release_, lookahead_, adaptive_, drive_, clipCeiling_, knee_;
    juce::ComboBox format_, listen_, level_;
    juce::ToggleButton freeze_ { "Freeze level" }, mono_ { "Mono" };
    juce::OwnedArray<juce::Label> labels_;
    juce::OwnedArray<SliderAttachment> sliderAttachments_;
    juce::OwnedArray<ButtonAttachment> buttonAttachments_;
    std::unique_ptr<ComboAttachment> formatAttachment_;
    std::map<std::string, juce::Component*> controls_;

    std::unique_ptr<Picker> picker_;
    juce::Rectangle<int> meterArea_, issuesArea_;
    std::array<juce::Rectangle<int>, 4> sections_;

    // Linking an issue to its control: the control pulses for a moment.
    juce::Component::SafePointer<juce::Component> highlighted_;
    double highlightStart_ = -1.0;
    static constexpr double highlightSeconds = 1.6;

    FramePacer pacer_;
    double lastFrame_ = -1.0, lastIssues_ = -1.0;
    int framesDrawn_ = 0;
    juce::VBlankAttachment vblank_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CirrusEditor)
};

} // namespace cirrus
