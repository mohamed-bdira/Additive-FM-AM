#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include "DSP/Core/DspConstants.h"
#include "DSP/Core/MathApprox.h"
#include "SpectralWarps.h"

namespace cortexia
{
    // Partials 17..512 by inverse FFT and overlap-add. Each partial is written as the analytic
    // spectrum of a Hann-windowed sinusoid over 5 bins, so its frequency is exact, not snapped.
    //
    // Timing: a frame written now covers the next 1024 output samples and is centred 512 ahead. The
    // rest of the voice runs kIfftHopSize samples late, so that centre is 256 samples ahead of the
    // note's own clock. Phases are integrated exactly up to now and extrapolated only over those
    // 256 samples, which keeps partial 17 locked to partial 16 even while the pitch moves. Because the
    // phase is exact at any centre, frames may sit anywhere in time without changing the sound.
    class SpectralIfftEngine
    {
    public:
        struct UnisonCopy
        {
            double harmonicPhase = 0.0;   // cycles of f0, integrated to now (may be wrapped)
            double prismPhase = 0.0;      // integral of f0 * prism, in cycles (never wrapped)
            float f0 = 0.0f;
            float gainL = 0.0f, gainR = 0.0f;
        };

        SpectralIfftEngine() : fft (kIfftOrder)
        {
            // Build the shared tables here rather than on first use in the audio thread.
            tables();
            SpectralWarps::prismShift();
        }

        // slot (0 .. kHopSubBlocks - 1) is the sub-block within each hop in which this engine does its
        // work. Voices with different slots take turns, so their transforms never pile up.
        void reset (int newSlot) noexcept
        {
            ringL.fill (0.0f);
            ringR.fill (0.0f);
            readPos = 0;
            slot = newSlot;
        }

        // Whether synthesize() has something to do in this sub-block, counted from the note's start.
        bool isFrameDue (int subBlock) const noexcept { return frameStart (subBlock) != kNothing; }

        // Call at most once per sub-block, before reading.
        void synthesize (int subBlock, const UnisonCopy* copies, int numCopies, const float* mags, int numPartials,
                         float prism, double sampleRate) noexcept
        {
            if (const int start = frameStart (subBlock); start != kNothing)
                synthesizeFrame (copies, numCopies, mags, numPartials, prism, sampleRate, start * kSubBlockSize);
        }

        // Adds to the outputs.
        void read (float* left, float* right, int numSamples) noexcept
        {
            for (int i = 0; i < numSamples; ++i)
            {
                const auto r = static_cast<size_t> (readPos);
                left[i] += ringL[r];
                right[i] += ringR[r];
                ringL[r] = ringR[r] = 0.0f;
                readPos = (readPos + 1) & (kIfftSize - 1);
            }
        }

    private:
        static constexpr int kNothing = 1000;

        // Where the frame due now begins, in sub-blocks from now. Regular frames begin now and come once
        // per hop. A new note also needs the two or three before them that reach past the first hop.
        // Nothing is heard until then (see Timing), so they are spread out over it.
        int frameStart (int subBlock) const noexcept
        {
            if (subBlock % kHopSubBlocks == slot)
                return 0;
            if (subBlock < kHopSubBlocks)
                for (int back = 1; back <= (slot > 0 ? 3 : 2); ++back)
                    if ((slot + 3 * back) % kHopSubBlocks == subBlock)
                        return slot - back * kHopSubBlocks - subBlock;
            return kNothing;
        }

        static constexpr int kTaps = 5;
        static constexpr int kKernelSteps = 512;

        struct Tables
        {
            std::array<float, kIfftSize> window;
            // Hann main-lobe values at bins centre-2 .. centre+2 for each fractional offset
            std::array<std::array<float, kTaps>, kKernelSteps + 2> kernel;

            Tables()
            {
                // Periodic Hann. Synthesis and output window together give Hann^2, which sums to
                // 1.5 at 75% overlap; fold that scale in here.
                for (int i = 0; i < kIfftSize; ++i)
                    window[static_cast<size_t> (i)] = static_cast<float> (
                        (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / kIfftSize)) / 1.5);

                for (int s = 0; s < kKernelSteps + 2; ++s)
                    for (int t = 0; t < kTaps; ++t)
                    {
                        const double fraction = static_cast<double> (s) / kKernelSteps - 0.5;
                        kernel[static_cast<size_t> (s)][static_cast<size_t> (t)] = static_cast<float> (hannTransform (fraction - (t - 2)));
                    }
            }

            static double hannTransform (double d)
            {
                if (std::abs (d) < 1.0e-9) return 1.0;
                if (std::abs (std::abs (d) - 1.0) < 1.0e-9) return 0.5;
                const double x = juce::MathConstants<double>::pi * d;
                return std::sin (x) / (x * (1.0 - d * d));
            }
        };

        static const Tables& tables() noexcept
        {
            static const Tables t;
            return t;
        }

        void synthesizeFrame (const UnisonCopy* copies, int numCopies, const float* mags, int numPartials,
                              float prism, double sampleRate, int startOffset) noexcept
        {
            for (auto& b : bins)
                b = {};

            const auto& shift = SpectralWarps::prismShift();
            const double ahead = (startOffset + kIfftSize / 2 - kIfftHopSize) / sampleRate;
            const float binsPerHz = static_cast<float> (kIfftSize / sampleRate);
            const float fadeStart = static_cast<float> (sampleRate * 0.45);
            const float fadeScale = static_cast<float> (1.0 / (sampleRate * 0.03));    // silent above 0.48 fs

            for (int c = 0; c < numCopies; ++c)
            {
                const auto& copy = copies[c];
                const double h = copy.harmonicPhase + copy.f0 * ahead;
                const double q = copy.prismPhase + static_cast<double> (copy.f0 * prism) * ahead;

                for (int i = kSimdPartials; i < numPartials; ++i)
                {
                    const auto k = static_cast<size_t> (i);
                    const float s = shift[k];
                    const double phase = h * (i + 1) + q * static_cast<double> (s) - 0.25;   // cosine to sine
                    const float f = copy.f0 * (static_cast<float> (i + 1) + prism * s);
                    cycles[k] = static_cast<float> (phase - std::floor (phase));
                    binPos[k] = f * binsPerHz;
                    amp[k] = mags[i] * std::clamp ((fadeStart - f) * fadeScale + 1.0f, 0.0f, 1.0f);
                }
                for (int i = kSimdPartials; i < numPartials; ++i)
                {
                    const auto k = static_cast<size_t> (i);
                    re[k] = math::cosCycles (cycles[k]) * amp[k];
                    im[k] = math::sinCycles (cycles[k]) * amp[k];
                }
                for (int i = kSimdPartials; i < numPartials; ++i)
                    if (amp[static_cast<size_t> (i)] > 1.0e-7f)
                        addPartial (static_cast<size_t> (i), copy.gainL, copy.gainR);
            }

            transformAndOverlapAdd (startOffset);
        }

        void addPartial (size_t k, float gainL, float gainR) noexcept
        {
            const float x = binPos[k];
            const int centre = static_cast<int> (x + 0.5f);
            const float step = (x - static_cast<float> (centre) + 0.5f) * static_cast<float> (kKernelSteps);
            const int s = static_cast<int> (step);
            const float frac = step - static_cast<float> (s);
            const auto& k0 = tables().kernel[static_cast<size_t> (s)];
            const auto& k1 = tables().kernel[static_cast<size_t> (s + 1)];

            // The window peaks mid-frame, which multiplies bin b by (-1)^b.
            const float sign = (centre & 1) != 0 ? -1.0f : 1.0f;
            const float v[4] { re[k] * gainL * sign, im[k] * gainL * sign, re[k] * gainR * sign, im[k] * gainR * sign };
            auto* b = &bins[static_cast<size_t> (centre + kPad - 2)];
            for (size_t t = 0; t < kTaps; ++t)
            {
                float w = math::lerp (k0[t], k1[t], frac);
                w = (t & 1) != 0 ? -w : w;
                for (size_t j = 0; j < 4; ++j)
                    b[t].v[j] += w * v[j];
            }
        }

        void transformAndOverlapAdd (int startOffset) noexcept
        {
            using Complex = juce::dsp::Complex<float>;
            constexpr int half = kIfftSize / 2;

            // Taps that spilled below 0 Hz are the mirror image of the negative-frequency half.
            for (int b = 1; b <= kPad; ++b)
            {
                auto& to = bins[static_cast<size_t> (kPad + b)].v;
                const auto& from = bins[static_cast<size_t> (kPad - b)].v;
                to[0] += from[0]; to[1] -= from[1]; to[2] += from[2]; to[3] -= from[3];
            }

            // Pack two real outputs into one complex transform: left in the real part, right in the
            // imaginary part. Amplitude A needs A * N / 4 in the main bin.
            constexpr float norm = static_cast<float> (kIfftSize) * 0.25f;
            const auto& dc = bins[kPad].v;
            spectrum[0] = Complex (2.0f * dc[0] * norm, 2.0f * dc[2] * norm);
            spectrum[half] = {};
            for (int b = 1; b < half; ++b)
            {
                const auto& v = bins[static_cast<size_t> (kPad + b)].v;
                spectrum[static_cast<size_t> (b)] = Complex ((v[0] - v[3]) * norm, (v[1] + v[2]) * norm);
                spectrum[static_cast<size_t> (kIfftSize - b)] = Complex ((v[0] + v[3]) * norm, (v[2] - v[1]) * norm);
            }

            fft.perform (spectrum.data(), frame.data(), true);

            const auto& window = tables().window;
            for (int i = std::max (0, -startOffset); i < kIfftSize; ++i)
            {
                const auto w = static_cast<size_t> ((readPos + startOffset + i) & (kIfftSize - 1));
                const auto n = static_cast<size_t> (i);
                ringL[w] += frame[n].real() * window[n];
                ringR[w] += frame[n].imag() * window[n];
            }
        }

        static constexpr int kPad = 3;
        struct Bin { float v[4]; };   // left re, left im, right re, right im

        juce::dsp::FFT fft;
        alignas (32) std::array<Bin, kIfftSize / 2 + 2 * kPad + 2> bins {};
        alignas (32) std::array<float, kMaxPartials> cycles {}, binPos {}, amp {}, re {}, im {};
        alignas (32) std::array<juce::dsp::Complex<float>, kIfftSize> spectrum {}, frame {};
        alignas (32) std::array<float, kIfftSize> ringL {}, ringR {};
        int readPos = 0, slot = 0;
    };
}
