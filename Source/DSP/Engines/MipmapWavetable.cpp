#include "MipmapWavetable.h"

namespace cortexia
{
    static std::vector<const float*> consecutive (const float* samples, int count)
    {
        std::vector<const float*> frames (static_cast<size_t> (std::clamp (count, 1, kWavetableFrames)));
        for (size_t f = 0; f < frames.size(); ++f)
            frames[f] = samples + f * static_cast<size_t> (kWavetableSize);
        return frames;
    }

    MipmapWavetable::MipmapWavetable (const float* samples, int numFramesToUse)
        : MipmapWavetable (consecutive (samples, numFramesToUse), nullptr, {}) {}

    MipmapWavetable::MipmapWavetable (const std::vector<const float*>& frames, const MipmapWavetable* previous, const std::vector<int>& reuse)
        : numFrames (static_cast<int> (frames.size())),
          data (static_cast<size_t> (kWavetableMips * numFrames * kStride))
    {
        constexpr auto size = static_cast<size_t> (kWavetableSize);
        juce::dsp::FFT fft (kWavetableOrder);
        std::vector<float> spectrum (size * 2), work (size * 2);

        for (int f = 0; f < numFrames; ++f)
        {
            if (previous != nullptr && reuse[static_cast<size_t> (f)] >= 0)
            {
                for (int m = 0; m < kWavetableMips; ++m)
                    std::copy_n (previous->row (m, reuse[static_cast<size_t> (f)]), kStride, row (m, f));
                continue;
            }
            std::fill (spectrum.begin(), spectrum.end(), 0.0f);
            std::copy_n (frames[static_cast<size_t> (f)], size, spectrum.begin());
            fft.performRealOnlyForwardTransform (spectrum.data(), true);
            spectrum[0] = spectrum[1] = 0.0f;      // no DC

            for (int m = 0; m < kWavetableMips; ++m)
            {
                std::fill (work.begin(), work.end(), 0.0f);
                const int top = std::min (harmonicsInMip (m), kWavetableSize / 2 - 1);
                std::copy_n (spectrum.begin(), static_cast<size_t> (top + 1) * 2, work.begin());
                fft.performRealOnlyInverseTransform (work.data());

                auto* dest = row (m, f);
                dest[0] = work[size - 1];
                std::copy_n (work.begin(), size, dest + 1);
                std::copy_n (work.begin(), 3, dest + 1 + size);
            }
        }
    }
}
