#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <initializer_list>
#include <vector>
#include "SynthState.h"

namespace cortexia::factory
{
    struct Setting { int param; float value; };
    struct Mod { ModSource source; int dest; float depth; bool bipolar = false; };

    // Only what differs from Init. Anything not listed keeps its default.
    struct Preset
    {
        const char* name;
        const char* category;
        const char* wavetable;                  // nullptr = Basic Shapes
        float (*partial) (int k);               // amplitude of partial k (1-based); nullptr = sawtooth
        std::vector<Setting> settings;
        std::vector<Mod> mods;
        MsegShape (*lfo1) () = nullptr;
    };

    const std::vector<Preset>& getPresets();

    // Expects parameters and state to be at their defaults already.
    void apply (const Preset&, juce::AudioProcessorValueTreeState&, SynthState&);
}
