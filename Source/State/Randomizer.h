#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SynthState.h"

namespace cortexia
{
    // Makes new patches out of the factory ones. Every unlocked section borrows its settings from a
    // preset picked at random, varies them a little, and is blended into the current patch.
    // Uniformly random knobs would mostly give noise or silence.
    class Randomizer
    {
    public:
        enum Section { Arpeggio, Additive, Wavetable, Filters, Envelopes, Lfos, Modulation, Effects, kNumSections };
        static constexpr std::array<const char*, kNumSections> kSectionNames {
            "Arpeggiator", "Additive", "Wavetable", "Filters", "Envelopes", "LFOs", "Modulation and macros", "Effects" };

        // -1 for parameters that are never touched: polyphony, quality, MPE, bend range, glide, the
        // limiter and the macro knobs.
        static int sectionOf (int parameter) noexcept;

        std::array<bool, kNumSections> locked {};
        float amount = 1.0f;     // 0 = nothing changes, 1 = nothing of an unlocked section remains

        void apply (juce::AudioProcessorValueTreeState&, SynthState&, juce::Random&) const;
    };
}
