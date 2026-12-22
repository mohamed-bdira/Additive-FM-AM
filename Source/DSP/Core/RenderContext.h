#pragma once
#include <array>
#include "DspConstants.h"
#include "DSP/Filters/ColorBassResonator.h"
#include "State/ParameterIDs.h"
#include "State/SynthState.h"

namespace cortexia
{
    using ParamValues = std::array<float, params::kCount>;

    struct ChannelState
    {
        float bend = 0.0f;          // -1..1
        float modWheel = 0.0f;      // 0..1 (per-note CC74 when MPE is on)
        float pressure = 0.0f;      // 0..1
        bool sustain = false;
    };

    // Everything a voice may read while rendering. Rebuilt by the engine; read-only to voices.
    struct RenderContext
    {
        double sampleRate = 48000.0;
        double bpm = 120.0;
        ParamValues params {};                  // smoothed, unmodulated, real units
        ModulationMatrix::Active mods;
        const SynthState* state = nullptr;
        const MipmapWavetable* wavetable = nullptr;
        std::array<ChannelState, 17> channels;  // index = MIDI channel 1..16
        ResonatorTuning resonatorTuning;
        std::array<float, kNumMsegs> freeLfoPhase {};
        bool mpe = false;
        bool compensated = false;               // Engine A uses the iFFT, so everything runs 256 samples late

        float param (int i) const noexcept { return params[static_cast<size_t> (i)]; }

        float lfoRateHz (const ParamValues& p, int lfo) const noexcept
        {
            const int stride = params::lfo2_rate - params::lfo1_rate;
            const float beats = params::kSyncBeats[static_cast<size_t> (p[static_cast<size_t> (params::lfo1_sync + lfo * stride)] + 0.5f)];
            return beats > 0.0f ? static_cast<float> (bpm / 60.0) / beats
                                : p[static_cast<size_t> (params::lfo1_rate + lfo * stride)];
        }
    };
}
