#include "Parameters.h"

namespace cirrus::params
{
namespace
{
    using Float = juce::AudioParameterFloat;
    using Bool = juce::AudioParameterBool;
    using Choice = juce::AudioParameterChoice;
    using juce::ParameterID;

    // Version 1 for every parameter: the hint hosts use to keep automation stable.
    ParameterID id (const char* name) { return ParameterID { name, 1 }; }

    juce::AudioParameterFloatAttributes unit (const char* label)
    {
        return juce::AudioParameterFloatAttributes().withLabel (label);
    }

    juce::AudioParameterChoiceAttributes notAutomatable()
    {
        return juce::AudioParameterChoiceAttributes().withAutomatable (false);
    }
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;

    l.add (std::make_unique<Bool> (id (limiterOn), "Limiter", true));
    l.add (std::make_unique<Float> (id (ceiling), "Ceiling", juce::NormalisableRange<float> (-12.0f, 0.0f, 0.01f), -1.0f, unit ("dBTP")));
    l.add (std::make_unique<Float> (id (lookahead), "Lookahead", juce::NormalisableRange<float> (1.0f, 5.0f, 0.01f), 5.0f, unit ("ms")));
    l.add (std::make_unique<Float> (id (release), "Release", juce::NormalisableRange<float> (1.0f, 1000.0f, 0.1f, 0.4f), 40.0f, unit ("ms")));
    l.add (std::make_unique<Float> (id (adaptive), "Adaptive release", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f));

    l.add (std::make_unique<Bool> (id (clipperOn), "Clipper", false));
    l.add (std::make_unique<Float> (id (clipperDrive), "Clipper drive", juce::NormalisableRange<float> (0.0f, 12.0f, 0.01f), 0.0f, unit ("dB")));
    l.add (std::make_unique<Float> (id (clipperCeiling), "Clipper ceiling", juce::NormalisableRange<float> (-6.0f, 0.0f, 0.01f), -1.0f, unit ("dBFS")));
    l.add (std::make_unique<Float> (id (clipperKnee), "Clipper knee", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.3f));

    l.add (std::make_unique<Choice> (id (outputFormat), "Output format", formatChoices, 0));
    l.add (std::make_unique<Bool> (id (noiseShaping), "Noise shaping", false));

    l.add (std::make_unique<Choice> (id (listen), "Listen", listenChoices, 0, notAutomatable()));
    l.add (std::make_unique<Choice> (id (level), "Level", levelChoices, 0, notAutomatable()));
    l.add (std::make_unique<Choice> (id (platform), "Preview platform", platformChoices, 0, notAutomatable()));
    l.add (std::make_unique<Bool> (id (freeze), "Freeze level", false, juce::AudioParameterBoolAttributes().withAutomatable (false)));
    return l;
}
} // namespace cirrus::params
