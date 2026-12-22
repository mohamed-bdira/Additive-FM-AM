#pragma once
#include <algorithm>
#include <cmath>

namespace cortexia
{
    // 4th-order Linkwitz-Riley: two cascaded Butterworth stages per side. low + high is an
    // allpass, so the split is flat in magnitude and the bands stay in phase. One audio channel.
    class LinkwitzRileyCrossover
    {
    public:
        void reset() noexcept { for (auto& s : stages) s = {}; }

        void setFrequency (float hz, double sampleRate) noexcept
        {
            const float f = std::clamp (hz / static_cast<float> (sampleRate), 1.0e-5f, 0.49f);
            g = std::tan (3.14159265f * f);
            a1 = 1.0f / (1.0f + g * (g + kDamping));
        }

        void process (float x, float& low, float& high) noexcept
        {
            float lp, hp, unused;
            tick (stages[0], x, lp, hp);
            tick (stages[1], lp, low, unused);
            tick (stages[2], hp, unused, high);
        }

        float processLow (float x) noexcept
        {
            float lp, hp;
            tick (stages[0], x, lp, hp);
            tick (stages[1], lp, lp, hp);
            return lp;
        }

        float processHigh (float x) noexcept
        {
            float lp, hp;
            tick (stages[0], x, lp, hp);
            tick (stages[2], hp, lp, hp);
            return hp;
        }

        // The phase response of process() without the split; keeps a parallel band aligned.
        float processAllpass (float x) noexcept
        {
            float low, high;
            process (x, low, high);
            return low + high;
        }

    private:
        static constexpr float kDamping = 1.41421356f;
        struct Stage { float s1 = 0.0f, s2 = 0.0f; };

        void tick (Stage& s, float x, float& low, float& high) const noexcept
        {
            const float hp = (x - (g + kDamping) * s.s1 - s.s2) * a1;
            const float bp = g * hp + s.s1;
            const float lp = g * bp + s.s2;
            s.s1 = g * hp + bp;
            s.s2 = g * bp + lp;
            low = lp;
            high = hp;
        }

        Stage stages[3];
        float g = 0.1f, a1 = 1.0f;
    };
}
