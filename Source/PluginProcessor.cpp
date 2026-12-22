#include "PluginProcessor.h"
#include "PluginEditor.h"

CortexiaAudioProcessor::CortexiaAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", cortexia::params::createLayout()),
      presets (apvts, state),
      engine (rawParams, state)
{
    rawParams.attach (apvts);
    startTimerHz (10);
}

CortexiaAudioProcessor::~CortexiaAudioProcessor() { stopTimer(); }

// Host notification and freeing memory are both off limits in processBlock.
void CortexiaAudioProcessor::timerCallback()
{
    if (getLatencySamples() != engine.getLatencySamples())
        setLatencySamples (engine.getLatencySamples());
    state.wavetable.collectGarbage();
}

bool CortexiaAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void CortexiaAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.getLatencySamples());
}

void CortexiaAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    double bpm = 120.0;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
            bpm = pos->getBpm().orFallback (120.0);

    engine.process (buffer, midi, juce::jlimit (20.0, 999.0, bpm));
}

juce::AudioProcessorEditor* CortexiaAudioProcessor::createEditor() { return new CortexiaAudioProcessorEditor (*this); }

void CortexiaAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    copyXmlToBinary (*presets.createStateXml(), dest);
}

void CortexiaAudioProcessor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size))
        presets.restoreStateXml (*xml);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CortexiaAudioProcessor(); }
