#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "DSP/Core/DspConstants.h"
#include "DSP/Core/MathApprox.h"

namespace cortexia
{
    // A plain sine, triangle or square, with its corners and edges smoothed so they do not alias.
    // Starts every note at phase zero, so basses always hit the same way.
    class SubOscillator
    {
    public:
        enum Shape { Sine, Triangle, Square };

        void reset() noexcept { phase = 0.0f; }

        void process (float* out, int n, Shape shape, float hz, float sampleRate) noexcept
        {
            const float dt = std::clamp (hz / sampleRate, 0.0f, 0.25f);
            for (int i = 0; i < n; ++i)
            {
                switch (shape)
                {
                    case Sine:     out[i] = math::sinCycles (phase); break;
                    case Triangle: out[i] = triangle (dt); break;
                    case Square:   out[i] = (phase < 0.5f ? 1.0f : -1.0f) + step (phase, dt) - step (wrap (phase + 0.5f), dt); break;
                }
                phase = wrap (phase + dt);
            }
        }

    private:
        static float wrap (float x) noexcept { return x >= 1.0f ? x - 1.0f : x; }

        // Two-sample polynomial corrections for a jump of 2 at t = 0, and for a unit change of slope.
        static float step (float t, float dt) noexcept
        {
            if (t < dt)        { const float d = t / dt;          return -(1.0f - d) * (1.0f - d); }
            if (t > 1.0f - dt) { const float d = (1.0f - t) / dt; return (1.0f - d) * (1.0f - d); }
            return 0.0f;
        }
        static float corner (float t, float dt) noexcept
        {
            const float d = std::min (t, 1.0f - t) / dt;
            return d < 1.0f ? (1.0f - d) * (1.0f - d) * (1.0f - d) / 6.0f : 0.0f;
        }

        float triangle (float dt) const noexcept
        {
            if (dt <= 0.0f)
                return 0.0f;
            const float t = wrap (phase + 0.25f);                    // so it starts at zero, rising
            const float naive = 1.0f - 4.0f * std::abs (t - 0.5f);   // corners at 0 and 1/2
            return naive + 8.0f * dt * (corner (t, dt) - corner (wrap (t + 0.5f), dt));
        }

        float phase = 0.0f;
    };

    // Stereo white noise with one color control: towards -1 it gets darker, towards +1 thinner.
    class NoiseGenerator
    {
    public:
        void seed (std::uint32_t s) noexcept { state = s | 1u; }
        void reset() noexcept { lowL = lowR = 0.0f; }

        // Adds to the outputs, with the level ramped across the block.
        void process (float* left, float* right, int n, float color, float gainFrom, float gainTo, float sampleRate) noexcept
        {
            const bool dark = color < 0.0f;
            const float hz = dark ? 20000.0f * std::pow (0.01f, -color) : 20.0f * std::pow (400.0f, color);
            const float a = 1.0f - std::exp (-math::kTwoPi * std::min (hz / sampleRate, 0.45f));
            // A low-pass leaves less energy the lower it sits; give most of it back.
            const float makeUp = dark ? std::min (4.0f, std::sqrt ((2.0f - a) / a)) : 1.0f;
            const bool white = std::abs (color) < 0.001f;
            for (int i = 0; i < n; ++i)
            {
                const float g = math::lerp (gainFrom, gainTo, static_cast<float> (i + 1) / static_cast<float> (n));
                const float l = next(), r = next();
                lowL += a * (l - lowL);
                lowR += a * (r - lowR);
                left[i]  += g * (white ? l : dark ? lowL * makeUp : l - lowL);
                right[i] += g * (white ? r : dark ? lowR * makeUp : r - lowR);
            }
        }

    private:
        float next() noexcept
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return static_cast<float> (static_cast<std::int32_t> (state)) * (1.0f / 2147483648.0f);
        }

        std::uint32_t state = 1;
        float lowL = 0.0f, lowR = 0.0f;
    };
}
