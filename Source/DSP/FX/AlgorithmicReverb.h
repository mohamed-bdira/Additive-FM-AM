#pragma once
#include <array>
#include "DSP/Core/MathApprox.h"
#include "DelayLine.h"

namespace cortexia
{
    // Eight-line feedback delay network behind four series diffusers. Each line's gain is set from
    // its own length, so the whole tank decays by 60 dB in the requested time.
    class AlgorithmicReverb
    {
    public:
        struct Settings { float size = 0.6f, decay = 2.5f, damping = 0.4f, mix = 0.25f; };

        void prepare (double sr)
        {
            sampleRate = static_cast<float> (sr);
            for (size_t i = 0; i < kLines; ++i)
                lines[i].prepare (static_cast<int> (kLineMs[i] * 0.001f * kMaxScale * sampleRate) + 64);
            for (auto& side : diffusers)
                for (size_t i = 0; i < kDiffusers; ++i)
                    side[i].prepare (static_cast<int> (0.02f * sampleRate));
            reset();
        }

        void reset() noexcept
        {
            for (auto& l : lines) l.clear();
            for (auto& side : diffusers) for (auto& d : side) d.clear();
            damp.fill (0.0f);
            lowcut.fill (0.0f);
            phase = 0.0f;
            primed = false;
        }

        void process (float* left, float* right, int n, const Settings& s) noexcept
        {
            const float targetScale = 0.35f + (kMaxScale - 0.35f) * s.size;
            if (! primed) { scale = targetScale; mix = s.mix; primed = true; }
            scale += (targetScale - scale) * (1.0f - std::exp (-static_cast<float> (n) / (0.2f * sampleRate)));
            const float dm = (s.mix - mix) / static_cast<float> (n);

            std::array<float, kLines> length, gain;
            for (size_t i = 0; i < kLines; ++i)
            {
                length[i] = kLineMs[i] * 0.001f * scale * sampleRate;
                gain[i] = math::pow2 (-9.96578428f * length[i] / (std::max (0.05f, s.decay) * sampleRate));
            }
            const float cutoff = 14000.0f * math::pow2 (-3.5f * s.damping);
            const float dampCoef = 1.0f - std::exp (-math::kTwoPi * cutoff / sampleRate);
            const float hp = 1.0f - std::exp (-math::kTwoPi * 80.0f / sampleRate);
            const float inc = 0.7f / sampleRate, wobble = 0.0002f * sampleRate;

            for (int i = 0; i < n; ++i)
            {
                mix += dm;
                phase += inc;
                phase -= std::floor (phase);

                std::array<float, 2> in { left[i], right[i] };
                for (size_t c = 0; c < 2; ++c)
                {
                    lowcut[c] += (in[c] - lowcut[c]) * hp;
                    in[c] -= lowcut[c];
                    for (size_t d = 0; d < kDiffusers; ++d)
                    {
                        // Schroeder allpass
                        const float delayed = diffusers[c][d].readInt (static_cast<size_t> (kDiffuserMs[c][d] * 0.001f * sampleRate));
                        const float v = in[c] - 0.62f * delayed;
                        diffusers[c][d].push (v);
                        in[c] = delayed + 0.62f * v;
                    }
                }

                std::array<float, kLines> tap;
                for (size_t k = 0; k < kLines; ++k)
                {
                    const float mod = wobble * (1.0f + math::sinCycles (phase + static_cast<float> (k) * 0.125f));
                    const float x = lines[k].read (length[k] + mod);
                    damp[k] += (x - damp[k]) * dampCoef;
                    tap[k] = damp[k] * gain[k];
                }

                const float wetL = tap[0] - tap[2] + tap[4] - tap[6];
                const float wetR = tap[1] - tap[3] + tap[5] - tap[7];

                // Orthonormal 8x8 Hadamard mix: lossless, so decay is set by the gains alone.
                for (size_t h = 1; h < kLines; h <<= 1)
                    for (size_t k = 0; k < kLines; k += h << 1)
                        for (size_t j = k; j < k + h; ++j)
                        {
                            const float a = tap[j], b = tap[j + h];
                            tap[j] = a + b;
                            tap[j + h] = a - b;
                        }
                for (size_t k = 0; k < kLines; ++k)
                    lines[k].push (tap[k] * 0.35355339f + in[k & 1] * 0.5f);

                left[i] += (wetL * 0.6f - left[i]) * mix;
                right[i] += (wetR * 0.6f - right[i]) * mix;
            }
            mix = s.mix;
        }

    private:
        static constexpr size_t kLines = 8, kDiffusers = 4;
        static constexpr float kMaxScale = 1.8f;
        static constexpr std::array<float, kLines> kLineMs { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.1f, 73.3f };
        static constexpr std::array<std::array<float, kDiffusers>, 2> kDiffuserMs {{ { 4.77f, 3.60f, 12.73f, 9.31f },
                                                                                   { 5.03f, 3.41f, 12.17f, 9.77f } }};
        float sampleRate = 48000.0f, scale = 1.0f, mix = 0.25f, phase = 0.0f;
        std::array<DelayLine, kLines> lines;
        std::array<std::array<DelayLine, kDiffusers>, 2> diffusers;
        std::array<float, kLines> damp {};
        std::array<float, 2> lowcut {};
        bool primed = false;
    };
}
