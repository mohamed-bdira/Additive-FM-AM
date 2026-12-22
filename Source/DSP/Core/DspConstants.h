#pragma once
#include <cstddef>

namespace cortexia
{
    static constexpr int kMaxVoices = 16;
    static constexpr int kStealVoices = 4;             // Spare voices that let stolen notes fade out
    static constexpr int kSubBlockSize = 32;           // Control-rate modulation update interval
    static constexpr int kSimdPartials = 16;           // Sample-accurate low partials
    static constexpr int kMaxPartials = 512;           // Total additive partials
    static constexpr int kMaxSpectralUnison = 8;
    static constexpr int kMaxWavetableUnison = 16;
    static constexpr int kIfftOrder = 10;              // 2^10 = 1024 samples
    static constexpr int kIfftSize = 1 << kIfftOrder;
    static constexpr int kIfftHopSize = kIfftSize / 4; // 256 samples (75% overlap)
    static constexpr int kHopSubBlocks = kIfftHopSize / kSubBlockSize;
    static constexpr int kWavetableOrder = 11;
    static constexpr int kWavetableSize = 1 << kWavetableOrder; // Single cycle samples
    static constexpr int kWavetableFrames = 256;       // Maximum frames per wavetable
    static constexpr int kWavetableMips = 10;
    static constexpr int kMaxModSlots = 32;
    static constexpr int kNumMsegs = 4;
    static constexpr int kNumEnvelopes = 3;
    static constexpr int kNumMacros = 8;
    inline constexpr int kArpSteps = 16;
    static constexpr int kSpectralCurveSize = 256;     // Points in the spectral filter curve
    static constexpr int kMsegLutSize = 1024;

    static_assert (kIfftHopSize % kSubBlockSize == 0);
}
