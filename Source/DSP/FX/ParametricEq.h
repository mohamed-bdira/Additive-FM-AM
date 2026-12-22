#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <juce_core/juce_core.h>

namespace cortexia
{
    // Low shelf, two bells and a high shelf, as trapezoidal state variable filters (after Andrew
    // Simper). Their state stays valid while the settings move, and the coefficients glide across each
    // sub-block, so sweeping or modulating a band is smooth.
    class ParametricEq
    {
    public:
        static constexpr int kNumBands = 4;
        static constexpr float kShelfQ = 0.70710678f;

        struct Band { float hz = 1000.0f, gainDb = 0.0f, q = kShelfQ; };
        using Settings = std::array<Band, kNumBands>;       // low shelf, bell, bell, high shelf

        struct Coefs
        {
            float g = 1.0f, k = 1.0f, m0 = 1.0f, m1 = 0.0f, m2 = 0.0f;

            static Coefs make (int band, const Band& b, float sampleRate) noexcept
            {
                const float a = std::pow (10.0f, b.gainDb / 40.0f);
                const float w = std::tan (juce::MathConstants<float>::pi * std::clamp (b.hz / sampleRate, 0.0001f, 0.49f));
                Coefs c;
                if (band == 0)                          // the square roots put half the gain at the set frequency
                    c = { w / std::sqrt (a), 1.0f / kShelfQ, 1.0f, (a - 1.0f) / kShelfQ, a * a - 1.0f };
                else if (band == kNumBands - 1)
                    c = { w * std::sqrt (a), 1.0f / kShelfQ, a * a, (1.0f - a) * a / kShelfQ, 1.0f - a * a };
                else
                    c = { w, 1.0f / (b.q * a), 1.0f, (a * a - 1.0f) / (b.q * a), 0.0f };
                return c;
            }

            // Gain at a frequency, for drawing the curve
            float gainAt (float hz, float sampleRate) const noexcept
            {
                const float s = std::tan (juce::MathConstants<float>::pi * std::min (hz / sampleRate, 0.499f)) / g;
                const float re = 1.0f - s * s, im = k * s, norm = 1.0f / (re * re + im * im);
                const float top = m1 * s;               // (m2 + j top) / (re + j im)
                const float x = m0 + (m2 * re + top * im) * norm, y = (top * re - m2 * im) * norm;
                return std::sqrt (x * x + y * y);
            }
        };

        void prepare (double sr) { sampleRate = static_cast<float> (sr); reset(); }

        void reset() noexcept
        {
            for (auto& f : filters)
                f = {};
            primed = false;
        }

        void process (float* left, float* right, int n, const Settings& s) noexcept
        {
            const float step = 1.0f / static_cast<float> (n);
            for (int b = 0; b < kNumBands; ++b)
            {
                auto& f = filters[static_cast<size_t> (b)];
                const auto to = Coefs::make (b, s[static_cast<size_t> (b)], sampleRate);
                if (! primed)
                    f.now = to;
                auto c = f.now;
                const Coefs d { (to.g - c.g) * step, (to.k - c.k) * step, (to.m0 - c.m0) * step, (to.m1 - c.m1) * step, (to.m2 - c.m2) * step };
                for (int i = 0; i < n; ++i)
                {
                    c.g += d.g; c.k += d.k; c.m0 += d.m0; c.m1 += d.m1; c.m2 += d.m2;
                    const float a1 = 1.0f / (1.0f + c.g * (c.g + c.k)), a2 = c.g * a1, a3 = c.g * a2;
                    const auto run = [&] (float x, float& z1, float& z2)
                    {
                        const float v3 = x - z2, v1 = a1 * z1 + a2 * v3, v2 = z2 + a2 * z1 + a3 * v3;
                        z1 = 2.0f * v1 - z1;
                        z2 = 2.0f * v2 - z2;
                        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
                    };
                    left[i] = run (left[i], f.z[0], f.z[1]);
                    right[i] = run (right[i], f.z[2], f.z[3]);
                }
                f.now = to;
            }
            primed = true;
        }

    private:
        struct Filter { Coefs now; std::array<float, 4> z {}; };
        std::array<Filter, kNumBands> filters;
        float sampleRate = 48000.0f;
        bool primed = false;
    };
}
