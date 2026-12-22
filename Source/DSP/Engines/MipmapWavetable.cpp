#include "MipmapWavetable.h"

namespace cortexia
{
    MipmapWavetable::MipmapWavetable (const float* samples, int numFramesToUse)
        : numFrames (std::clamp (numFramesToUse, 1, kWavetableFrames)),
          data (static_cast<size_t> (kWavetableMips * numFrames * kStride))
    {
        constexpr auto size = static_cast<size_t> (kWavetableSize);
        juce::dsp::FFT fft (kWavetableOrder);
        std::vector<float> spectrum (size * 2), work (size * 2);

        for (int f = 0; f < numFrames; ++f)
        {
            std::fill (spectrum.begin(), spectrum.end(), 0.0f);
            std::copy_n (samples + static_cast<size_t> (f) * size, size, spectrum.begin());
            fft.performRealOnlyForwardTransform (spectrum.data(), true);
            spectrum[0] = spectrum[1] = 0.0f;      // no DC

            for (int m = 0; m < kWavetableMips; ++m)
            {
                std::fill (work.begin(), work.end(), 0.0f);
                const int top = std::min (harmonicsInMip (m), kWavetableSize / 2 - 1);
                std::copy_n (spectrum.begin(), static_cast<size_t> (top + 1) * 2, work.begin());
                fft.performRealOnlyInverseTransform (work.data());

                auto* dest = data.data() + static_cast<size_t> (m * numFrames + f) * static_cast<size_t> (kStride);
                dest[0] = work[size - 1];
                std::copy_n (work.begin(), size, dest + 1);
                std::copy_n (work.begin(), 3, dest + 1 + size);
            }
        }
    }
}
