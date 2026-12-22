#pragma once
#include <array>
#include <cmath>
#include "DSP/Core/DspConstants.h"
#include "DSP/Core/MathApprox.h"
#include "State/SynthState.h"

namespace cortexia
{
    // Turns the user's partial amplitudes into the frequencies and magnitudes actually synthesised.
    // Partial k (1-based) lives at index k - 1.
    class SpectralWarps
    {
    public:
        struct Settings
        {
            float partials = 256.0f;   // fractional, so modulating it fades the top partial
            float morph = 0.0f;        // 0 = partialAmps, 1 = morphAmps
            float oddEven = 0.0f, prism = 0.0f, blur = 0.0f;
            float f0 = 440.0f;
        };

        // freq[k] = f0 * (k + prism * prismShift (k)). Linear in prism, which lets the iFFT engine
        // integrate phase exactly from two accumulators instead of one per partial.
        static const std::array<float, kMaxPartials>& prismShift() noexcept
        {
            static const auto table = []
            {
                std::array<float, kMaxPartials> t {};
                for (int i = 0; i < kMaxPartials; ++i)
                    t[static_cast<size_t> (i)] = 2.5f * std::sin (static_cast<float> (i + 1) * 0.35f);
                return t;
            }();
            return table;
        }

        // Fills mags[0 .. count). count may be smaller than the partial total when only the low
        // bank needs refreshing.
        static void computeMagnitudes (const SynthState& state, const Settings& s, float* mags, int count) noexcept
        {
            // Blur reaches one neighbour per pass, so compute a few extra partials and drop them.
            const int passes = s.blur > 0.0f ? 4 : 0;
            const int n = std::min (count + passes, kMaxPartials);
            alignas (32) std::array<float, kMaxPartials + 2> bufA, bufB;
            float* m = bufA.data() + 1;

            const float evenGain = std::clamp (1.0f + s.oddEven, 0.0f, 1.0f);
            const float oddGain = std::clamp (1.0f - s.oddEven, 0.0f, 1.0f);
            for (int i = 0; i < n; ++i)
            {
                const float active = std::clamp (s.partials - static_cast<float> (i), 0.0f, 1.0f);
                const float parity = i == 0 ? 1.0f : (i & 1) != 0 ? evenGain : oddGain;
                float a = state.partialAmps[static_cast<size_t> (i)].load (std::memory_order_relaxed);
                if (s.morph > 0.0f)
                    a = math::lerp (a, state.morphAmps[static_cast<size_t> (i)].load (std::memory_order_relaxed), s.morph);
                m[i] = a * parity * active;
            }

            // 0..1 fades in up to four smoothing passes one after another.
            float* tmp = bufB.data() + 1;
            for (int pass = 0; pass < passes; ++pass)
            {
                const float mix = std::clamp (s.blur * 4.0f - static_cast<float> (pass), 0.0f, 1.0f);
                if (mix <= 0.0f)
                    break;
                m[-1] = m[0];
                m[n] = n < kMaxPartials ? m[n - 1] : 0.0f;
                const float side = 0.25f * mix, centre = 1.0f - 0.5f * mix;
                for (int i = 0; i < n; ++i)
                    tmp[i] = centre * m[i] + side * (m[i - 1] + m[i + 1]);
                std::swap (m, tmp);
            }

            const auto& shift = prismShift();
            for (int i = 0; i < count; ++i)
            {
                const float f = s.f0 * (static_cast<float> (i + 1) + s.prism * shift[static_cast<size_t> (i)]);
                mags[i] = m[i] * filterGain (state, f);
            }
        }

        // Spectral filter curve: 256 points spaced logarithmically over 20 Hz .. 20 kHz.
        static float filterGain (const SynthState& state, float hz) noexcept
        {
            constexpr float kPointsPerOctave = static_cast<float> (kSpectralCurveSize - 1) / 9.96578428f;
            const float x = std::clamp (math::log2 (std::max (hz, 20.0f) * 0.05f) * kPointsPerOctave,
                                        0.0f, static_cast<float> (kSpectralCurveSize - 1) - 0.001f);
            const auto i = static_cast<size_t> (x);
            const float a = state.spectralCurve[i].load (std::memory_order_relaxed);
            const float b = state.spectralCurve[i + 1].load (std::memory_order_relaxed);
            return math::lerp (a, b, x - static_cast<float> (i));
        }
    };
}
