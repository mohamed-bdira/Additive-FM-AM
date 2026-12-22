#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include "DSP/Core/DspConstants.h"
#include "DSP/Core/MathApprox.h"

namespace cortexia
{
    // Partials 1..16, computed sample by sample with complex rotation. Sample-accurate, so it can
    // drive audio-rate modulation of Engine B.
    class SimdAdditiveBank
    {
    public:
        static constexpr size_t kNumPartials = static_cast<size_t> (kSimdPartials);
        using Vec = juce::dsp::SIMDRegister<float>;
        static constexpr size_t kSimdWidth = Vec::size();
        static constexpr size_t kNumVectors = kNumPartials / kSimdWidth;
        static_assert (kNumPartials % kSimdWidth == 0);

        // cycles is the fundamental's start phase; partial k starts at k * cycles, i.e. the whole
        // waveform is time-shifted rather than reshaped.
        void reset (float cycles = 0.0f) noexcept
        {
            for (size_t v = 0; v < kNumVectors; ++v)
            {
                alignas (Vec) float re[kSimdWidth], im[kSimdWidth];
                for (size_t i = 0; i < kSimdWidth; ++i)
                {
                    const float p = cycles * static_cast<float> (v * kSimdWidth + i + 1);
                    re[i] = math::cosCycles (p);
                    im[i] = math::sinCycles (p);
                }
                zReal[v] = Vec::fromRawArray (re);
                zImag[v] = Vec::fromRawArray (im);
                currentAmp[v] = ampStep[v] = Vec::expand (0.0f);
            }
            primed = false;
        }

        void prepareSubBlock (const float* freqs, const float* targetAmps, double sampleRate, int numSamples) noexcept
        {
            const float twoPiOverSr = static_cast<float> (juce::MathConstants<double>::twoPi / sampleRate);
            const float nyquistLimit = static_cast<float> (sampleRate * 0.48);

            for (size_t v = 0; v < kNumVectors; ++v)
            {
                alignas (Vec) float cosStep[kSimdWidth], sinStep[kSimdWidth], tgtAmp[kSimdWidth];
                for (size_t i = 0; i < kSimdWidth; ++i)
                {
                    const size_t idx = v * kSimdWidth + i;
                    const float f = freqs[idx];
                    const bool audible = f > 0.0f && f < nyquistLimit;
                    const float omega = audible ? f * twoPiOverSr : 0.0f;
                    cosStep[i] = std::cos (omega);
                    sinStep[i] = std::sin (omega);
                    tgtAmp[i] = audible ? targetAmps[idx] : 0.0f;
                }
                wReal[v] = Vec::fromRawArray (cosStep);
                wImag[v] = Vec::fromRawArray (sinStep);
                const Vec target = Vec::fromRawArray (tgtAmp);

                // The amp envelope opens the note, so the bank itself starts at full level.
                if (! primed)
                    currentAmp[v] = target;
                ampStep[v] = (target - currentAmp[v]) * Vec::expand (1.0f / static_cast<float> (numSamples));
            }
            primed = true;
        }

        // Adds to monoOutput.
        void processSubBlock (float* monoOutput, int numSamples) noexcept
        {
            for (int s = 0; s < numSamples; ++s)
            {
                Vec sum = Vec::expand (0.0f);
                for (size_t v = 0; v < kNumVectors; ++v)
                {
                    sum += zImag[v] * currentAmp[v];
                    const Vec nextR = (zReal[v] * wReal[v]) - (zImag[v] * wImag[v]);
                    zImag[v] = (zReal[v] * wImag[v]) + (zImag[v] * wReal[v]);
                    zReal[v] = nextR;
                    currentAmp[v] += ampStep[v];
                }
                monoOutput[s] += sum.sum();
            }

            // Pull the phasors back to unit length. They drift by parts per million per sub-block, so
            // one Newton-Raphson step from 1 gives 1/sqrt to full float precision.
            for (size_t v = 0; v < kNumVectors; ++v)
            {
                const Vec magSq = (zReal[v] * zReal[v]) + (zImag[v] * zImag[v]);
                const Vec invMag = (Vec::expand (3.0f) - magSq) * Vec::expand (0.5f);
                zReal[v] *= invMag;
                zImag[v] *= invMag;
            }
        }

    private:
        std::array<Vec, kNumVectors> zReal {}, zImag {};
        std::array<Vec, kNumVectors> wReal {}, wImag {};
        std::array<Vec, kNumVectors> currentAmp {}, ampStep {};
        bool primed = false;
    };
}
