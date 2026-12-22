#pragma once
#include <array>
#include "DspConstants.h"

namespace cortexia
{
    // Per-voice, sample-exact cross-modulation buffers for one sub-block at the host rate.
    struct VoiceModBus
    {
        alignas (32) std::array<float, kSubBlockSize> engineAAudio {};   // pre-level mono, partials 1..16
        alignas (32) std::array<float, kSubBlockSize> engineBAudio {};   // pre-level mono, B's output

        void clear() noexcept { engineAAudio.fill (0.0f); engineBAudio.fill (0.0f); }
    };
}
