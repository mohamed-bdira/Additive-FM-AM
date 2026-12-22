#pragma once
#include <algorithm>
#include <cmath>
#include "DSP/Core/MathApprox.h"

namespace cortexia
{
    // Brickwall limiter with instant attack and no lookahead: it adds no latency, and because the
    // gain is applied to the very sample that set it, output can never exceed the ceiling.
    class MasterLimiter
    {
    public:
        struct Settings { float ceilingDb = -0.3f, releaseMs = 80.0f; };

        void prepare (double sr) noexcept { sampleRate = static_cast<float> (sr); reset(); }
        void reset() noexcept { gain = 1.0f; hold = 0; }

        void process (float* left, float* right, int n, const Settings& s) noexcept
        {
            const float ceiling = math::dbToGain (s.ceilingDb);
            const float release = 1.0f - std::exp (-1000.0f / (s.releaseMs * sampleRate));
            const int holdSamples = static_cast<int> (0.01f * sampleRate);   // rides over single bass cycles

            for (int i = 0; i < n; ++i)
            {
                const float peak = std::max (std::abs (left[i]), std::abs (right[i]));
                const float needed = peak > ceiling ? ceiling / peak : 1.0f;
                if (needed <= gain)
                {
                    gain = needed;
                    hold = holdSamples;
                }
                else if (hold > 0)
                    --hold;
                else
                    gain = std::min (needed, gain + (1.0f - gain) * release);

                left[i] = std::clamp (left[i] * gain, -ceiling, ceiling);
                right[i] = std::clamp (right[i] * gain, -ceiling, ceiling);
            }
        }

        float getGain() const noexcept { return gain; }

    private:
        float sampleRate = 48000.0f, gain = 1.0f;
        int hold = 0;
    };
}
