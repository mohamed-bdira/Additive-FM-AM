#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <initializer_list>
#include <vector>
#include "SynthState.h"

namespace cortexia::factory
{
    struct Setting { int param; float value; };
    struct Mod { ModSource source; int dest; float depth; bool bipolar = false; };

    struct Step { float level; int transpose = 0; };

    // One labelled knob. All macros sit at zero in a fresh preset and move the sound away from there.
    struct Macro
    {
        struct Target { int dest; float depth; };
        const char* name;
        std::vector<Target> targets;
    };

    // Only what differs from Init. Anything not listed keeps its default.
    struct Preset
    {
        const char* name;
        const char* category;
        const char* wavetable;                  // nullptr = Basic Shapes
        float (*partial) (int k);               // amplitude of partial k (1-based); nullptr = sawtooth
        std::vector<Setting> settings;
        std::vector<Mod> mods;
        std::vector<Macro> macros;
        MsegShape (*lfo1) () = nullptr;
        float (*morph) (int k) = nullptr;       // what Engine A morphs to; nullptr = square
        std::vector<Step> steps {};              // arpeggiator pattern; the rest stay full and untransposed
    };

    const std::vector<Preset>& getPresets();

    // The preset's connections and macro names. Expects an empty matrix.
    void applyModulation (const Preset&, SynthState&);

    // Expects parameters and state to be at their defaults already.
    void apply (const Preset&, juce::AudioProcessorValueTreeState&, SynthState&);
}
