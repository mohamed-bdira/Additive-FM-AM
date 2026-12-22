#pragma once
#include <array>
#include "DSP/Core/MathApprox.h"
#include "DelayLine.h"

namespace cortexia
{
    // Dimension-style chorus: four modulated taps, with each side also hearing the other side's
    // taps inverted. Wide in stereo, steady in mono.
    class DimensionChorus
    {
    public:
        struct Settings { float rate = 0.5f, depth = 0.5f, mix = 0.5f; };

        void prepare (double sr)
        {
            sampleRate = static_cast<float> (sr);
            for (auto& l : lines)
                l.prepare (static_cast<int> (sr * 0.03));
            reset();
        }

        void reset() noexcept
        {
            for (auto& l : lines) l.clear();
            phase = highpassL = highpassR = 0.0f;
            primed = false;
        }

        void process (float* left, float* right, int n, const Settings& s) noexcept
        {
            if (! primed) { depth = s.depth; mix = s.mix; primed = true; }
            const float dd = (s.depth - depth) / static_cast<float> (n), dm = (s.mix - mix) / static_cast<float> (n);
            const float inc = s.rate / sampleRate, ms = sampleRate * 0.001f;
            const float hp = math::kTwoPi * 120.0f / sampleRate;

            for (int i = 0; i < n; ++i)
            {
                depth += dd;
                mix += dm;
                phase += inc;
                phase -= std::floor (phase);
                lines[0].push (left[i]);
                lines[1].push (right[i]);

                const float sweep = 4.0f * ms * depth;
                const float a = math::sinCycles (phase) * sweep, b = math::cosCycles (phase) * sweep;
                const float l = lines[0].read (9.0f * ms + a) + 0.7f * lines[0].read (13.0f * ms - b);
                const float r = lines[1].read (9.5f * ms - a) + 0.7f * lines[1].read (12.5f * ms + b);
                float wetL = 0.7f * (l - 0.35f * r), wetR = 0.7f * (r - 0.35f * l);

                // Leave the sub alone: modulated bass smears the low end.
                highpassL += (wetL - highpassL) * hp;
                highpassR += (wetR - highpassR) * hp;
                wetL -= highpassL;
                wetR -= highpassR;

                const float dry = 1.0f - 0.3f * mix;
                left[i] = left[i] * dry + wetL * mix;
                right[i] = right[i] * dry + wetR * mix;
            }
        }

    private:
        float sampleRate = 48000.0f, phase = 0.0f, depth = 0.5f, mix = 0.5f, highpassL = 0.0f, highpassR = 0.0f;
        std::array<DelayLine, 2> lines;
        bool primed = false;
    };
}
