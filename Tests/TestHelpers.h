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
        setParam (p, params::flt1_enable, 0.0f);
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

    // Loudest component that is not within 1.5% of a multiple of f0, relative to the loudest one that
    // is. Only looks between lo and hi Hz. Uses a Blackman-Harris window (-92 dB sidelobes).
    inline double inharmonicRatio (const float* x, double f0, double sampleRate, double lo, double hi)
    {
        constexpr int order = 14, size = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> d (size * 2, 0.0f);
        for (int i = 0; i < size; ++i)
        {
            const double a = juce::MathConstants<double>::twoPi * i / size;
            d[(size_t) i] = x[i] * (float) (0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2 * a) - 0.01168 * std::cos (3 * a));
        }
        fft.performFrequencyOnlyForwardTransform (d.data(), true);
        double in = 1.0e-12, outOf = 0.0;
        for (int b = (int) (lo * size / sampleRate); b < (int) (hi * size / sampleRate); ++b)
        {
            const double f = b * sampleRate / size;
            const double nearest = std::max (1.0, std::round (f / f0)) * f0;
            (std::abs (f - nearest) < std::max (0.015 * f0, 5.0 * sampleRate / size) ? in : outOf) =
                std::max (std::abs (f - nearest) < std::max (0.015 * f0, 5.0 * sampleRate / size) ? in : outOf, (double) d[(size_t) b]);
        }
        return outOf / in;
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

    // Bessel function of the first kind, from its integral over one half turn. Apple's standard
    // library has no std::cyl_bessel_j.
    inline double besselJ (int order, double x)
    {
        constexpr int steps = 256;
        double sum = 0.0;
        for (int i = 0; i < steps; ++i)
        {
            const double t = juce::MathConstants<double>::pi * (i + 0.5) / steps;
            sum += std::cos (order * t - x * std::sin (t));
        }
        return sum / steps;
    }
}
