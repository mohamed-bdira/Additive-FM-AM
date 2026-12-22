#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/SynthEngine.h"
#include "State/ParameterIDs.h"
#include "State/PatchHistory.h"
#include "State/PresetManager.h"
#include "State/Randomizer.h"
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
    double getTailLengthSeconds() const override;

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
    cortexia::PatchHistory history;
    cortexia::Randomizer randomizer;    // its locks belong to the plugin, not to the patch

    // Message thread. Plays a note from the typing keyboard; dropped if the queue is full.
    void playFromUi (const juce::MidiMessage&) noexcept;

    // Replaces Engine A's partials with the spectrum of Engine B's current sound: wavetable
    // position and warp included, using Engine A as the modulator just like a playing voice.
    void captureEngineB();

    // Rebuilds the sound of a recording from Engine A's partials, or makes it the shape
    // they morph to. message says what was heard.
    juce::Result importSpectrum (const juce::File&, bool asMorphTarget, juce::String& message);

    bool popVisuals (cortexia::VisualSnapshot& dest) noexcept { return engine.visuals.popLatest (dest); }
    void panic() noexcept { engine.panic(); }
    int getNumActiveVoices() const noexcept { return engine.getNumActiveVoices(); }
    int getArpStep() const noexcept { return engine.getArpStep(); }     // -1 while nothing runs

private:
    void timerCallback() override;

    cortexia::params::RawValues rawParams;

    // Megabytes of voices and delay lines, kept on the heap so that a processor can be created
    // on any thread's stack.
    const std::unique_ptr<cortexia::SynthEngine> engineStorage { std::make_unique<cortexia::SynthEngine> (rawParams, state) };
    cortexia::SynthEngine& engine { *engineStorage };

    juce::AudioProcessLoadMeasurer loadMeasurer;

    juce::AbstractFifo uiMidiFifo { 64 };
    std::array<std::array<std::uint8_t, 3>, 64> uiMidi {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CortexiaAudioProcessor)
};
