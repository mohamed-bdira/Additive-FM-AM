#include "FactoryPresets.h"
#include "DSP/Engines/FactoryWavetables.h"

namespace cortexia::factory
{
    using namespace params;
    using S = ModSource;

    namespace
    {
        // Partial shapes for Engine A
        float sine (int k)     { return k == 1 ? 1.0f : 0.0f; }
        float square (int k)   { return k % 2 == 1 ? 1.0f / static_cast<float> (k) : 0.0f; }
        float triangle (int k) { return k % 2 == 1 ? 1.0f / static_cast<float> (k * k) : 0.0f; }
        float bright (int k)   { return 1.0f / std::sqrt (static_cast<float> (k)); }
        float soft (int k)     { return std::pow (static_cast<float> (k), -1.6f); }
        float twoSines (int k) { return k == 1 ? 1.0f : k == 2 ? 0.45f : 0.0f; }
        float octaves (int k)  { return juce::isPowerOfTwo (k) ? std::pow (static_cast<float> (k), -0.6f) : 0.0f; }
        float fifths (int k)   { return juce::isPowerOfTwo (k) || (k % 3 == 0 && juce::isPowerOfTwo (k / 3)) ? std::pow (static_cast<float> (k), -0.7f) : 0.0f; }
        float bells (int k)    { return k == 1 ? 0.7f : k == 3 ? 1.0f : k == 7 ? 0.55f : k == 11 ? 0.4f : k == 18 ? 0.3f : k == 29 ? 0.18f : k == 43 ? 0.1f : 0.0f; }
        float tines (int k)    { return k == 1 ? 1.0f : k == 2 ? 0.12f : k == 4 ? 0.2f : k == 14 ? 0.16f : k == 21 ? 0.05f : 0.0f; }
        float organ (int k)    { return k == 1 || k == 2 ? 0.9f : k == 3 ? 0.7f : k == 4 ? 0.5f : k == 6 ? 0.35f : k == 8 ? 0.45f : k == 12 || k == 16 ? 0.15f : 0.0f; }
        float comb (int k)     { return (0.55f + 0.45f * std::cos (static_cast<float> (k) * 0.52f)) / static_cast<float> (k); }
        float hollow (int k)   { return k == 1 ? 1.0f : k % 4 == 1 ? 1.4f / static_cast<float> (k) : 0.05f / static_cast<float> (k); }
        float vocal (int k)
        {
            const auto peak = [k] (float centre, float width) { const float d = (static_cast<float> (k) - centre) / width; return std::exp (-d * d); };
            return std::min (1.0f, 0.5f / static_cast<float> (k) + 0.9f * peak (4.0f, 1.8f) + 0.55f * peak (9.0f, 2.2f) + 0.3f * peak (21.0f, 4.0f));
        }
        float strings (int k)  { return (k % 5 == 0 ? 0.35f : 1.0f) / std::pow (static_cast<float> (k), 1.15f); }

        MsegShape wobble()  { return { { { 0.0f, 0.0f, 0.35f }, { 0.5f, 1.0f, -0.35f }, { 1.0f, 0.0f, 0.0f } } }; }
        MsegShape gate()    { return { { { 0.0f, 1.0f, 0.0f }, { 0.2f, 1.0f, 0.0f }, { 0.25f, 0.0f, 0.0f }, { 0.5f, 0.0f, 0.0f }, { 0.5f, 1.0f, 0.0f },
                                         { 0.62f, 1.0f, 0.0f }, { 0.66f, 0.0f, 0.0f }, { 0.75f, 0.0f, 0.0f }, { 0.75f, 0.8f, 0.0f }, { 0.95f, 0.8f, 0.0f }, { 1.0f, 0.0f, 0.0f } } }; }
        MsegShape steps()   { return { { { 0.0f, 0.2f, 0.0f }, { 0.25f, 0.2f, 0.0f }, { 0.25f, 0.9f, 0.0f }, { 0.5f, 0.9f, 0.0f }, { 0.5f, 0.45f, 0.0f },
                                         { 0.75f, 0.45f, 0.0f }, { 0.75f, 0.7f, 0.0f }, { 1.0f, 0.7f, 0.0f } } }; }

        // Sync choices, by position in CTX_SYNC_LIST
        constexpr float k1Bar = 4, kHalf = 5, kQuarter = 6, kEighth = 7, kSixteenth = 8, kEighthT = 12, kEighthD = 15;
        constexpr float kPM = 1, kFM = 2, kAM = 3, kRM = 4, kSync = 5;

        std::vector<Preset> build()
        {
            return {
                //------------------------------------------------------------------ Bass
                { "Synaptic Sub", "Bass", nullptr, twoSines,
                  { { master_gain, -4.5f }, { engB_enable, 0 }, { polyphony, 1 }, { glide_time, 40 }, { engA_partials, 16 }, { flt1_drive, 8 }, { flt1_cutoff, 900 },
                    { env1_a, 1 }, { env1_s, 0.9f }, { env1_r, 90 }, { engA_level, 1 } }, {} },
                { "Color Growl", "Bass", "FM Growl", twoSines,
                  { { engA_level, 0.55f }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.35f }, { engB_wt_pos, 0.35f }, { flt2_enable, 1 }, { flt2_scale, 2 },
                    { flt2_q, 32 }, { flt2_mix, 0.6f }, { flt1_cutoff, 6000 }, { ott_enable, 1 }, { ott_depth, 0.55f }, { lfo1_sync, kEighth } },
                  { { S::Lfo1, engB_wt_pos, 0.3f, true }, { S::Lfo1, engB_warp_amt, 0.2f, true }, { S::Macro1, flt2_mix, 0.4f }, { S::Macro2, engB_warp_amt, 0.5f } }, wobble },
                { "Neuro Reese", "Bass", nullptr, nullptr,
                  { { master_gain, -7 }, { engA_partials, 160 }, { engA_unison_v, 4 }, { engA_unison_det, 0.28f }, { engB_wt_pos, 0.667f }, { engB_unison_v, 5 }, { engB_unison_det, 0.25f },
                    { mix_mode, 1 }, { split_freq, 160 }, { flt1_cutoff, 700 }, { flt1_res, 0.35f }, { flt1_drive, 10 }, { dist_enable, 1 }, { dist_drive, 10 }, { polyphony, 1 },
                    { lfo1_rate, 0.35f } },
                  { { S::Lfo1, flt1_cutoff, 0.22f, true }, { S::Macro1, flt1_cutoff, 0.4f }, { S::Macro2, dist_drive, 0.5f } } },
                { "Split Brain", "Bass", "Sync Saw", sine,
                  { { master_gain, -3 }, { mix_mode, 1 }, { split_freq, 130 }, { engA_level, 1 }, { engB_warp_mode, kSync }, { engB_warp_amt, 0.2f }, { engB_wt_pos, 0.25f }, { engB_unison_v, 3 },
                    { flt1_cutoff, 3500 }, { flt1_res, 0.3f }, { env2_d, 260 }, { polyphony, 1 } },
                  { { S::Env2, engB_warp_amt, 0.5f }, { S::Env2, flt1_cutoff, 0.25f }, { S::Macro1, engB_wt_pos, 0.6f } } },
                { "Wobble Theory", "Bass", "Vowels", twoSines,
                  { { master_gain, -4 }, { engB_wt_pos, 0.3f }, { engB_warp_mode, kFM }, { engB_warp_amt, 0.12f }, { flt1_cutoff, 420 }, { flt1_res, 0.5f }, { flt1_drive, 12 }, { lfo1_sync, kEighthT },
                    { polyphony, 1 }, { ott_enable, 1 }, { ott_depth, 0.4f } },
                  { { S::Lfo1, flt1_cutoff, 0.45f }, { S::Lfo1, engB_wt_pos, 0.3f }, { S::Macro1, engB_warp_amt, 0.5f }, { S::Macro2, lfo1_rate, 0.5f } }, wobble },
                { "Rubber Axon", "Bass", nullptr, square,
                  { { master_gain, -1 }, { engA_partials, 64 }, { engB_enable, 0 }, { flt1_cutoff, 180 }, { flt1_res, 0.55f }, { env2_d, 190 }, { env1_s, 0.5f }, { env1_r, 80 }, { polyphony, 1 }, { glide_time, 25 } },
                  { { S::Env2, flt1_cutoff, 0.45f }, { S::Velocity, flt1_cutoff, 0.15f }, { S::Macro1, flt1_res, 0.4f } } },
                { "Metal Cortex", "Bass", "Digital Comb", sine,
                  { { master_gain, -8.5f }, { engA_level, 0.5f }, { engB_semi, 7 }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.28f }, { engB_wt_pos, 0.6f }, { dist_enable, 1 }, { dist_mode, 2 }, { dist_drive, 7 },
                    { flt1_cutoff, 4800 }, { env2_d, 500 } },
                  { { S::Env2, engB_warp_amt, 0.3f }, { S::Macro1, dist_drive, 0.4f }, { S::Macro2, engB_wt_pos, -0.6f } } },
                { "Acid Dendrite", "Bass", nullptr, nullptr,
                  { { engB_enable, 0 }, { engA_partials, 200 }, { polyphony, 1 }, { glide_time, 60 }, { flt1_cutoff, 260 }, { flt1_res, 0.86f }, { flt1_drive, 9 }, { env2_d, 240 }, { env1_s, 0.7f },
                    { env1_r, 60 }, { dist_enable, 1 }, { dist_drive, 6 } },
                  { { S::Env2, flt1_cutoff, 0.38f }, { S::Velocity, flt1_cutoff, 0.15f }, { S::Macro1, flt1_cutoff, 0.4f } } },
                { "Hollow Stem", "Bass", "Pulse Width", hollow,
                  { { master_gain, -7.5f }, { engB_wt_pos, 0.2f }, { engB_level, 0.4f }, { engB_octave, -1 }, { engA_partials, 90 }, { flt1_cutoff, 1500 }, { env1_s, 0.7f }, { lfo1_rate, 0.8f } },
                  { { S::Lfo1, engB_wt_pos, 0.3f, true }, { S::Macro1, flt1_cutoff, 0.4f } } },
                { "Chord Crusher", "Bass", "FM Growl", nullptr,
                  { { master_gain, -3.5f }, { engA_level, 0.2f }, { engB_warp_mode, kFM }, { engB_warp_amt, 0.5f }, { engB_wt_pos, 0.7f }, { flt2_enable, 1 }, { flt2_q, 50 }, { flt2_mix, 0.85f }, { ott_enable, 1 },
                    { ott_depth, 0.8f }, { reverb_enable, 1 }, { reverb_mix, 0.14f }, { reverb_decay, 1.2f }, { lfo1_sync, kSixteenth } },
                  { { S::Lfo1, engB_warp_amt, 0.25f, true }, { S::Macro1, flt2_q, 0.4f }, { S::Macro2, flt2_mix, -0.6f } }, gate },
                { "Dub Synapse", "Bass", nullptr, triangle,
                  { { master_gain, -0.5f }, { engA_partials, 24 }, { engB_level, 0.25f }, { engB_wt_pos, 0.33f }, { engB_octave, -1 }, { flt1_cutoff, 600 }, { env1_a, 4 }, { env1_d, 900 }, { env1_s, 0.4f }, { polyphony, 1 },
                    { delay_enable, 1 }, { delay_sync, kEighthD }, { delay_mix, 0.14f }, { delay_blur, 0.5f } },
                  { { S::Macro1, delay_mix, 0.4f }, { S::Macro2, flt1_cutoff, 0.4f } } },
                { "Ring Leader", "Bass", "Folded Sine", twoSines,
                  { { master_gain, -7.5f }, { engB_warp_mode, kRM }, { engB_warp_amt, 0.6f }, { engB_wt_pos, 0.25f }, { engB_semi, 5 }, { flt1_cutoff, 3000 }, { flt1_drive, 6 }, { env2_d, 350 } },
                  { { S::Env2, engB_wt_pos, 0.45f }, { S::Macro1, engB_warp_amt, 0.4f } } },

                //------------------------------------------------------------------ Lead
                { "Neon Supersaw", "Lead", nullptr, nullptr,
                  { { master_gain, -7 }, { engA_unison_v, 7 }, { engA_unison_det, 0.35f }, { engB_wt_pos, 0.667f }, { engB_unison_v, 7 }, { engB_unison_det, 0.4f }, { engB_octave, 1 }, { engB_level, 0.5f },
                    { flt1_cutoff, 14000 }, { env1_r, 260 }, { chorus_enable, 1 }, { chorus_mix, 0.3f }, { reverb_enable, 1 }, { reverb_mix, 0.2f } },
                  { { S::Macro1, flt1_cutoff, -0.5f }, { S::Macro2, engA_unison_det, 0.5f }, { S::Macro2, engB_unison_det, 0.5f } } },
                { "Sync Impulse", "Lead", nullptr, sine,
                  { { master_gain, 0.5f }, { engA_level, 0.2f }, { engB_wt_pos, 0.667f }, { engB_warp_mode, kSync }, { engB_warp_amt, 0.3f }, { polyphony, 1 }, { glide_time, 50 }, { lfo1_rate, 5.5f },
                    { delay_enable, 1 }, { delay_sync, kEighth }, { delay_mix, 0.2f }, { env2_d, 700 } },
                  { { S::Env2, engB_warp_amt, 0.5f }, { S::ModWheel, engB_fine, 0.05f }, { S::Macro1, engB_warp_amt, 0.6f } } },
                { "Glass Whistle", "Lead", "Bell", sine,
                  { { master_gain, -0.5f }, { engA_partials, 16 }, { engB_level, 0.25f }, { engB_octave, 1 }, { polyphony, 1 }, { glide_time, 90 }, { env1_a, 30 }, { env1_s, 1 }, { env1_r, 250 }, { lfo1_rate, 5.2f },
                    { reverb_enable, 1 }, { reverb_mix, 0.3f } },
                  { { S::Lfo1, engA_fine, 0.06f, true }, { S::Lfo1, engB_fine, 0.06f, true }, { S::Macro1, engB_level, 0.6f } } },
                { "Prism Lead", "Lead", nullptr, nullptr,
                  { { master_gain, -7.5f }, { engB_enable, 0 }, { engA_partials, 120 }, { engA_prism, 0.12f }, { engA_unison_v, 3 }, { flt1_cutoff, 8000 }, { lfo1_rate, 0.6f }, { chorus_enable, 1 } },
                  { { S::Lfo1, engA_prism, 0.05f, true }, { S::ModWheel, engA_prism, 0.4f }, { S::Macro1, engA_prism, 0.4f }, { S::Macro2, engA_blur, 0.8f } } },
                { "Voltage Vox", "Lead", "Vowels", vocal,
                  { { master_gain, -4.5f }, { engA_partials, 80 }, { engB_wt_pos, 0.1f }, { polyphony, 1 }, { glide_time, 70 }, { env1_a, 20 }, { lfo1_rate, 5.0f }, { lfo2_rate, 0.3f }, { reverb_enable, 1 }, { reverb_mix, 0.22f } },
                  { { S::Lfo2, engB_wt_pos, 0.45f }, { S::Lfo1, engA_fine, 0.05f, true }, { S::Lfo1, engB_fine, 0.05f, true }, { S::Macro1, engB_wt_pos, 0.9f } } },
                { "Screamer PM", "Lead", nullptr, sine,
                  { { engA_level, 0 }, { engB_wt_pos, 0 }, { engB_octave, 1 }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.25f }, { flt1_drive, 10 }, { dist_enable, 1 }, { dist_drive, 14 },
                    { polyphony, 1 }, { glide_time, 40 }, { delay_enable, 1 }, { delay_mix, 0.2f } },
                  { { S::ModWheel, engB_warp_amt, 0.4f }, { S::Aftertouch, engB_warp_amt, 0.3f }, { S::Macro1, engB_warp_amt, 0.6f } } },
                { "Square Dancer", "Lead", "Pulse Width", square,
                  { { master_gain, -10 }, { engA_partials, 100 }, { engB_wt_pos, 0.3f }, { engB_fine, 7 }, { lfo1_rate, 0.9f }, { flt1_cutoff, 5000 }, { flt1_res, 0.25f }, { env2_d, 220 } },
                  { { S::Lfo1, engB_wt_pos, 0.35f, true }, { S::Env2, flt1_cutoff, 0.2f }, { S::Macro1, flt1_cutoff, 0.3f } } },
                { "Fifth Element", "Lead", nullptr, fifths,
                  { { master_gain, -8 }, { engA_partials, 200 }, { engB_wt_pos, 0.667f }, { engB_semi, 7 }, { engB_level, 0.45f }, { engB_unison_v, 3 }, { env1_a, 6 }, { env1_r, 300 }, { delay_enable, 1 },
                    { delay_sync, kEighthD }, { delay_mix, 0.25f }, { delay_blur, 0.2f } },
                  { { S::Macro1, engB_level, 0.6f }, { S::Macro2, delay_mix, 0.4f } } },
                { "Broken Radio", "Lead", "Digital Comb", comb,
                  { { master_gain, 0.5f }, { engA_partials, 60 }, { engB_warp_mode, kAM }, { engB_warp_amt, 0.7f }, { engB_wt_pos, 0.3f }, { engB_semi, 12 }, { flt1_type, 2 }, { flt1_cutoff, 1600 }, { flt1_res, 0.4f },
                    { dist_enable, 1 }, { dist_mode, 3 }, { dist_drive, 12 }, { dist_mix, 0.6f }, { lfo1_sync, kSixteenth } },
                  { { S::Lfo1, flt1_cutoff, 0.15f, true }, { S::Macro1, dist_drive, 0.6f } }, steps },

                //------------------------------------------------------------------ Pad
                { "Aurora Cortex", "Pad", "Harmonic Sweep", strings,
                  { { master_gain, -5 }, { engA_unison_v, 5 }, { engA_unison_det, 0.25f }, { engA_blur, 0.3f }, { engB_wt_pos, 0.2f }, { engB_level, 0.45f }, { engB_unison_v, 4 }, { env1_a, 900 }, { env1_s, 0.9f },
                    { env1_r, 1800 }, { lfo1_rate, 0.08f }, { flt1_cutoff, 5000 }, { chorus_enable, 1 }, { reverb_enable, 1 }, { reverb_size, 0.85f }, { reverb_decay, 6 }, { reverb_mix, 0.4f } },
                  { { S::Lfo1, engB_wt_pos, 0.35f, true }, { S::Lfo1, engA_odd_even, 0.3f, true }, { S::Macro1, flt1_cutoff, -0.5f } } },
                { "Frozen Choir", "Pad", "Vowels", vocal,
                  { { master_gain, -9 }, { engA_partials, 90 }, { engA_unison_v, 6 }, { engA_unison_det, 0.3f }, { engB_level, 0.5f }, { engB_unison_v, 6 }, { env1_a, 1200 }, { env1_r, 2200 }, { lfo1_rate, 0.12f },
                    { reverb_enable, 1 }, { reverb_decay, 8 }, { reverb_mix, 0.45f }, { reverb_size, 1 } },
                  { { S::Lfo1, engB_wt_pos, 0.6f }, { S::Macro1, engA_blur, 0.9f } } },
                { "Deep Current", "Pad", nullptr, soft,
                  { { master_gain, -7.5f }, { engA_partials, 64 }, { engA_unison_v, 4 }, { engB_wt_pos, 0.33f }, { engB_octave, -1 }, { engB_level, 0.5f }, { flt1_cutoff, 900 }, { env1_a, 700 }, { env1_r, 1500 },
                    { lfo1_rate, 0.15f }, { reverb_enable, 1 }, { reverb_mix, 0.35f }, { reverb_decay, 5 } },
                  { { S::Lfo1, flt1_cutoff, 0.12f, true }, { S::Macro1, flt1_cutoff, 0.45f } } },
                { "Spectral Drift", "Pad", "Digital Comb", comb,
                  { { master_gain, -1.5f }, { engA_prism, 0.04f }, { engA_unison_v, 4 }, { engB_level, 0.3f }, { engB_octave, 1 }, { env1_a, 1500 }, { env1_r, 2500 }, { lfo1_rate, 0.07f }, { lfo2_rate, 0.11f },
                    { flt1_cutoff, 7000 }, { delay_enable, 1 }, { delay_time, 620 }, { delay_blur, 0.8f }, { delay_feedback, 0.7f }, { delay_mix, 0.4f }, { reverb_enable, 1 }, { reverb_mix, 0.3f } },
                  { { S::Lfo1, engA_prism, 0.04f, true }, { S::Lfo2, engB_wt_pos, 0.8f }, { S::Macro1, engA_prism, 0.3f }, { S::Macro2, delay_blur, 0.2f } } },
                { "Resonant Halo", "Pad", nullptr, bright,
                  { { master_gain, -5 }, { engA_partials, 300 }, { engA_level, 0.4f }, { engB_enable, 0 }, { engA_unison_v, 3 }, { flt2_enable, 1 }, { flt2_q, 60 }, { flt2_mix, 0.9f }, { flt2_scale, 3 }, { env1_a, 800 },
                    { env1_r, 1500 }, { reverb_enable, 1 }, { reverb_mix, 0.4f }, { reverb_decay, 7 }, { lfo1_rate, 0.2f } },
                  { { S::Lfo1, engA_odd_even, 0.6f, true }, { S::Macro1, flt2_mix, -0.7f } } },
                { "Tape Strings", "Pad", nullptr, strings,
                  { { engA_partials, 180 }, { engA_unison_v, 6 }, { engA_unison_det, 0.22f }, { engB_wt_pos, 0.667f }, { engB_level, 0.4f }, { engB_unison_v, 5 }, { env1_a, 350 }, { env1_r, 700 },
                    { flt1_cutoff, 4200 }, { lfo1_rate, 0.7f }, { chorus_enable, 1 }, { chorus_depth, 0.7f }, { chorus_mix, 0.6f }, { reverb_enable, 1 }, { reverb_mix, 0.25f } },
                  { { S::Lfo1, engA_fine, 0.02f, true }, { S::Macro1, flt1_cutoff, 0.3f } } },
                { "Breathing Machine", "Pad", "Harmonic Sweep", octaves,
                  { { master_gain, -5 }, { engB_wt_pos, 0.4f }, { engB_unison_v, 5 }, { env1_a, 400 }, { env1_r, 1200 }, { lfo1_sync, k1Bar }, { lfo2_sync, kHalf }, { flt1_cutoff, 1800 }, { reverb_enable, 1 },
                    { reverb_mix, 0.3f } },
                  { { S::Lfo1, flt1_cutoff, 0.3f, true }, { S::Lfo2, engB_wt_pos, 0.25f, true }, { S::Macro1, engB_wt_pos, 0.5f } }, wobble },
                { "Night Bloom", "Pad", "Organ", hollow,
                  { { master_gain, -3 }, { engA_partials, 128 }, { engB_wt_pos, 0.6f }, { engB_level, 0.5f }, { engB_fine, 6 }, { env1_a, 600 }, { env1_r, 1800 }, { env2_a, 1800 }, { env2_d, 3000 }, { flt1_cutoff, 700 },
                    { reverb_enable, 1 }, { reverb_mix, 0.4f }, { reverb_decay, 6 }, { chorus_enable, 1 } },
                  { { S::Env2, flt1_cutoff, 0.35f }, { S::Macro1, engB_wt_pos, 0.4f } } },
                { "Cross Talk", "Pad", "Folded Sine", soft,
                  { { master_gain, -4 }, { xmod_a_to_b_pm, 0.12f }, { xmod_b_to_a_am, 0.5f }, { engB_wt_pos, 0.1f }, { engB_octave, 1 }, { engB_level, 0.4f }, { engA_unison_v, 3 }, { env1_a, 900 }, { env1_r, 1600 },
                    { lfo1_rate, 0.1f }, { reverb_enable, 1 }, { reverb_mix, 0.35f } },
                  { { S::Lfo1, xmod_a_to_b_pm, 0.3f }, { S::Macro1, xmod_a_to_b_pm, 0.4f }, { S::Macro2, xmod_b_to_a_am, 0.5f } } },

                //------------------------------------------------------------------ Keys
                { "Neural EP", "Keys", nullptr, tines,
                  { { engA_partials, 32 }, { engB_enable, 0 }, { env1_a, 1 }, { env1_d, 1800 }, { env1_s, 0.15f }, { env1_r, 260 }, { env2_a, 0.5f }, { env2_d, 350 }, { chorus_enable, 1 },
                    { chorus_mix, 0.35f }, { flt1_cutoff, 2500 } },
                  { { S::Env2, flt1_cutoff, 0.2f }, { S::Velocity, flt1_cutoff, 0.2f }, { S::Macro1, chorus_mix, 0.5f } } },
                { "FM Tines", "Keys", nullptr, sine,
                  { { master_gain, -4 }, { engA_level, 0.5f }, { engB_wt_pos, 0 }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.04f }, { env1_a, 1 }, { env1_d, 1500 }, { env1_s, 0.1f }, { env1_r, 300 }, { env2_a, 0.5f },
                    { env2_d, 500 }, { reverb_enable, 1 }, { reverb_mix, 0.15f } },
                  { { S::Env2, engB_warp_amt, 0.14f }, { S::Velocity, engB_warp_amt, 0.06f }, { S::Macro1, engB_warp_amt, 0.3f } } },
                { "Drawbar Lobe", "Keys", "Organ", organ,
                  { { master_gain, -11.5f }, { engA_partials, 16 }, { engB_wt_pos, 0.5f }, { engB_level, 0.35f }, { env1_a, 3 }, { env1_s, 1 }, { env1_r, 50 }, { lfo1_rate, 6.3f }, { chorus_enable, 1 }, { chorus_rate, 1.2f } },
                  { { S::ModWheel, chorus_rate, 0.4f }, { S::Macro1, engB_wt_pos, 0.5f }, { S::Macro2, chorus_mix, 0.4f } } },
                { "Glass Bells", "Keys", "Bell", bells,
                  { { master_gain, -7 }, { engA_partials, 64 }, { engB_level, 0.3f }, { engB_octave, 1 }, { env1_a, 0.5f }, { env1_d, 3500 }, { env1_s, 0 }, { env1_r, 2500 }, { reverb_enable, 1 }, { reverb_mix, 0.35f },
                    { reverb_decay, 5 } },
                  { { S::Macro1, engA_prism, 0.2f }, { S::Velocity, engB_level, 0.25f } } },
                { "Toy Clav", "Keys", "Pulse Width", square,
                  { { master_gain, 2 }, { engA_partials, 120 }, { engB_wt_pos, 0.75f }, { flt1_type, 2 }, { flt1_cutoff, 1400 }, { flt1_res, 0.3f }, { env1_a, 0.5f }, { env1_d, 600 }, { env1_s, 0.1f }, { env1_r, 60 },
                    { env2_d, 160 } },
                  { { S::Env2, flt1_cutoff, 0.25f }, { S::Velocity, flt1_cutoff, 0.15f }, { S::Macro1, engB_wt_pos, -0.6f } } },
                { "Dream Piano", "Keys", nullptr, soft,
                  { { master_gain, -5 }, { engA_partials, 70 }, { engB_wt_pos, 0.33f }, { engB_level, 0.35f }, { engB_fine, 5 }, { env1_a, 2 }, { env1_d, 2400 }, { env1_s, 0.05f }, { env1_r, 450 }, { env2_a, 0.5f },
                    { env2_d, 900 }, { flt1_cutoff, 900 }, { flt1_keytrack, 0.6f }, { delay_enable, 1 }, { delay_blur, 0.9f }, { delay_mix, 0.18f }, { reverb_enable, 1 }, { reverb_mix, 0.25f } },
                  { { S::Env2, flt1_cutoff, 0.25f }, { S::Velocity, flt1_cutoff, 0.2f }, { S::Macro1, delay_mix, 0.4f } } },
                { "Harpsi Code", "Keys", "Sync Saw", comb,
                  { { engB_wt_pos, 0.4f }, { engB_level, 0.5f }, { engB_octave, 1 }, { env1_a, 0.3f }, { env1_d, 900 }, { env1_s, 0 }, { env1_r, 120 }, { flt1_type, 3 }, { flt1_cutoff, 180 } },
                  { { S::Velocity, engB_wt_pos, 0.2f }, { S::Macro1, engB_wt_pos, 0.5f } } },
                { "Music Box", "Keys", "Bell", octaves,
                  { { engA_octave, 1 }, { engB_octave, 2 }, { engA_partials, 32 }, { engB_level, 0.35f }, { engB_wt_pos, 0.3f }, { env1_a, 0.3f }, { env1_d, 1100 }, { env1_s, 0 }, { env1_r, 900 },
                    { reverb_enable, 1 }, { reverb_mix, 0.3f } },
                  { { S::Macro1, engB_wt_pos, 0.6f } } },

                //------------------------------------------------------------------ Pluck
                { "Laser Pluck", "Pluck", nullptr, nullptr,
                  { { master_gain, -4 }, { engA_unison_v, 3 }, { engB_wt_pos, 0.667f }, { engB_unison_v, 5 }, { flt1_cutoff, 300 }, { flt1_res, 0.4f }, { env1_a, 0.5f }, { env1_d, 400 }, { env1_s, 0 }, { env1_r, 250 },
                    { env2_a, 0.3f }, { env2_d, 170 }, { delay_enable, 1 }, { delay_sync, kEighthD }, { delay_mix, 0.25f } },
                  { { S::Env2, flt1_cutoff, 0.55f }, { S::Macro1, env2_d, 0.3f }, { S::Macro2, delay_mix, 0.4f } } },
                { "Kalimba Node", "Pluck", nullptr, tines,
                  { { master_gain, -4 }, { engA_partials, 32 }, { engB_wt_pos, 0 }, { engB_warp_mode, kPM }, { engB_level, 0.4f }, { engB_octave, 1 }, { env1_a, 0.3f }, { env1_d, 550 }, { env1_s, 0 }, { env1_r, 400 },
                    { env2_d, 60 }, { reverb_enable, 1 }, { reverb_mix, 0.2f } },
                  { { S::Env2, engB_warp_amt, 0.25f }, { S::Macro1, engA_prism, 0.25f } } },
                { "Color Pluck", "Pluck", "Digital Comb", bright,
                  { { master_gain, 1 }, { engA_level, 0.3f }, { engB_wt_pos, 0.5f }, { flt2_enable, 1 }, { flt2_q, 45 }, { flt2_mix, 0.8f }, { flt2_scale, 1 }, { env1_a, 0.5f }, { env1_d, 700 }, { env1_s, 0 },
                    { env1_r, 500 }, { env2_d, 90 }, { flt1_cutoff, 1500 }, { reverb_enable, 1 }, { reverb_mix, 0.22f } },
                  { { S::Env2, flt1_cutoff, 0.4f }, { S::Macro1, flt2_q, -0.6f } } },
                { "Nylon Circuit", "Pluck", nullptr, strings,
                  { { engA_partials, 100 }, { engB_enable, 0 }, { flt1_cutoff, 700 }, { flt1_keytrack, 0.5f }, { env1_a, 0.5f }, { env1_d, 900 }, { env1_s, 0 }, { env1_r, 220 }, { env2_d, 200 } },
                  { { S::Env2, flt1_cutoff, 0.35f }, { S::Velocity, flt1_cutoff, 0.15f }, { S::Env2, engA_blur, -0.3f }, { S::Macro1, engA_odd_even, -1.0f } } },
                { "Stutter Pluck", "Pluck", nullptr, square,
                  { { engB_wt_pos, 0.9f }, { engB_octave, 1 }, { engB_level, 0.5f }, { flt1_cutoff, 2200 }, { env1_a, 0.5f }, { env1_d, 900 }, { env1_s, 0.2f }, { env1_r, 200 }, { lfo1_sync, kQuarter },
                    { delay_enable, 1 }, { delay_sync, kSixteenth }, { delay_mix, 0.2f } },
                  { { S::Lfo1, flt1_cutoff, 0.35f, true }, { S::Macro1, delay_feedback, 0.4f } }, gate },
                { "Quartz", "Pluck", "Folded Sine", bells,
                  { { master_gain, -3.5f }, { engA_level, 0.5f }, { engA_octave, 1 }, { engB_wt_pos, 0.15f }, { env1_a, 0.3f }, { env1_d, 480 }, { env1_s, 0 }, { env1_r, 380 }, { env2_d, 120 }, { chorus_enable, 1 },
                    { reverb_enable, 1 }, { reverb_mix, 0.28f } },
                  { { S::Env2, engB_wt_pos, 0.4f }, { S::Macro1, engB_wt_pos, 0.5f } } },

                //------------------------------------------------------------------ Texture
                { "Prism Rain", "Texture", "Bell", comb,
                  { { master_gain, -3 }, { engA_prism, 0.3f }, { engA_unison_v, 4 }, { engB_level, 0.3f }, { engB_octave, 2 }, { env1_a, 200 }, { env1_r, 2500 }, { lfo1_sync, kSixteenth }, { lfo2_rate, 0.05f },
                    { delay_enable, 1 }, { delay_blur, 0.7f }, { delay_feedback, 0.75f }, { delay_mix, 0.45f }, { reverb_enable, 1 }, { reverb_mix, 0.4f }, { reverb_decay, 9 } },
                  { { S::Lfo1, engB_level, 0.3f, true }, { S::Lfo2, engA_prism, 0.4f, true }, { S::Macro1, engA_prism, 0.5f } }, steps },
                { "Event Horizon", "Texture", "FM Growl", bright,
                  { { master_gain, -7.5f }, { engA_octave, -2 }, { engA_partials, 512 }, { engA_unison_v, 5 }, { engB_octave, -1 }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.2f }, { flt1_cutoff, 500 }, { flt1_res, 0.4f },
                    { env1_a, 2500 }, { env1_r, 4000 }, { lfo1_rate, 0.04f }, { reverb_enable, 1 }, { reverb_size, 1 }, { reverb_decay, 14 }, { reverb_mix, 0.5f } },
                  { { S::Lfo1, flt1_cutoff, 0.3f }, { S::Lfo1, engB_warp_amt, 0.3f }, { S::Macro1, flt1_cutoff, 0.4f } } },
                { "Data Stream", "Texture", "Digital Comb", square,
                  { { master_gain, -1 }, { engA_level, 0.4f }, { engB_warp_mode, kRM }, { engB_warp_amt, 0.8f }, { lfo1_sync, kSixteenth }, { lfo2_sync, kEighthT }, { lfo2_mode, 1 }, { dist_enable, 1 }, { dist_mode, 3 },
                    { dist_drive, 16 }, { dist_mix, 0.4f }, { delay_enable, 1 }, { delay_sync, kEighth }, { delay_mix, 0.3f } },
                  { { S::Lfo1, engB_wt_pos, 0.8f }, { S::Lfo2, flt1_cutoff, 0.3f, true }, { S::Lfo1, engB_semi, 0.4f, true }, { S::Macro1, dist_drive, 0.4f } }, steps },
                { "Whale Lobe", "Texture", "Vowels", sine,
                  { { master_gain, -2 }, { engA_octave, -1 }, { engB_octave, -1 }, { glide_time, 900 }, { polyphony, 2 }, { env1_a, 1100 }, { env1_r, 2600 }, { lfo1_rate, 0.13f }, { delay_enable, 1 }, { delay_time, 900 },
                    { delay_blur, 0.9f }, { delay_feedback, 0.8f }, { delay_mix, 0.4f }, { reverb_enable, 1 }, { reverb_mix, 0.45f }, { reverb_decay, 10 } },
                  { { S::Lfo1, engB_wt_pos, 0.7f }, { S::Lfo1, engA_fine, 0.3f, true }, { S::Macro1, engB_level, -0.6f } } },
                { "Static Bloom", "Texture", "Harmonic Sweep", bright,
                  { { master_gain, -3.5f }, { engA_blur, 1 }, { engA_prism, -0.5f }, { engB_warp_mode, kFM }, { engB_warp_amt, 0.6f }, { flt2_enable, 1 }, { flt2_mix, 0.6f }, { flt2_q, 70 }, { env1_a, 1600 }, { env1_r, 3000 },
                    { lfo1_rate, 0.09f }, { ott_enable, 1 }, { ott_depth, 0.35f }, { reverb_enable, 1 }, { reverb_mix, 0.4f }, { reverb_decay, 8 } },
                  { { S::Lfo1, engB_wt_pos, 0.8f }, { S::Lfo1, engA_prism, 0.2f, true }, { S::Macro1, flt2_mix, 0.4f } } },
                { "Riser Reflex", "Texture", "Sync Saw", nullptr,
                  { { engA_unison_v, 6 }, { engA_unison_det, 0.5f }, { engB_unison_v, 8 }, { engB_unison_det, 0.5f }, { env1_a, 1500 }, { env1_s, 1 }, { env1_r, 600 }, { env2_a, 4000 }, { env2_s, 1 },
                    { flt1_cutoff, 300 }, { flt1_res, 0.4f }, { reverb_enable, 1 }, { reverb_mix, 0.3f } },
                  { { S::Env2, flt1_cutoff, 0.6f }, { S::Env2, engB_wt_pos, 0.9f }, { S::Env2, engA_octave, 0.17f }, { S::Env2, engB_octave, 0.17f }, { S::Macro1, reverb_mix, 0.5f } } },
            };
        }
    }

    const std::vector<Preset>& getPresets()
    {
        static const auto presets = build();
        return presets;
    }

    void apply (const Preset& preset, juce::AudioProcessorValueTreeState& apvts, SynthState& state)
    {
        for (const auto& s : preset.settings)
            if (auto* p = apvts.getParameter (def (s.param).id))
                p->setValueNotifyingHost (p->convertTo0to1 (s.value));

        if (preset.partial != nullptr)
            for (int k = 1; k <= kMaxPartials; ++k)
                state.setPartial (k - 1, preset.partial (k));
        if (preset.wavetable != nullptr)
            state.loadFactoryWavetable (wavetables::indexOf (preset.wavetable));
        if (preset.lfo1 != nullptr)
            state.setMseg (0, preset.lfo1());

        int slot = 0;
        for (const auto& m : preset.mods)
            state.matrix.setSlot (slot++, { m.source, m.bipolar, static_cast<std::int16_t> (m.dest), m.depth });
        ++state.revision;
    }
}
