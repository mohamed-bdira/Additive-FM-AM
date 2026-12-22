#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class CortexiaAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit CortexiaAudioProcessorEditor (CortexiaAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::GenericAudioProcessorEditor parameterList;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CortexiaAudioProcessorEditor)
};
