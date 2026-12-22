#include "PluginEditor.h"

CortexiaAudioProcessorEditor::CortexiaAudioProcessorEditor (CortexiaAudioProcessor& p)
    : AudioProcessorEditor (p), parameterList (p)
{
    addAndMakeVisible (parameterList);
    setSize (640, 720);
}

void CortexiaAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colours::black); }
void CortexiaAudioProcessorEditor::resized() { parameterList.setBounds (getLocalBounds()); }
