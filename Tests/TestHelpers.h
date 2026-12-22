#pragma once
#include <juce_dsp/juce_dsp.h>
#include <functional>
#include "PluginProcessor.h"

namespace testing
{
    using namespace cortexia;

    inline void setParam (CortexiaAudioProcessor& p, int index, float value)
    {
        auto* param = p.apvts.getParameter (params::def (index).id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    }

    // One engine, wide-open filter, no FX or limiter: the plainest signal path.
    inline void makeNeutral (CortexiaAudioProcessor& p)
    {
        setParam (p, params::engB_enable, 0.0f);
        setParam (p, params::flt1_cutoff, 20000.0f);
        setParam (p, params::flt1_res, 0.0f);
        setParam (p, params::limiter_enable, 0.0f);
        setParam (p, params::env1_s, 1.0f);
    }

    struct TimedMessage { int sample; juce::MidiMessage message; };

    inline juce::AudioBuffer<float> render (CortexiaAudioProcessor& p, int numSamples, std::vector<TimedMessage> events,
                                            double sampleRate = 48000.0, int blockSize = 256,
                                            const std::function<void (int)>& onBlock = {})
    {
        p.setPlayConfigDetails (0, 2, sampleRate, blockSize);
        p.prepareToPlay (sampleRate, blockSize);
        juce::AudioBuffer<float> out (2, numSamples);
        for (int pos = 0; pos < numSamples; pos += blockSize)
        {
            if (onBlock)
                onBlock (pos);
            const int n = std::min (blockSize, numSamples - pos);
            juce::AudioBuffer<float> block (2, n);
            juce::MidiBuffer midi;
            for (auto& e : events)
                if (e.sample >= pos && e.sample < pos + n)
                    midi.addEvent (e.message, e.sample - pos);
            p.processBlock (block, midi);
            for (int c = 0; c < 2; ++c)
                out.copyFrom (c, pos, block, c, 0, n);
        }
        return out;
    }

    inline TimedMessage on (int sample, int note, float vel = 1.0f, int ch = 1) { return { sample, juce::MidiMessage::noteOn (ch, note, vel) }; }
    inline TimedMessage off (int sample, int note, int ch = 1) { return { sample, juce::MidiMessage::noteOff (ch, note) }; }

    inline bool allFinite (const juce::AudioBuffer<float>& b)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! math::isFinite (b.getSample (c, i)))
                    return false;
        return true;
    }

    // Amplitude of a sinusoid at exactly freq, from a Hann-windowed single-bin DFT.
    inline std::complex<double> toneAt (const float* x, int n, double freq, double sampleRate)
    {
        std::complex<double> acc;
        for (int i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / n);
            const double a = juce::MathConstants<double>::twoPi * freq * i / sampleRate;
            acc += w * static_cast<double> (x[i]) * std::complex<double> (std::cos (a), -std::sin (a));
        }
        return acc * (4.0 / n);
    }

    inline float maxStep (const float* x, int n)
    {
        float m = 0.0f;
        for (int i = 1; i < n; ++i)
            m = std::max (m, std::abs (x[i] - x[i - 1]));
        return m;
    }
}
