#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/SynthEngine.h"
#include "State/ParameterIDs.h"
#include "State/PresetManager.h"
#include "State/SynthState.h"

class CortexiaAudioProcessor final : public juce::AudioProcessor,
                                     private juce::Timer
{
public:
    CortexiaAudioProcessor();
    ~CortexiaAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // Presets are browsed in the editor; hosts see one program.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return presets.getCurrentName(); }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    cortexia::SynthState state;
    cortexia::PresetManager presets;

    void panic() noexcept { engine.panic(); }
    int getNumActiveVoices() const noexcept { return engine.getNumActiveVoices(); }

private:
    void timerCallback() override;

    cortexia::params::RawValues rawParams;
    cortexia::SynthEngine engine;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CortexiaAudioProcessor)
};
