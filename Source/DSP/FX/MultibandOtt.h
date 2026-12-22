#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "DSP/Core/MathApprox.h"
#include "DSP/Filters/LinkwitzRileyCrossover.h"

namespace cortexia
{
    // Three-band "over the top" dynamics: loud bands are pushed down, quiet bands pulled up.
    class MultibandOtt
    {
    public:
        struct Settings { float depth = 0.5f, time = 1.0f, outputDb = 0.0f; };

        void prepare (double sr) noexcept
        {
            sampleRate = static_cast<float> (sr);
            for (size_t c = 0; c < 2; ++c)
            {
                lowSplit[c].setFrequency (88.3f, sr);
                highSplit[c].setFrequency (2500.0f, sr);
                lowAlign[c].setFrequency (2500.0f, sr);
            }
            reset();
        }

        void reset() noexcept
        {
            for (size_t c = 0; c < 2; ++c) { lowSplit[c].reset(); highSplit[c].reset(); lowAlign[c].reset(); }
            power.fill (0.0f);
            gain.fill (1.0f);
        }

        void process (float* left, float* right, int n, const Settings& s) noexcept
        {
            static constexpr std::array<float, 3> attackMs { 47.8f, 22.4f, 13.5f }, releaseMs { 282.0f, 282.0f, 132.0f };
            std::array<float, 3> attack, release, step;
            const float output = math::dbToGain (s.outputDb);

            for (size_t b = 0; b < 3; ++b)
            {
                attack[b] = coefficient (attackMs[b] * s.time);
                release[b] = coefficient (releaseMs[b] * s.time);
                const float target = math::dbToGain (gainDb (4.34294f * std::log (power[b] + 1.0e-12f)) * s.depth) * output;
                step[b] = (target - gain[b]) / static_cast<float> (n);
            }

            for (int i = 0; i < n; ++i)
            {
                std::array<std::array<float, 3>, 2> band;
                for (size_t c = 0; c < 2; ++c)
                {
                    float rest;
                    lowSplit[c].process (c == 0 ? left[i] : right[i], band[c][0], rest);
                    highSplit[c].process (rest, band[c][1], band[c][2]);
                    band[c][0] = lowAlign[c].processAllpass (band[c][0]);   // same phase as the other bands
                }

                float outL = 0.0f, outR = 0.0f;
                for (size_t b = 0; b < 3; ++b)
                {
                    const float p = 0.5f * (band[0][b] * band[0][b] + band[1][b] * band[1][b]);   // stereo linked
                    power[b] += (p - power[b]) * (p > power[b] ? attack[b] : release[b]);
                    gain[b] += step[b];
                    outL += band[0][b] * gain[b];
                    outR += band[1][b] * gain[b];
                }
                left[i] = outL;
                right[i] = outR;
            }
        }

    private:
        static float gainDb (float levelDb) noexcept
        {
            constexpr float kDown = -20.0f, kUp = -32.0f, kFloor = -70.0f;
            float g = 0.0f;
            if (levelDb > kDown)
                g = (kDown - levelDb) * 0.9f;
            else if (levelDb < kUp)
                // Fades back to zero towards the floor, so silence and hiss are not dragged up.
                g = std::min ((kUp - levelDb) * 0.75f, 24.0f) * std::clamp ((levelDb - kFloor) * 0.05f, 0.0f, 1.0f);
            return g + 6.0f;
        }

        float coefficient (float ms) const noexcept { return 1.0f - std::exp (-1000.0f / (std::max (0.05f, ms) * sampleRate)); }

        float sampleRate = 48000.0f;
        std::array<LinkwitzRileyCrossover, 2> lowSplit, highSplit, lowAlign;
        std::array<float, 3> power {}, gain { 1.0f, 1.0f, 1.0f };
    };
}
