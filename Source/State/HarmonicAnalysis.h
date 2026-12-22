#pragma once
#include <array>
#include "DSP/Core/DspConstants.h"

namespace cortexia
{
    // The spectrum of a recorded note, as Engine A's partials.
    struct HarmonicSpectrum
    {
        std::array<float, kMaxPartials> amps {};   // the loudest is 1
        float fundamental = 0.0f;                  // Hz
        bool pitched = false;                      // false: no clear pitch, read against a low fundamental
        int count = 0;                             // partials up to the last one above -72 dB
    };

    // Looks at the steady part right after the loudest moment. An empty result (count == 0) means
    // the audio was silent or shorter than about 50 ms.
    HarmonicSpectrum analyseHarmonics (const float* samples, int numSamples, double sampleRate);
}
