#include "WavetableTools.h"
#include <juce_dsp/juce_dsp.h>
#include "DSP/Core/MathApprox.h"
#include "HarmonicAnalysis.h"

namespace cortexia::wavetables
{
    static constexpr auto kSize = static_cast<size_t> (kWavetableSize);
    static constexpr float kPi = juce::MathConstants<float>::pi, kTwoPi = juce::MathConstants<float>::twoPi;

    static float peakOf (const std::vector<float>& v)
    {
        float peak = 0.0f;
        for (float x : v)
            peak = std::max (peak, std::abs (x));
        return peak;
    }

    Frame makeFrame (std::vector<float> samples)
    {
        samples.resize (kSize);
        return std::make_shared<const std::vector<float>> (std::move (samples));
    }

    Frames split (const std::vector<float>& all)
    {
        Frames frames;
        for (size_t start = 0; start < std::max<size_t> (all.size(), 1) && frames.size() < static_cast<size_t> (kWavetableFrames); start += kSize)
            frames.push_back (makeFrame ({ all.begin() + static_cast<std::ptrdiff_t> (std::min (start, all.size())),
                                           all.begin() + static_cast<std::ptrdiff_t> (std::min (start + kSize, all.size())) }));
        return frames;
    }

    std::vector<float> join (const Frames& frames)
    {
        std::vector<float> all;
        all.reserve (frames.size() * kSize);
        for (const auto& f : frames)
            all.insert (all.end(), f->begin(), f->end());
        return all;
    }

    Harmonics analyse (const std::vector<float>& frame)
    {
        juce::dsp::FFT fft (kWavetableOrder);
        std::vector<float> d (kSize * 2, 0.0f);
        std::copy_n (frame.begin(), std::min (frame.size(), kSize), d.begin());
        fft.performRealOnlyForwardTransform (d.data(), true);
        Harmonics h;
        for (size_t k = 1; k <= h.amps.size(); ++k)
        {
            const float re = d[2 * k], im = d[2 * k + 1];
            const float amp = std::sqrt (re * re + im * im) * 2.0f / static_cast<float> (kWavetableSize);
            h.amps[k - 1] = amp;
            h.phases[k - 1] = amp > 1.0e-6f ? std::atan2 (im, re) + kPi * 0.5f : 0.0f;      // rounding noise has no phase
        }
        return h;
    }

    std::vector<float> synthesise (const Harmonics& h)
    {
        juce::dsp::FFT fft (kWavetableOrder);
        std::vector<float> d (kSize * 2, 0.0f);
        for (size_t k = 1; k <= h.amps.size(); ++k)
        {
            const float amp = h.amps[k - 1] * static_cast<float> (kWavetableSize) * 0.5f, angle = h.phases[k - 1] - kPi * 0.5f;
            d[2 * k] = amp * std::cos (angle);
            d[2 * k + 1] = amp * std::sin (angle);
        }
        fft.performRealOnlyInverseTransform (d.data());
        d.resize (kSize);
        if (const float peak = peakOf (d); peak > 1.0f)
            for (auto& v : d)
                v /= peak;
        return d;
    }

    std::vector<float> makeShape (Shape shape)
    {
        std::vector<float> v (kSize);
        for (size_t i = 0; i < kSize; ++i)
        {
            const float t = static_cast<float> (i) / static_cast<float> (kWavetableSize);
            switch (shape)
            {
                case Shape::Triangle: v[i] = t < 0.25f ? 4.0f * t : t < 0.75f ? 2.0f - 4.0f * t : 4.0f * t - 4.0f; break;
                case Shape::Saw:      v[i] = t < 0.5f ? 2.0f * t : 2.0f * t - 2.0f; break;
                case Shape::Square:   v[i] = t < 0.5f ? 1.0f : -1.0f; break;
                case Shape::Pulse:    v[i] = t < 0.2f ? 1.0f : -1.0f; break;
                case Shape::Sine:
                case Shape::Count:    v[i] = std::sin (kTwoPi * t); break;
            }
        }
        return v;
    }

    std::vector<float> normalise (std::vector<float> v)
    {
        if (const float peak = peakOf (v); peak > 1.0e-5f)
            for (auto& x : v)
                x /= peak;
        return v;
    }

    std::vector<float> soften (const std::vector<float>& frame)
    {
        auto h = analyse (frame);
        for (size_t k = 0; k < h.amps.size(); ++k)
        {
            const float x = static_cast<float> (k) / 24.0f;
            h.amps[k] /= 1.0f + x * x;
        }
        return synthesise (h);
    }

    std::vector<float> invert (std::vector<float> v)
    {
        for (auto& x : v)
            x = -x;
        return v;
    }

    std::vector<float> alignToFundamental (const std::vector<float>& frame)
    {
        auto h = analyse (frame);
        if (h.amps[0] < 1.0e-4f)
            return frame;
        const float shift = h.phases[0];
        for (size_t k = 0; k < h.phases.size(); ++k)
            h.phases[k] = std::remainder (h.phases[k] - shift * static_cast<float> (k + 1), kTwoPi);
        return synthesise (h);
    }

    std::vector<float> morph (const std::vector<float>& a, const std::vector<float>& b, float amount)
    {
        const auto from = analyse (a), to = analyse (b);
        Harmonics h;
        for (size_t k = 0; k < h.amps.size(); ++k)
        {
            h.amps[k] = math::lerp (from.amps[k], to.amps[k], amount);
            // A harmonic that is missing at one end takes its phase from the other.
            const float p = from.amps[k] > 1.0e-4f ? from.phases[k] : to.phases[k], q = to.amps[k] > 1.0e-4f ? to.phases[k] : from.phases[k];
            h.phases[k] = p + std::remainder (q - p, kTwoPi) * amount;
        }
        return synthesise (h);
    }

    Frames spread (const Frames& frames, int count)
    {
        count = std::clamp (count, 1, kWavetableFrames);
        Frames result;
        for (int i = 0; i < count; ++i)
        {
            const float x = count > 1 ? static_cast<float> (i) * static_cast<float> (frames.size() - 1) / static_cast<float> (count - 1) : 0.0f;
            const auto below = static_cast<size_t> (x + 1.0e-4f);
            const float t = x - static_cast<float> (below);
            result.push_back (t < 2.0e-4f || below + 1 >= frames.size() ? frames[std::min (below, frames.size() - 1)]
                                                                          : makeFrame (morph (*frames[below], *frames[below + 1], t)));
        }
        return result;
    }

    std::vector<float> framesFromRecording (const float* x, int numSamples, double sampleRate, int maxFrames)
    {
        const auto spectrum = analyseHarmonics (x, numSamples, sampleRate);
        if (! spectrum.pitched || spectrum.count == 0)
            return {};
        const double period = sampleRate / static_cast<double> (spectrum.fundamental);

        // From where the note starts to where it has faded by 40 dB
        const int hop = std::max (1, static_cast<int> (period));
        std::vector<double> level;
        for (int start = 0; start + hop <= numSamples; start += hop)
        {
            double e = 0.0;
            for (int i = 0; i < hop; ++i)
                e += static_cast<double> (x[start + i]) * static_cast<double> (x[start + i]);
            level.push_back (e);
        }
        const double loud = level.empty() ? 0.0 : *std::max_element (level.begin(), level.end()) * 1.0e-4;
        const auto first = std::find_if (level.begin(), level.end(), [loud] (double e) { return e > loud; });
        const auto last = std::find_if (level.rbegin(), level.rend(), [loud] (double e) { return e > loud; });
        const double begin = static_cast<double> ((first - level.begin()) * hop);
        const double end = std::min (static_cast<double> ((level.rend() - last) * hop), numSamples - 2.2 * period - 4.0);
        const int cycles = static_cast<int> ((end - begin) / period);
        if (cycles < 2)
            return {};

        const auto at = [x] (double t)
        {
            const auto i = static_cast<int> (t);
            const float f = static_cast<float> (t - i);
            const float a = x[std::max (0, i - 1)], b = x[i], c = x[i + 1], d = x[i + 2];
            return b + 0.5f * f * (c - a + f * (2.0f * a - 5.0f * b + 4.0f * c - d + f * (3.0f * (b - c) + d - a)));
        };

        std::vector<float> all, cycle (kSize);
        const int count = std::clamp (std::min (cycles, maxFrames), 1, kWavetableFrames);
        for (int f = 0; f < count; ++f)
        {
            const double start = begin + (end - begin) * f / std::max (1, count - 1);
            // Follow vibrato and drift: the length nearby at which the wave repeats best
            double best = period, smallest = 1.0e30;
            for (int step = -20; step <= 20; ++step)
            {
                const double length = period * (1.0 + step * 0.002);
                double diff = 0.0;
                for (int i = 0; i < 96; ++i)
                {
                    const double t = start + period * i / 96.0;
                    const double e = static_cast<double> (at (t) - at (t + length));
                    diff += e * e;
                }
                if (diff < smallest)
                {
                    smallest = diff;
                    best = length;
                }
            }
            // The next cycle fades into this one, so the loop closes without a step
            for (size_t i = 0; i < kSize; ++i)
            {
                const double phase = static_cast<double> (i) / kWavetableSize;
                const float mix = static_cast<float> (phase);
                cycle[i] = at (start + best * (1.0 + phase)) * (1.0f - mix) + at (start + best * phase) * mix;
            }
            const auto frame = normalise (alignToFundamental (cycle));
            all.insert (all.end(), frame.begin(), frame.end());
        }
        return all;
    }
}
