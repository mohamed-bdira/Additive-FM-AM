#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include "DSP/Core/MathApprox.h"

namespace cortexia
{
    // The pitches the resonator bank is tuned to, shared by all voices.
    struct ResonatorTuning
    {
        static constexpr int kBands = 16;
        static constexpr float kMaxFrequency = 12000.0f;

        std::array<float, kBands> frequency {};   // Hz, 0 = band unused
        enum Scale { Chromatic = 0, Major, Minor, Fifths };

        // Two or more held pitch classes form a chord, stacked upwards in octaves from the lowest
        // note. A single note (or octaves of it) uses the selected scale above it.
        void update (const std::array<bool, 128>& held, int scale) noexcept
        {
            int root = -1;
            unsigned classes = 0;
            for (int n = 0; n < 128; ++n)
                if (held[static_cast<size_t> (n)])
                {
                    if (root < 0)
                        root = n;
                    classes |= 1u << ((n - root) % 12);
                }
            if (root < 0)
                return;   // keep ringing at the last chord while notes release

            if (classes == 1u)
            {
                static constexpr unsigned masks[] { 0xfffu, 0b101010110101u, 0b010110101101u, 0b000010000001u };
                classes = masks[std::clamp (scale, 0, 3)];
            }

            int band = 0;
            for (int semis = 0; band < kBands; ++semis)
            {
                const float f = math::midiToHz (static_cast<float> (root + semis));
                if (f > kMaxFrequency)
                    break;
                if ((classes >> (semis % 12)) & 1u)
                    frequency[static_cast<size_t> (band++)] = f;
            }
            for (; band < kBands; ++band)
                frequency[static_cast<size_t> (band)] = 0.0f;
        }
    };

    // 16 parallel zero-delay band-pass filters per channel, run in SIMD lanes. Same topology as
    // juce::dsp::StateVariableTPTFilter in bandpass mode with unity peak gain.
    class ColorBassResonator
    {
    public:
        void reset() noexcept
        {
            for (auto& c : s1) c.fill (Vec::expand (0.0f));
            for (auto& c : s2) c.fill (Vec::expand (0.0f));
            primed = false;
        }

        // Writes the summed resonances; inputs and outputs may not alias.
        void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples,
                      const ResonatorTuning& tuning, float pitchRatio, float q, double sampleRate) noexcept
        {
            constexpr size_t bands = static_cast<size_t> (ResonatorTuning::kBands);
            const float damping = 1.0f / std::max (0.5f, q);
            alignas (Vec) std::array<float, bands> gNow, hNow, on;

            for (size_t b = 0; b < bands; ++b)
            {
                const float f = tuning.frequency[b] * pitchRatio;
                const bool used = f > 0.0f && f < static_cast<float> (sampleRate) * 0.45f;
                const float target = used ? std::tan (math::kPi * f / static_cast<float> (sampleRate)) : g[b];
                // Glide over a few sub-blocks so chord changes bend instead of clicking.
                g[b] = primed && level[b] > 0.0f ? g[b] + (target - g[b]) * 0.3f : target;
                level[b] = primed ? level[b] + ((used ? 1.0f : 0.0f) - level[b]) * 0.1f : (used ? 1.0f : 0.0f);
                gNow[b] = g[b];
                hNow[b] = 1.0f / (1.0f + g[b] * (g[b] + damping));
                on[b] = level[b] * damping * kMakeup;
            }
            primed = true;

            const float* in[2] { inL, inR };
            float* out[2] { outL, outR };
            const Vec r2 = Vec::expand (damping);

            for (size_t c = 0; c < 2; ++c)
                for (int i = 0; i < numSamples; ++i)
                {
                    const Vec x = Vec::expand (in[c][i]);
                    Vec sum = Vec::expand (0.0f);
                    for (size_t v = 0; v < kVectors; ++v)
                    {
                        const Vec gv = Vec::fromRawArray (gNow.data() + v * Vec::size());
                        const Vec hv = Vec::fromRawArray (hNow.data() + v * Vec::size());
                        const Vec hp = (x - (gv + r2) * s1[c][v] - s2[c][v]) * hv;
                        const Vec bp = gv * hp + s1[c][v];
                        const Vec lp = gv * bp + s2[c][v];
                        s1[c][v] = gv * hp + bp;
                        s2[c][v] = gv * bp + lp;
                        sum += bp * Vec::fromRawArray (on.data() + v * Vec::size());
                    }
                    out[c][i] = sum.sum();
                }
        }

    private:
        using Vec = juce::dsp::SIMDRegister<float>;
        static constexpr size_t kVectors = static_cast<size_t> (ResonatorTuning::kBands) / Vec::size();
        static constexpr float kMakeup = 1.5f;     // narrow bands pass little of a broadband source

        std::array<std::array<Vec, kVectors>, 2> s1 {}, s2 {};
        std::array<float, ResonatorTuning::kBands> g {}, level {};
        bool primed = false;
    };
}
