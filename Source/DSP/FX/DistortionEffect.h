#pragma once
#include <algorithm>
#include <cmath>
#include "DSP/Core/MathApprox.h"

namespace cortexia
{
    class DistortionEffect
    {
    public:
        enum Mode { Soft = 0, Hard, Fold, Crush };
        struct Settings { int mode = Soft; float driveDb = 0.0f, mix = 1.0f; };

        void prepare (double sr) noexcept { sampleRate = static_cast<float> (sr); reset(); }

        void reset() noexcept
        {
            heldL = heldR = 0.0f;
            holdPhase = 1.0f;
            primed = false;
        }

        void process (float* left, float* right, int n, const Settings& s) noexcept
        {
            const float target = math::dbToGain (s.driveDb);
            if (! primed) { drive = target; mix = s.mix; primed = true; }
            const float dd = (target - drive) / static_cast<float> (n), dm = (s.mix - mix) / static_cast<float> (n);

            for (int i = 0; i < n; ++i)
            {
                drive += dd;
                mix += dm;
                float l = left[i], r = right[i];

                if (s.mode == Crush)
                {
                    // 0..36 dB maps to 24 kHz .. 1.5 kHz and 12 .. 4 bits
                    const float amount = std::min (1.0f, math::log2 (drive) * (1.0f / 6.0f));
                    holdPhase += std::min (1.0f, 24000.0f * math::pow2 (-4.0f * amount) / sampleRate);
                    if (holdPhase >= 1.0f)
                    {
                        holdPhase -= 1.0f;
                        const float steps = math::pow2 (11.0f - 8.0f * amount);
                        heldL = std::round (l * steps) / steps;
                        heldR = std::round (r * steps) / steps;
                    }
                    l = heldL;
                    r = heldR;
                }
                else
                {
                    const float makeup = 1.0f / std::sqrt (drive);    // rough loudness match
                    l = shape (l * drive, s.mode) * makeup;
                    r = shape (r * drive, s.mode) * makeup;
                }
                left[i] += (l - left[i]) * mix;
                right[i] += (r - right[i]) * mix;
            }
            drive = target;
            mix = s.mix;
        }

    private:
        static float shape (float x, int mode) noexcept
        {
            switch (mode)
            {
                case Hard: return std::clamp (x, -1.0f, 1.0f);
                case Fold: return math::sinCycles (x * 0.25f);
                default:   return math::fastTanh (x);
            }
        }

        float sampleRate = 48000.0f, drive = 1.0f, mix = 1.0f;
        float heldL = 0.0f, heldR = 0.0f, holdPhase = 1.0f;
        bool primed = false;
    };
}
