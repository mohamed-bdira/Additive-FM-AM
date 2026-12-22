#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <cmath>
#include "DSP/Core/DspConstants.h"
#include "DSP/Core/MathApprox.h"

// Every automatable parameter lives in one table. The enum, the APVTS layout and the modulation
// matrix are all generated from it, so an ID, its range and its curve can never disagree.
namespace cortexia::params
{
    enum class Kind { Float, Int, Bool, Choice };
    enum class Curve { Linear, Skew, Log };

    struct Def
    {
        const char* id;
        const char* name;
        Kind kind;
        float min, max, def;
        Curve curve;
        float skew;
        const char* unit;
        const char* choices;   // '|' separated, Choice only
    };

    #define CTX_FLOAT(id, name, lo, hi, def, unit)        X (id, name, Float, lo, hi, def, Linear, 1.0f, unit, "")
    #define CTX_SKEW(id, name, lo, hi, def, skew, unit)   X (id, name, Float, lo, hi, def, Skew, skew, unit, "")
    #define CTX_LOG(id, name, lo, hi, def, unit)          X (id, name, Float, lo, hi, def, Log, 1.0f, unit, "")
    #define CTX_INT(id, name, lo, hi, def)                X (id, name, Int, lo, hi, def, Linear, 1.0f, "", "")
    #define CTX_BOOL(id, name, def)                       X (id, name, Bool, 0, 1, def, Linear, 1.0f, "", "")
    #define CTX_CHOICE(id, name, hi, def, list)           X (id, name, Choice, 0, hi, def, Linear, 1.0f, "", list)

    #define CTX_ENV(n, label, a, h, d, s, r) \
        CTX_LOG   (env##n##_a, label " Attack",  0.1f, 10000.0f, a, "ms") \
        CTX_SKEW  (env##n##_h, label " Hold",    0.0f, 10000.0f, h, 0.25f, "ms") \
        CTX_LOG   (env##n##_d, label " Decay",   0.1f, 10000.0f, d, "ms") \
        CTX_FLOAT (env##n##_s, label " Sustain", 0.0f, 1.0f, s, "") \
        CTX_LOG   (env##n##_r, label " Release", 0.1f, 10000.0f, r, "ms") \
        CTX_FLOAT (env##n##_curve, label " Curve", 0.0f, 1.0f, 0.6f, "")

    #define CTX_SYNC_LIST "Off|8 bars|4 bars|2 bars|1 bar|1/2|1/4|1/8|1/16|1/32|1/2T|1/4T|1/8T|1/16T|1/4D|1/8D|1/16D"

    #define CTX_LFO(n) \
        CTX_LOG    (lfo##n##_rate, "LFO " #n " Rate", 0.01f, 40.0f, 1.0f, "Hz") \
        CTX_CHOICE (lfo##n##_sync, "LFO " #n " Sync", 16, 0, CTX_SYNC_LIST) \
        CTX_CHOICE (lfo##n##_mode, "LFO " #n " Mode", 2, 0, "Retrigger|Free|One-shot")

    #define CTX_PARAMETERS \
        CTX_FLOAT  (master_gain, "Master Gain", -60.0f, 6.0f, -6.0f, "dB") \
        CTX_INT    (polyphony, "Max Voices", 1, 16, 8) \
        CTX_CHOICE (oversampling, "Quality", 2, 1, "1x|2x|4x") \
        CTX_SKEW   (glide_time, "Portamento", 0.0f, 2000.0f, 0.0f, 0.3f, "ms") \
        CTX_INT    (bend_range, "Pitch Bend Range", 1, 48, 2) \
        CTX_BOOL   (mpe_enable, "MPE", 0) \
        CTX_FLOAT  (voice_pan, "Pan", -1.0f, 1.0f, 0.0f, "") \
        \
        CTX_BOOL   (arp_enable, "Arpeggiator On", 0) \
        CTX_CHOICE (arp_mode, "Arp Mode", 5, 0, "Up|Down|Up and down|As played|Random|Chord") \
        CTX_CHOICE (arp_rate, "Arp Rate", 9, 2, "1/4|1/8|1/16|1/32|1/4T|1/8T|1/16T|1/4D|1/8D|1/16D") \
        CTX_INT    (arp_octaves, "Arp Octaves", 1, 4, 1) \
        CTX_FLOAT  (arp_gate, "Arp Gate", 0.05f, 1.0f, 0.5f, "") \
        CTX_FLOAT  (arp_swing, "Arp Swing", 0.0f, 1.0f, 0.0f, "") \
        CTX_INT    (arp_steps, "Arp Steps", 1, 16, 16) \
        CTX_BOOL   (arp_hold, "Arp Hold", 0) \
        \
        CTX_BOOL   (engA_enable, "Additive On", 1) \
        CTX_FLOAT  (engA_level, "Additive Level", 0.0f, 1.0f, 0.8f, "") \
        CTX_INT    (engA_octave, "Additive Octave", -3, 3, 0) \
        CTX_INT    (engA_semi, "Additive Semitone", -12, 12, 0) \
        CTX_FLOAT  (engA_fine, "Additive Fine", -100.0f, 100.0f, 0.0f, "ct") \
        CTX_INT    (engA_partials, "Active Partials", 16, 512, 256) \
        CTX_FLOAT  (engA_odd_even, "Odd/Even Balance", -1.0f, 1.0f, 0.0f, "") \
        CTX_FLOAT  (engA_prism, "Spectral Prism", -1.0f, 1.0f, 0.0f, "") \
        CTX_SKEW   (engA_blur, "Harmonic Blur", 0.0f, 1.0f, 0.0f, 0.5f, "") \
        CTX_FLOAT  (engA_morph, "Spectral Morph", 0.0f, 1.0f, 0.0f, "") \
        CTX_INT    (engA_unison_v, "Spectral Unison", 1, 8, 1) \
        CTX_SKEW   (engA_unison_det, "Spectral Detune", 0.0f, 1.0f, 0.2f, 0.5f, "") \
        CTX_FLOAT  (engA_unison_wid, "Spectral Width", 0.0f, 1.0f, 0.8f, "") \
        \
        CTX_BOOL   (engB_enable, "WT/FM On", 1) \
        CTX_FLOAT  (engB_level, "WT/FM Level", 0.0f, 1.0f, 0.8f, "") \
        CTX_INT    (engB_octave, "WT/FM Octave", -3, 3, 0) \
        CTX_INT    (engB_semi, "WT/FM Semitone", -12, 12, 0) \
        CTX_FLOAT  (engB_fine, "WT/FM Fine", -100.0f, 100.0f, 0.0f, "ct") \
        CTX_FLOAT  (engB_wt_pos, "WT Position", 0.0f, 1.0f, 0.0f, "") \
        CTX_CHOICE (engB_warp_mode, "Warp Mode", 5, 1, "None|PM|FM|AM|RM|Sync") \
        CTX_FLOAT  (engB_warp_amt, "Warp Amount", 0.0f, 1.0f, 0.0f, "") \
        CTX_INT    (engB_unison_v, "WT Unison Voices", 1, 16, 1) \
        CTX_SKEW   (engB_unison_det, "WT Unison Detune", 0.0f, 1.0f, 0.2f, 0.5f, "") \
        CTX_FLOAT  (engB_unison_wid, "WT Unison Width", 0.0f, 1.0f, 0.8f, "") \
        \
        CTX_SKEW   (xmod_a_to_b_pm, "A -> B Phase Mod", 0.0f, 1.0f, 0.0f, 0.5f, "") \
        CTX_FLOAT  (xmod_a_to_b_am, "A -> B Amp Mod", 0.0f, 1.0f, 0.0f, "") \
        CTX_FLOAT  (xmod_b_to_a_am, "B -> A Amp Mod", 0.0f, 1.0f, 0.0f, "") \
        CTX_CHOICE (mix_mode, "Parallel Mix Mode", 1, 0, "Blend|Crossover Split") \
        CTX_LOG    (split_freq, "Crossover Freq", 40.0f, 2000.0f, 200.0f, "Hz") \
        \
        CTX_FLOAT  (sub_level, "Sub Level", 0.0f, 1.0f, 0.0f, "") \
        CTX_CHOICE (sub_shape, "Sub Shape", 2, 0, "Sine|Triangle|Square") \
        CTX_CHOICE (sub_octave, "Sub Octave", 2, 1, "Same octave|1 octave down|2 octaves down") \
        CTX_BOOL   (sub_direct, "Sub Skips Filters", 1) \
        CTX_SKEW   (noise_level, "Noise Level", 0.0f, 1.0f, 0.0f, 0.5f, "") \
        CTX_FLOAT  (noise_color, "Noise Color", -1.0f, 1.0f, 0.0f, "") \
        \
        CTX_BOOL   (flt1_enable, "Filter 1 On", 1) \
        CTX_CHOICE (flt1_type, "Filter 1 Mode", 8, 1, "LP12|LP24|BP|HP|Notch|Ladder|Comb|Comb odd|Formant") \
        CTX_LOG    (flt1_cutoff, "Filter 1 Cutoff", 20.0f, 20000.0f, 12000.0f, "Hz") \
        CTX_FLOAT  (flt1_res, "Filter 1 Resonance", 0.0f, 1.0f, 0.15f, "") \
        CTX_FLOAT  (flt1_drive, "Filter 1 Drive", 0.0f, 24.0f, 0.0f, "dB") \
        CTX_FLOAT  (flt1_keytrack, "Filter 1 Keytrack", 0.0f, 1.0f, 0.0f, "") \
        CTX_CHOICE (flt_routing, "Filter Routing", 1, 0, "Serial|Parallel") \
        CTX_BOOL   (flt2_enable, "Color Resonator On", 0) \
        CTX_CHOICE (flt2_scale, "Resonator Scale", 3, 2, "Chromatic|Major|Minor|Fifths") \
        CTX_LOG    (flt2_q, "Resonator Q", 5.0f, 80.0f, 25.0f, "") \
        CTX_FLOAT  (flt2_mix, "Resonator Mix", 0.0f, 1.0f, 0.5f, "") \
        \
        CTX_ENV (1, "Amp Env", 2.0f, 0.0f, 200.0f, 0.8f, 150.0f) \
        CTX_ENV (2, "Env 2",   5.0f, 0.0f, 300.0f, 0.0f, 200.0f) \
        CTX_ENV (3, "Env 3",   5.0f, 0.0f, 300.0f, 0.0f, 200.0f) \
        CTX_LFO (1) CTX_LFO (2) CTX_LFO (3) CTX_LFO (4) \
        \
        CTX_FLOAT (macro_1, "Macro 1", 0.0f, 1.0f, 0.0f, "") \
        CTX_FLOAT (macro_2, "Macro 2", 0.0f, 1.0f, 0.0f, "") \
        CTX_FLOAT (macro_3, "Macro 3", 0.0f, 1.0f, 0.0f, "") \
        CTX_FLOAT (macro_4, "Macro 4", 0.0f, 1.0f, 0.0f, "") \
        CTX_FLOAT (macro_5, "Macro 5", 0.0f, 1.0f, 0.0f, "") \
        CTX_FLOAT (macro_6, "Macro 6", 0.0f, 1.0f, 0.0f, "") \
        CTX_FLOAT (macro_7, "Macro 7", 0.0f, 1.0f, 0.0f, "") \
        CTX_FLOAT (macro_8, "Macro 8", 0.0f, 1.0f, 0.0f, "") \
        \
        CTX_BOOL   (dist_enable, "Distortion On", 0) \
        CTX_CHOICE (dist_mode, "Distortion Mode", 3, 0, "Soft|Hard|Fold|Crush") \
        CTX_FLOAT  (dist_drive, "Distortion Drive", 0.0f, 36.0f, 9.0f, "dB") \
        CTX_FLOAT  (dist_mix, "Distortion Mix", 0.0f, 1.0f, 1.0f, "") \
        CTX_BOOL   (ott_enable, "OTT On", 0) \
        CTX_FLOAT  (ott_depth, "OTT Depth", 0.0f, 1.0f, 0.5f, "") \
        CTX_LOG    (ott_time, "OTT Time", 0.1f, 10.0f, 1.0f, "x") \
        CTX_FLOAT  (ott_gain, "OTT Output", -24.0f, 12.0f, 0.0f, "dB") \
        CTX_BOOL   (chorus_enable, "Chorus On", 0) \
        CTX_LOG    (chorus_rate, "Chorus Rate", 0.05f, 8.0f, 0.5f, "Hz") \
        CTX_FLOAT  (chorus_depth, "Chorus Depth", 0.0f, 1.0f, 0.5f, "") \
        CTX_FLOAT  (chorus_mix, "Chorus Mix", 0.0f, 1.0f, 0.5f, "") \
        CTX_BOOL   (delay_enable, "Delay On", 0) \
        CTX_LOG    (delay_time, "Delay Time", 30.0f, 2000.0f, 375.0f, "ms") \
        CTX_CHOICE (delay_sync, "Delay Sync", 16, 0, CTX_SYNC_LIST) \
        CTX_FLOAT  (delay_feedback, "Delay Feedback", 0.0f, 0.95f, 0.4f, "") \
        CTX_FLOAT  (delay_blur, "Delay Blur", 0.0f, 1.0f, 0.3f, "") \
        CTX_FLOAT  (delay_mix, "Delay Mix", 0.0f, 1.0f, 0.3f, "") \
        CTX_BOOL   (reverb_enable, "Reverb On", 0) \
        CTX_FLOAT  (reverb_size, "Reverb Size", 0.0f, 1.0f, 0.6f, "") \
        CTX_LOG    (reverb_decay, "Reverb Decay", 0.2f, 20.0f, 2.5f, "s") \
        CTX_FLOAT  (reverb_damp, "Reverb Damping", 0.0f, 1.0f, 0.4f, "") \
        CTX_FLOAT  (reverb_mix, "Reverb Mix", 0.0f, 1.0f, 0.25f, "") \
        CTX_BOOL   (eq_enable, "EQ On", 0) \
        CTX_LOG    (eq_low_freq, "EQ Low Frequency", 20.0f, 20000.0f, 100.0f, "Hz") \
        CTX_FLOAT  (eq_low_gain, "EQ Low Gain", -18.0f, 18.0f, 0.0f, "dB") \
        CTX_LOG    (eq_mid1_freq, "EQ Low Mid Frequency", 20.0f, 20000.0f, 400.0f, "Hz") \
        CTX_FLOAT  (eq_mid1_gain, "EQ Low Mid Gain", -18.0f, 18.0f, 0.0f, "dB") \
        CTX_LOG    (eq_mid1_q, "EQ Low Mid Q", 0.3f, 12.0f, 1.0f, "Q") \
        CTX_LOG    (eq_mid2_freq, "EQ High Mid Frequency", 20.0f, 20000.0f, 2500.0f, "Hz") \
        CTX_FLOAT  (eq_mid2_gain, "EQ High Mid Gain", -18.0f, 18.0f, 0.0f, "dB") \
        CTX_LOG    (eq_mid2_q, "EQ High Mid Q", 0.3f, 12.0f, 1.0f, "Q") \
        CTX_LOG    (eq_high_freq, "EQ High Frequency", 20.0f, 20000.0f, 8000.0f, "Hz") \
        CTX_FLOAT  (eq_high_gain, "EQ High Gain", -18.0f, 18.0f, 0.0f, "dB") \
        CTX_BOOL   (limiter_enable, "Limiter On", 1) \
        CTX_FLOAT  (limiter_ceiling, "Limiter Ceiling", -12.0f, 0.0f, -0.3f, "dB") \
        CTX_LOG    (limiter_release, "Limiter Release", 5.0f, 1000.0f, 80.0f, "ms")

    enum Index : int
    {
        #define X(id, name, kind, lo, hi, def, curve, skew, unit, choices) id,
        CTX_PARAMETERS
        #undef X
        kCount
    };

    inline constexpr std::array<Def, kCount> kDefs {{
        #define X(id, name, kind, lo, hi, def, curve, skew, unit, choices) \
            Def { #id, name, Kind::kind, static_cast<float> (lo), static_cast<float> (hi), \
                  static_cast<float> (def), Curve::curve, skew, unit, choices },
        CTX_PARAMETERS
        #undef X
    }};

    inline constexpr const Def& def (int index) noexcept { return kDefs[static_cast<size_t> (index)]; }

    inline float toNormalised (const Def& d, float v) noexcept
    {
        v = std::clamp (v, d.min, d.max);
        if (d.curve == Curve::Log)
            return math::log2 (v / d.min) / math::log2 (d.max / d.min);
        const float n = (v - d.min) / (d.max - d.min);
        return d.curve == Curve::Skew && n > 0.0f ? math::pow2 (d.skew * math::log2 (n)) : n;
    }

    inline float fromNormalised (const Def& d, float n) noexcept
    {
        n = std::clamp (n, 0.0f, 1.0f);
        if (d.curve == Curve::Log)
            return std::clamp (d.min * math::pow2 (n * math::log2 (d.max / d.min)), d.min, d.max);
        if (d.curve == Curve::Skew)
            n = n > 0.0f ? math::pow2 (math::log2 (n) / d.skew) : 0.0f;
        return d.min + (d.max - d.min) * n;
    }

    // Continuous parameters are ramped; switches and integers must step.
    inline constexpr bool isSmoothed (int index) noexcept { return def (index).kind == Kind::Float; }

    // Only continuous or count-like values make sense as modulation targets.
    inline constexpr bool isModulatable (int index) noexcept
    {
        if (index == polyphony || index == bend_range || index == engA_unison_v || index == engB_unison_v
            || (index >= arp_enable && index <= arp_hold) || (index >= macro_1 && index <= macro_8))
            return false;
        return def (index).kind == Kind::Float || def (index).kind == Kind::Int;
    }

    inline int indexOf (const juce::String& id)
    {
        for (int i = 0; i < kCount; ++i)
            if (id == def (i).id)
                return i;
        return -1;
    }

    // Length in quarter notes for each CTX_SYNC_LIST entry (0 = free running).
    inline constexpr std::array<float, 17> kSyncBeats { 0.0f, 32.0f, 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.25f,
        0.125f, 4.0f / 3.0f, 2.0f / 3.0f, 1.0f / 3.0f, 1.0f / 6.0f, 1.5f, 0.75f, 0.375f };

    inline constexpr std::array<float, 10> kArpBeats { 1.0f, 0.5f, 0.25f, 0.125f, 2.0f / 3.0f, 1.0f / 3.0f, 1.0f / 6.0f, 1.5f, 0.75f, 0.375f };

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::String formatValue (int index, float value);

    // Raw APVTS atomics in enum order, so the audio thread never does a string lookup.
    struct RawValues
    {
        std::array<std::atomic<float>*, kCount> ptr {};
        void attach (juce::AudioProcessorValueTreeState&);
        float operator[] (int i) const noexcept { return ptr[static_cast<size_t> (i)]->load (std::memory_order_relaxed); }
    };
}
