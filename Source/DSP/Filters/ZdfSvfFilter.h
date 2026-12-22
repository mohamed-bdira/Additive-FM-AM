#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "DSP/Core/MathApprox.h"

namespace cortexia
{
    // Andrew Simper's (Cytomic) trapezoidal state variable filter, one or two stages, stereo.
    // The band-pass integrator saturates, which bounds self-oscillation and adds warmth when pushed.
    class ZdfSvfFilter
    {
    public:
        enum Type { LP12 = 0, LP24, BP, HP, Notch };

        struct Settings { int type = LP24; float cutoff = 12000.0f, resonance = 0.0f, driveDb = 0.0f; };

        void reset() noexcept
        {
            for (auto& ch : state)
                for (auto& s : ch)
                    s = {};
            primed = false;
        }

        void process (float* left, float* right, int numSamples, const Settings& s, double sampleRate) noexcept
        {
            const float g1 = std::tan (math::kPi * std::clamp (s.cutoff / static_cast<float> (sampleRate), 1.0e-4f, 0.49f));
            const float k1 = 2.0f - 2.0f * std::clamp (s.resonance, 0.0f, 1.0f);
            const float d1 = math::dbToGain (s.driveDb);
            if (! primed)
            {
                g = g1; k = k1; drive = d1;
                primed = true;
            }

            const float step = 1.0f / static_cast<float> (numSamples);
            const float dg = (g1 - g) * step, dk = (k1 - k) * step, dd = (d1 - drive) * step;
            float* io[2] { left, right };

            for (int i = 0; i < numSamples; ++i)
            {
                g += dg; k += dk; drive += dd;
                const Coefficients main { g, k };
                const Coefficients first { g, kFirstStageDamping };

                // Drive fades in over the first 3 dB, so 0 dB is exactly clean.
                const float wet = std::min (1.0f, (drive - 1.0f) * 2.4f);
                const float makeup = 1.0f / std::sqrt (drive);

                for (size_t c = 0; c < 2; ++c)
                {
                    float x = io[c][i];
                    x += wet * (math::fastTanh (x * drive) * makeup - x);
                    io[c][i] = tick (state[c], x, s.type, main, first);
                }
            }
            g = g1; k = k1; drive = d1;
        }

    private:
        static constexpr float kFirstStageDamping = 1.41421356f;
        static constexpr float kSaturation = 2.0f;

        struct Coefficients
        {
            float k, a1, a2, a3;
            Coefficients (float g, float damping) noexcept
                : k (damping), a1 (1.0f / (1.0f + g * (g + damping))), a2 (g * a1), a3 (g * a2) {}
        };

        struct Stage
        {
            float ic1 = 0.0f, ic2 = 0.0f;
            float low = 0.0f, band = 0.0f;

            void tick (float x, const Coefficients& c) noexcept
            {
                const float v3 = x - ic2;
                band = c.a1 * ic1 + c.a2 * v3;
                low = ic2 + c.a2 * ic1 + c.a3 * v3;
                ic1 = kSaturation * math::fastTanh ((2.0f * band - ic1) * (1.0f / kSaturation));
                ic2 = 2.0f * low - ic2;
            }
        };

        static float tick (std::array<Stage, 2>& s, float x, int type, const Coefficients& main, const Coefficients& first) noexcept
        {
            if (type == LP24)
            {
                // Only the second stage resonates: one clean peak instead of two stacked ones.
                s[1].tick (x, first);
                x = s[1].low;
            }
            s[0].tick (x, main);
            switch (type)
            {
                case BP:    return s[0].band * std::max (main.k, 0.25f);   // near-constant peak gain
                case HP:    return x - main.k * s[0].band - s[0].low;
                case Notch: return x - main.k * s[0].band;
                default:    return s[0].low;
            }
        }

        std::array<std::array<Stage, 2>, 2> state {};
        float g = 0.1f, k = 2.0f, drive = 1.0f;
        bool primed = false;
    };
}
