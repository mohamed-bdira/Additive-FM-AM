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

        float reed (int k)     { return (k % 2 == 1 ? 1.0f : 0.5f) * std::pow (static_cast<float> (k), k < 9 ? -0.7f : -1.3f); }
        float celeste (int k)  { return k == 1 ? 1.0f : k == 4 ? 0.35f : k == 10 ? 0.22f : k == 17 ? 0.1f : k == 26 ? 0.05f : 0.0f; }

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
                    { env1_a, 1 }, { env1_s, 0.9f }, { env1_r, 90 }, { engA_level, 1 }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  {},
                  { { "Tone", { { flt1_cutoff, 0.35f } } }, { "Drive", { { flt1_drive, 0.6f } } }, { "Pluck", { { env1_s, -0.85f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Color Growl", "Bass", "FM Growl", twoSines,
                  { { engA_level, 0.55f }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.35f }, { engB_wt_pos, 0.35f }, { flt2_enable, 1 }, { flt2_scale, 2 },
                    { flt2_q, 32 }, { flt2_mix, 0.6f }, { flt1_cutoff, 6000 }, { ott_enable, 1 }, { ott_depth, 0.55f }, { lfo1_sync, kEighth }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  { { S::Lfo1, engB_wt_pos, 0.3f, true }, { S::Lfo1, engB_warp_amt, 0.2f, true } },
                  { { "Tone", { { flt1_cutoff, -0.35f } } }, { "Growl", { { engB_warp_amt, 0.5f } } }, { "Chord color", { { flt2_mix, 0.4f } } }, { "Space", { { reverb_mix, 0.4f } } } }, wobble },
                { "Neuro Reese", "Bass", nullptr, nullptr,
                  { { master_gain, -7 }, { engA_partials, 160 }, { engA_unison_v, 4 }, { engA_unison_det, 0.28f }, { engB_wt_pos, 0.667f }, { engB_unison_v, 5 }, { engB_unison_det, 0.25f },
                    { mix_mode, 1 }, { split_freq, 160 }, { flt1_cutoff, 700 }, { flt1_res, 0.35f }, { flt1_drive, 10 }, { dist_enable, 1 }, { dist_drive, 10 }, { polyphony, 1 },
                    { lfo1_rate, 0.35f } },
                  { { S::Lfo1, flt1_cutoff, 0.22f, true } },
                  { { "Tone", { { flt1_cutoff, 0.4f } } }, { "Drive", { { dist_drive, 0.5f } } }, { "Detune", { { engA_unison_det, 0.5f }, { engB_unison_det, 0.5f } } }, { "Movement", { { lfo1_rate, 0.35f }, { flt1_res, 0.35f } } } } },
                { "Split Brain", "Bass", "Sync Saw", sine,
                  { { master_gain, -3 }, { mix_mode, 1 }, { split_freq, 130 }, { engA_level, 1 }, { engB_warp_mode, kSync }, { engB_warp_amt, 0.2f }, { engB_wt_pos, 0.25f }, { engB_unison_v, 3 },
                    { flt1_cutoff, 3500 }, { flt1_res, 0.3f }, { env2_d, 260 }, { polyphony, 1 } },
                  { { S::Env2, engB_warp_amt, 0.5f }, { S::Env2, flt1_cutoff, 0.25f } },
                  { { "Tone", { { flt1_cutoff, 0.25f } } }, { "Sync sweep", { { engB_warp_amt, 0.6f } } }, { "Table", { { engB_wt_pos, 0.6f } } }, { "Crossover", { { split_freq, 0.45f } } } } },
                { "Wobble Theory", "Bass", "Vowels", twoSines,
                  { { master_gain, -4 }, { engB_wt_pos, 0.3f }, { engB_warp_mode, kFM }, { engB_warp_amt, 0.12f }, { flt1_cutoff, 420 }, { flt1_res, 0.5f }, { flt1_drive, 12 }, { lfo1_sync, kEighthT },
                    { polyphony, 1 }, { ott_enable, 1 }, { ott_depth, 0.4f } },
                  { { S::Lfo1, flt1_cutoff, 0.45f }, { S::Lfo1, engB_wt_pos, 0.3f } },
                  { { "Tone", { { flt1_cutoff, 0.3f } } }, { "FM bite", { { engB_warp_amt, 0.5f } } }, { "Vowel", { { engB_wt_pos, 0.6f } } }, { "Squash", { { ott_depth, 0.6f } } } }, wobble },
                { "Rubber Axon", "Bass", nullptr, square,
                  { { master_gain, -1 }, { engA_partials, 64 }, { engB_enable, 0 }, { flt1_cutoff, 180 }, { flt1_res, 0.55f }, { env2_d, 190 }, { env1_s, 0.5f }, { env1_r, 80 }, { polyphony, 1 }, { glide_time, 25 } },
                  { { S::Env2, flt1_cutoff, 0.45f }, { S::Velocity, flt1_cutoff, 0.15f } },
                  { { "Tone", { { flt1_cutoff, 0.35f } } }, { "Resonance", { { flt1_res, 0.4f } } }, { "Snap", { { env2_d, -0.35f } } }, { "Drive", { { flt1_drive, 0.7f } } } } },
                { "Metal Cortex", "Bass", "Digital Comb", sine,
                  { { master_gain, -8.5f }, { engA_level, 0.5f }, { engB_semi, 7 }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.28f }, { engB_wt_pos, 0.6f }, { dist_enable, 1 }, { dist_mode, 2 }, { dist_drive, 7 },
                    { flt1_cutoff, 4800 }, { env2_d, 500 } },
                  { { S::Env2, engB_warp_amt, 0.3f } },
                  { { "Tone", { { flt1_cutoff, -0.4f } } }, { "Fold", { { dist_drive, 0.4f } } }, { "Table", { { engB_wt_pos, -0.6f } } }, { "Clang", { { engB_warp_amt, 0.5f } } } } },
                { "Acid Dendrite", "Bass", nullptr, nullptr,
                  { { engB_enable, 0 }, { engA_partials, 200 }, { polyphony, 1 }, { glide_time, 60 }, { flt1_cutoff, 260 }, { flt1_res, 0.86f }, { flt1_drive, 9 }, { env2_d, 240 }, { env1_s, 0.7f },
                    { env1_r, 60 }, { dist_enable, 1 }, { dist_drive, 6 }, { delay_enable, 1 }, { delay_mix, 0 } },
                  { { S::Env2, flt1_cutoff, 0.38f }, { S::Velocity, flt1_cutoff, 0.15f } },
                  { { "Cutoff", { { flt1_cutoff, 0.4f } } }, { "Accent", { { env2_d, 0.25f }, { flt1_res, 0.12f } } }, { "Drive", { { dist_drive, 0.5f } } }, { "Echo", { { delay_mix, 0.35f } } } } },
                { "Hollow Stem", "Bass", "Pulse Width", hollow,
                  { { master_gain, -7.5f }, { engB_wt_pos, 0.2f }, { engB_level, 0.4f }, { engB_octave, -1 }, { engA_partials, 90 }, { flt1_cutoff, 1500 }, { env1_s, 0.7f }, { lfo1_rate, 0.8f }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  { { S::Lfo1, engB_wt_pos, 0.3f, true } },
                  { { "Tone", { { flt1_cutoff, 0.35f } } }, { "Hollow", { { engA_odd_even, 0.9f } } }, { "Pulse", { { engB_wt_pos, 0.6f } } }, { "Space", { { reverb_mix, 0.35f } } } } },
                { "Chord Crusher", "Bass", "FM Growl", nullptr,
                  { { master_gain, -3.5f }, { engA_level, 0.2f }, { engB_warp_mode, kFM }, { engB_warp_amt, 0.5f }, { engB_wt_pos, 0.7f }, { flt2_enable, 1 }, { flt2_q, 50 }, { flt2_mix, 0.85f }, { ott_enable, 1 },
                    { ott_depth, 0.8f }, { reverb_enable, 1 }, { reverb_mix, 0.14f }, { reverb_decay, 1.2f }, { lfo1_sync, kSixteenth } },
                  { { S::Lfo1, engB_warp_amt, 0.25f, true } },
                  { { "Tone", { { flt1_cutoff, -0.4f } } }, { "Ring time", { { flt2_q, 0.4f } } }, { "Dry growl", { { flt2_mix, -0.7f } } }, { "Space", { { reverb_mix, 0.45f } } } }, gate },
                { "Dub Synapse", "Bass", nullptr, triangle,
                  { { master_gain, -0.5f }, { engA_partials, 24 }, { engB_level, 0.25f }, { engB_wt_pos, 0.33f }, { engB_octave, -1 }, { flt1_cutoff, 600 }, { env1_a, 4 }, { env1_d, 900 }, { env1_s, 0.4f }, { polyphony, 1 },
                    { delay_enable, 1 }, { delay_sync, kEighthD }, { delay_mix, 0.14f }, { delay_blur, 0.5f } },
                  {},
                  { { "Tone", { { flt1_cutoff, 0.4f } } }, { "Echo", { { delay_mix, 0.4f } } }, { "Feedback", { { delay_mix, 0.2f }, { delay_feedback, 0.45f } } }, { "Drive", { { flt1_drive, 0.8f } } } } },
                { "Ring Leader", "Bass", "Folded Sine", twoSines,
                  { { master_gain, -7.5f }, { engB_warp_mode, kRM }, { engB_warp_amt, 0.6f }, { engB_wt_pos, 0.25f }, { engB_semi, 5 }, { flt1_cutoff, 3000 }, { flt1_drive, 6 }, { env2_d, 350 } },
                  { { S::Env2, engB_wt_pos, 0.45f } },
                  { { "Tone", { { flt1_cutoff, -0.35f } } }, { "Ring", { { engB_warp_amt, -0.6f } } }, { "Fold", { { engB_wt_pos, 0.6f } } }, { "Drive", { { flt1_drive, 0.6f } } } } },
                { "Low Memory", "Bass", nullptr, sine,
                  { { master_gain, -4.7f }, { engA_partials, 16 }, { engA_level, 1 }, { engB_wt_pos, 0 }, { engB_level, 0.3f }, { engB_warp_mode, kPM }, { env1_a, 0.5f }, { env1_d, 1600 }, { env1_s, 0 }, { env1_r, 500 }, { env2_a, 0.1f },
                    { env2_d, 45 }, { flt1_cutoff, 3000 }, { flt1_drive, 5 }, { polyphony, 1 }, { dist_enable, 1 }, { dist_mix, 0 } },
                  { { S::Env2, engB_warp_amt, 0.7f } },
                  { { "Knock", { { engB_level, 0.6f }, { env2_d, 0.15f } } }, { "Drive", { { flt1_drive, 0.7f } } }, { "Length", { { env1_d, 0.25f }, { env1_s, 0.5f } } }, { "Grit", { { dist_mix, 0.6f } } } } },
                { "Hoover State", "Bass", "Pulse Width", nullptr,
                  { { master_gain, -7.7f }, { engA_unison_v, 5 }, { engA_unison_det, 0.45f }, { engA_partials, 200 }, { engB_octave, -1 }, { engB_unison_v, 4 }, { engB_unison_det, 0.4f }, { engB_wt_pos, 0.4f }, { flt1_cutoff, 3800 },
                    { polyphony, 1 }, { glide_time, 120 }, { lfo1_rate, 3.2f }, { chorus_enable, 1 }, { chorus_mix, 0.4f }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  { { S::Lfo1, engB_wt_pos, 0.35f, true } },
                  { { "Tone", { { flt1_cutoff, 0.22f } } }, { "Detune", { { engA_unison_det, 0.45f }, { engB_unison_det, 0.45f } } }, { "Pulse speed", { { lfo1_rate, 0.25f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Fuzz Stem", "Bass", nullptr, square,
                  { { master_gain, -4.7f }, { engA_partials, 120 }, { engB_wt_pos, 0.667f }, { engB_octave, -1 }, { engB_level, 0.5f }, { flt1_cutoff, 1100 }, { flt1_res, 0.2f }, { env2_d, 320 }, { dist_enable, 1 }, { dist_drive, 20 },
                    { dist_mix, 0.7f }, { polyphony, 1 }, { env1_r, 90 } },
                  { { S::Env2, flt1_cutoff, 0.25f }, { S::Velocity, dist_drive, 0.15f } },
                  { { "Tone", { { flt1_cutoff, 0.35f } } }, { "Fuzz", { { dist_drive, 0.4f }, { dist_mix, 0.3f } } }, { "Sub", { { engB_level, 0.45f } } }, { "Pluck", { { env1_s, -0.75f } } } } },
                { "Talking Axon", "Bass", "Vowels", sine,
                  { { master_gain, -1.4f }, { engA_level, 0.7f }, { engB_wt_pos, 0.1f }, { engB_unison_v, 3 }, { engB_unison_det, 0.12f }, { mix_mode, 1 }, { split_freq, 110 }, { env2_a, 60 }, { env2_d, 420 }, { env2_s, 0.25f },
                    { flt1_cutoff, 6000 }, { flt1_drive, 8 }, { ott_enable, 1 }, { ott_depth, 0.35f }, { polyphony, 1 }, { glide_time, 35 } },
                  { { S::Env2, engB_wt_pos, 0.6f }, { S::Velocity, engB_wt_pos, 0.15f } },
                  { { "Vowel", { { engB_wt_pos, 0.5f } } }, { "Darken", { { flt1_cutoff, -0.35f } } }, { "Talk speed", { { env2_a, 0.25f }, { env2_d, 0.2f } } }, { "Squash", { { ott_depth, 0.6f } } } } },
                { "Tectonic", "Bass", "FM Growl", soft,
                  { { master_gain, -7.4f }, { engA_octave, -1 }, { engA_unison_v, 2 }, { engA_unison_det, 0.1f }, { engB_warp_mode, kFM }, { engB_warp_amt, 0.25f }, { engB_wt_pos, 0.5f }, { flt1_cutoff, 900 }, { flt1_res, 0.3f }, { flt1_drive, 14 },
                    { env1_a, 8 }, { env1_r, 250 }, { lfo1_sync, kHalf }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  { { S::Lfo1, flt1_cutoff, 0.2f, true }, { S::Lfo1, engB_wt_pos, 0.3f, true } },
                  { { "Tone", { { flt1_cutoff, 0.35f } } }, { "Pressure", { { engB_warp_amt, 0.5f } } }, { "Resonance", { { flt1_res, 0.5f } } }, { "Space", { { reverb_mix, 0.4f } } } }, wobble },

                //------------------------------------------------------------------ Lead
                { "Neon Supersaw", "Lead", nullptr, nullptr,
                  { { master_gain, -7 }, { engA_unison_v, 7 }, { engA_unison_det, 0.35f }, { engB_wt_pos, 0.667f }, { engB_unison_v, 7 }, { engB_unison_det, 0.4f }, { engB_octave, 1 }, { engB_level, 0.5f },
                    { flt1_cutoff, 14000 }, { env1_r, 260 }, { chorus_enable, 1 }, { chorus_mix, 0.3f }, { reverb_enable, 1 }, { reverb_mix, 0.2f } },
                  {},
                  { { "Darken", { { flt1_cutoff, -0.5f } } }, { "Spread", { { engA_unison_det, 0.5f }, { engB_unison_det, 0.5f } } }, { "Sub blend", { { engB_level, -0.5f }, { engA_level, 0.2f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Sync Impulse", "Lead", nullptr, sine,
                  { { master_gain, 0.5f }, { engA_level, 0.2f }, { engB_wt_pos, 0.667f }, { engB_warp_mode, kSync }, { engB_warp_amt, 0.3f }, { polyphony, 1 }, { glide_time, 50 }, { lfo1_rate, 5.5f },
                    { delay_enable, 1 }, { delay_sync, kEighth }, { delay_mix, 0.2f }, { env2_d, 700 } },
                  { { S::Env2, engB_warp_amt, 0.5f }, { S::ModWheel, engB_fine, 0.05f } },
                  { { "Sync", { { engB_warp_amt, 0.6f } } }, { "Table", { { engB_wt_pos, -0.5f } } }, { "Drive", { { flt1_drive, 0.6f } } }, { "Echo", { { delay_mix, 0.4f } } } } },
                { "Glass Whistle", "Lead", "Bell", sine,
                  { { master_gain, -0.5f }, { engA_partials, 16 }, { engB_level, 0.25f }, { engB_octave, 1 }, { polyphony, 1 }, { glide_time, 90 }, { env1_a, 30 }, { env1_s, 1 }, { env1_r, 250 }, { lfo1_rate, 5.2f },
                    { reverb_enable, 1 }, { reverb_mix, 0.3f } },
                  { { S::Lfo1, engA_fine, 0.06f, true }, { S::Lfo1, engB_fine, 0.06f, true } },
                  { { "Bell", { { engB_level, 0.6f } } }, { "Shimmer", { { engB_wt_pos, 0.8f }, { engB_level, 0.25f } } }, { "Attack", { { env1_a, 0.35f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Prism Lead", "Lead", nullptr, nullptr,
                  { { master_gain, -7.5f }, { engB_enable, 0 }, { engA_partials, 120 }, { engA_prism, 0.12f }, { engA_unison_v, 3 }, { flt1_cutoff, 8000 }, { lfo1_rate, 0.6f }, { chorus_enable, 1 }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  { { S::Lfo1, engA_prism, 0.05f, true }, { S::ModWheel, engA_prism, 0.4f } },
                  { { "Tone", { { flt1_cutoff, -0.4f } } }, { "Prism", { { engA_prism, 0.4f } } }, { "Blur", { { engA_blur, 0.9f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Voltage Vox", "Lead", "Vowels", vocal,
                  { { master_gain, -4.5f }, { engA_partials, 80 }, { engB_wt_pos, 0.1f }, { polyphony, 1 }, { glide_time, 70 }, { env1_a, 20 }, { lfo1_rate, 5.0f }, { lfo2_rate, 0.3f }, { reverb_enable, 1 }, { reverb_mix, 0.22f } },
                  { { S::Lfo2, engB_wt_pos, 0.45f }, { S::Lfo1, engA_fine, 0.05f, true }, { S::Lfo1, engB_fine, 0.05f, true } },
                  { { "Vowel", { { engB_wt_pos, 0.9f } } }, { "Thin out", { { engA_level, -0.7f } } }, { "Vibrato speed", { { lfo1_rate, 0.2f }, { lfo2_rate, 0.5f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Screamer PM", "Lead", nullptr, sine,
                  { { engA_level, 0 }, { engB_wt_pos, 0 }, { engB_octave, 1 }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.25f }, { flt1_drive, 10 }, { dist_enable, 1 }, { dist_drive, 14 },
                    { polyphony, 1 }, { glide_time, 40 }, { delay_enable, 1 }, { delay_mix, 0.2f } },
                  { { S::ModWheel, engB_warp_amt, 0.4f }, { S::Aftertouch, engB_warp_amt, 0.3f } },
                  { { "Tone", { { flt1_cutoff, -0.4f } } }, { "Scream", { { engB_warp_amt, 0.6f } } }, { "Drive", { { dist_drive, 0.5f } } }, { "Echo", { { delay_mix, 0.45f } } } } },
                { "Square Dancer", "Lead", "Pulse Width", square,
                  { { master_gain, -10 }, { engA_partials, 100 }, { engB_wt_pos, 0.3f }, { engB_fine, 7 }, { lfo1_rate, 0.9f }, { flt1_cutoff, 5000 }, { flt1_res, 0.25f }, { env2_d, 220 }, { chorus_enable, 1 }, { chorus_mix, 0 } },
                  { { S::Lfo1, engB_wt_pos, 0.35f, true }, { S::Env2, flt1_cutoff, 0.2f } },
                  { { "Tone", { { flt1_cutoff, 0.2f } } }, { "Pulse", { { engB_wt_pos, 0.6f } } }, { "Beating", { { engB_fine, 0.12f } } }, { "Chorus", { { chorus_mix, 0.6f } } } } },
                { "Fifth Element", "Lead", nullptr, fifths,
                  { { master_gain, -8 }, { engA_partials, 200 }, { engB_wt_pos, 0.667f }, { engB_semi, 7 }, { engB_level, 0.45f }, { engB_unison_v, 3 }, { env1_a, 6 }, { env1_r, 300 }, { delay_enable, 1 },
                    { delay_sync, kEighthD }, { delay_mix, 0.25f }, { delay_blur, 0.2f } },
                  {},
                  { { "Tone", { { flt1_cutoff, -0.45f } } }, { "Fifth", { { engB_level, 0.55f } } }, { "Detune", { { engB_unison_det, 0.6f }, { engB_fine, 0.07f } } }, { "Echo", { { delay_mix, 0.45f } } } } },
                { "Broken Radio", "Lead", "Digital Comb", comb,
                  { { master_gain, 0.5f }, { engA_partials, 60 }, { engB_warp_mode, kAM }, { engB_warp_amt, 0.7f }, { engB_wt_pos, 0.3f }, { engB_semi, 12 }, { flt1_type, 2 }, { flt1_cutoff, 1600 }, { flt1_res, 0.4f },
                    { dist_enable, 1 }, { dist_mode, 3 }, { dist_drive, 12 }, { dist_mix, 0.6f }, { lfo1_sync, kSixteenth }, { delay_enable, 1 }, { delay_mix, 0 } },
                  { { S::Lfo1, flt1_cutoff, 0.15f, true } },
                  { { "Tuning", { { flt1_cutoff, 0.25f } } }, { "Crush", { { dist_drive, 0.6f }, { dist_mix, 0.4f } } }, { "Interference", { { engB_warp_amt, -0.7f } } }, { "Echo", { { delay_mix, 0.4f } } } }, steps },
                { "Ferrofluid", "Lead", "Folded Sine", sine,
                  { { master_gain, 0.7f }, { engA_level, 0.35f }, { engB_wt_pos, 0.2f }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.08f }, { engB_unison_v, 2 }, { engB_unison_det, 0.1f }, { polyphony, 1 }, { glide_time, 65 }, { env1_a, 8 },
                    { env1_r, 220 }, { lfo1_rate, 0.45f }, { lfo2_rate, 5.4f }, { delay_enable, 1 }, { delay_sync, kEighthD }, { delay_mix, 0.2f }, { delay_blur, 0.4f } },
                  { { S::Lfo1, engB_wt_pos, 0.3f }, { S::ModWheel, engB_wt_pos, 0.4f }, { S::Lfo2, engB_fine, 0.03f, true } },
                  { { "Fold", { { engB_wt_pos, 0.55f } } }, { "Spikes", { { engB_warp_amt, 0.45f } } }, { "Darken", { { flt1_cutoff, -0.45f } } }, { "Echo", { { delay_mix, 0.4f } } } } },
                { "Chip Memory", "Lead", "Pulse Width", square,
                  { { master_gain, -9 }, { engA_level, 0.3f }, { engA_partials, 64 }, { engB_wt_pos, 0.5f }, { env1_a, 0.5f }, { env1_d, 300 }, { env1_s, 0.6f }, { env1_r, 60 }, { lfo1_sync, kSixteenth }, { dist_enable, 1 }, { dist_mode, 3 },
                    { dist_drive, 6 }, { dist_mix, 0.5f }, { polyphony, 4 }, { delay_enable, 1 }, { delay_mix, 0 } },
                  { { S::Lfo1, engB_wt_pos, 0.3f, true } },
                  { { "Pulse", { { engB_wt_pos, 0.45f } } }, { "Bit rot", { { dist_drive, 0.5f }, { dist_mix, 0.5f } } }, { "Decay", { { env1_s, -0.6f } } }, { "Echo", { { delay_mix, 0.4f } } } }, steps },
                { "Soft Focus", "Lead", nullptr, triangle,
                  { { master_gain, -2.4f }, { engA_partials, 48 }, { engA_unison_v, 3 }, { engA_unison_det, 0.12f }, { engB_wt_pos, 0.2f }, { engB_level, 0.35f }, { env1_a, 45 }, { env1_s, 0.9f }, { env1_r, 380 }, { flt1_cutoff, 3500 }, { polyphony, 1 },
                    { glide_time, 80 }, { lfo1_rate, 4.8f }, { reverb_enable, 1 }, { reverb_mix, 0.25f } },
                  { { S::Lfo1, engA_fine, 0.05f, true }, { S::Lfo1, engB_fine, 0.05f, true }, { S::ModWheel, flt1_cutoff, 0.2f } },
                  { { "Edge", { { engB_wt_pos, 0.45f }, { engB_level, 0.35f } } }, { "Prism", { { engA_prism, 0.25f } } }, { "Drive", { { flt1_drive, 0.8f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Hyper Arc", "Lead", "Sync Saw", nullptr,
                  { { master_gain, -5.3f }, { engA_octave, 1 }, { engA_level, 0.4f }, { engA_unison_v, 4 }, { engA_unison_det, 0.3f }, { engB_unison_v, 9 }, { engB_unison_det, 0.45f }, { engB_wt_pos, 0.15f }, { flt1_cutoff, 9000 }, { env2_d, 900 },
                    { env1_r, 320 }, { ott_enable, 1 }, { ott_depth, 0.3f }, { reverb_enable, 1 }, { reverb_mix, 0.22f } },
                  { { S::Env2, engB_wt_pos, 0.45f } },
                  { { "Darken", { { flt1_cutoff, -0.45f } } }, { "Sync", { { engB_wt_pos, 0.6f } } }, { "Spread", { { engA_unison_det, 0.5f }, { engB_unison_det, 0.45f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Copper Wire", "Lead", "Digital Comb", comb,
                  { { master_gain, 5 }, { engA_level, 1 }, { engA_partials, 150 }, { engB_wt_pos, 0.5f }, { engB_level, 0.9f }, { flt1_type, 2 }, { flt1_cutoff, 1900 }, { flt1_res, 0.35f }, { flt1_keytrack, 0.4f }, { env1_a, 3 }, { env1_r, 180 }, { env2_d, 450 },
                    { polyphony, 1 }, { glide_time, 45 }, { dist_enable, 1 }, { dist_drive, 10 }, { dist_mix, 0.5f }, { delay_enable, 1 }, { delay_mix, 0 } },
                  { { S::Env2, flt1_cutoff, 0.18f }, { S::Aftertouch, flt1_res, 0.3f } },
                  { { "Wah", { { flt1_cutoff, 0.25f } } }, { "Table", { { engB_wt_pos, -0.5f } } }, { "Drive", { { dist_drive, 0.5f }, { dist_mix, 0.4f } } }, { "Echo", { { delay_mix, 0.4f } } } } },

                //------------------------------------------------------------------ Pad
                { "Aurora Cortex", "Pad", "Harmonic Sweep", strings,
                  { { master_gain, -5 }, { engA_unison_v, 5 }, { engA_unison_det, 0.25f }, { engA_blur, 0.3f }, { engB_wt_pos, 0.2f }, { engB_level, 0.45f }, { engB_unison_v, 4 }, { env1_a, 900 }, { env1_s, 0.9f },
                    { env1_r, 1800 }, { lfo1_rate, 0.08f }, { flt1_cutoff, 5000 }, { chorus_enable, 1 }, { reverb_enable, 1 }, { reverb_size, 0.85f }, { reverb_decay, 6 }, { reverb_mix, 0.4f } },
                  { { S::Lfo1, engB_wt_pos, 0.35f, true }, { S::Lfo1, engA_odd_even, 0.3f, true } },
                  { { "Darken", { { flt1_cutoff, -0.3f } } }, { "Blur", { { engA_blur, 0.7f } } }, { "Movement", { { lfo1_rate, 0.4f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Frozen Choir", "Pad", "Vowels", vocal,
                  { { master_gain, -9 }, { engA_partials, 90 }, { engA_unison_v, 6 }, { engA_unison_det, 0.3f }, { engB_level, 0.5f }, { engB_unison_v, 6 }, { env1_a, 1200 }, { env1_r, 2200 }, { lfo1_rate, 0.12f },
                    { reverb_enable, 1 }, { reverb_decay, 8 }, { reverb_mix, 0.45f }, { reverb_size, 1 } },
                  { { S::Lfo1, engB_wt_pos, 0.6f } },
                  { { "Darken", { { flt1_cutoff, -0.3f } } }, { "Blur", { { engA_blur, 0.9f } } }, { "Table choir", { { engB_level, 0.45f }, { engA_level, -0.5f } } }, { "Swell", { { env1_a, 0.2f }, { env1_r, 0.15f } } } } },
                { "Deep Current", "Pad", nullptr, soft,
                  { { master_gain, -7.5f }, { engA_partials, 64 }, { engA_unison_v, 4 }, { engB_wt_pos, 0.33f }, { engB_octave, -1 }, { engB_level, 0.5f }, { flt1_cutoff, 900 }, { env1_a, 700 }, { env1_r, 1500 },
                    { lfo1_rate, 0.15f }, { reverb_enable, 1 }, { reverb_mix, 0.35f }, { reverb_decay, 5 } },
                  { { S::Lfo1, flt1_cutoff, 0.12f, true } },
                  { { "Surface", { { flt1_cutoff, 0.45f } } }, { "Resonance", { { flt1_res, 0.6f } } }, { "Undertow", { { engB_level, 0.5f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Spectral Drift", "Pad", "Digital Comb", comb,
                  { { master_gain, -1.5f }, { engA_prism, 0.04f }, { engA_unison_v, 4 }, { engB_level, 0.3f }, { engB_octave, 1 }, { env1_a, 1500 }, { env1_r, 2500 }, { lfo1_rate, 0.07f }, { lfo2_rate, 0.11f },
                    { flt1_cutoff, 7000 }, { delay_enable, 1 }, { delay_time, 620 }, { delay_blur, 0.8f }, { delay_feedback, 0.7f }, { delay_mix, 0.4f }, { reverb_enable, 1 }, { reverb_mix, 0.3f } },
                  { { S::Lfo1, engA_prism, 0.04f, true }, { S::Lfo2, engB_wt_pos, 0.8f } },
                  { { "Darken", { { flt1_cutoff, -0.45f } } }, { "Prism", { { engA_prism, 0.3f } } }, { "Echo", { { delay_mix, 0.4f } } }, { "Swell", { { env1_a, -0.4f } } } } },
                { "Resonant Halo", "Pad", nullptr, bright,
                  { { master_gain, -5 }, { engA_partials, 300 }, { engA_level, 0.4f }, { engB_enable, 0 }, { engA_unison_v, 3 }, { flt2_enable, 1 }, { flt2_q, 60 }, { flt2_mix, 0.9f }, { flt2_scale, 3 }, { env1_a, 800 },
                    { env1_r, 1500 }, { reverb_enable, 1 }, { reverb_mix, 0.4f }, { reverb_decay, 7 }, { lfo1_rate, 0.2f } },
                  { { S::Lfo1, engA_odd_even, 0.6f, true } },
                  { { "Darken", { { flt1_cutoff, -0.45f } } }, { "Halo", { { flt2_mix, -0.75f } } }, { "Ring time", { { flt2_q, -0.6f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Tape Strings", "Pad", nullptr, strings,
                  { { engA_partials, 180 }, { engA_unison_v, 6 }, { engA_unison_det, 0.22f }, { engB_wt_pos, 0.667f }, { engB_level, 0.4f }, { engB_unison_v, 5 }, { env1_a, 350 }, { env1_r, 700 },
                    { flt1_cutoff, 4200 }, { lfo1_rate, 0.7f }, { chorus_enable, 1 }, { chorus_depth, 0.7f }, { chorus_mix, 0.6f }, { reverb_enable, 1 }, { reverb_mix, 0.25f } },
                  { { S::Lfo1, engA_fine, 0.02f, true } },
                  { { "Tone", { { flt1_cutoff, 0.25f } } }, { "Wear", { { chorus_depth, 0.3f }, { chorus_rate, 0.35f }, { chorus_mix, 0.4f } } }, { "Section size", { { engA_unison_det, 0.45f }, { engB_unison_det, 0.45f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Breathing Machine", "Pad", "Harmonic Sweep", octaves,
                  { { master_gain, -5 }, { engB_wt_pos, 0.4f }, { engB_unison_v, 5 }, { env1_a, 400 }, { env1_r, 1200 }, { lfo1_sync, k1Bar }, { lfo2_sync, kHalf }, { flt1_cutoff, 1800 }, { reverb_enable, 1 },
                    { reverb_mix, 0.3f } },
                  { { S::Lfo1, flt1_cutoff, 0.3f, true }, { S::Lfo2, engB_wt_pos, 0.25f, true } },
                  { { "Tone", { { flt1_cutoff, 0.3f } } }, { "Table", { { engB_wt_pos, 0.5f } } }, { "Resonance", { { flt1_res, 0.6f } } }, { "Space", { { reverb_mix, 0.45f } } } }, wobble },
                { "Night Bloom", "Pad", "Organ", hollow,
                  { { master_gain, -3 }, { engA_partials, 128 }, { engB_wt_pos, 0.6f }, { engB_level, 0.5f }, { engB_fine, 6 }, { env1_a, 600 }, { env1_r, 1800 }, { env2_a, 1800 }, { env2_d, 3000 }, { flt1_cutoff, 700 },
                    { reverb_enable, 1 }, { reverb_mix, 0.4f }, { reverb_decay, 6 }, { chorus_enable, 1 } },
                  { { S::Env2, flt1_cutoff, 0.35f } },
                  { { "Bloom", { { flt1_cutoff, 0.35f } } }, { "Drawbars", { { engB_wt_pos, -0.6f } } }, { "Organ", { { engB_level, 0.4f }, { engA_level, -0.5f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Cross Talk", "Pad", "Folded Sine", soft,
                  { { master_gain, -4 }, { xmod_a_to_b_pm, 0.12f }, { xmod_b_to_a_am, 0.5f }, { engB_wt_pos, 0.1f }, { engB_octave, 1 }, { engB_level, 0.4f }, { engA_unison_v, 3 }, { env1_a, 900 }, { env1_r, 1600 },
                    { lfo1_rate, 0.1f }, { reverb_enable, 1 }, { reverb_mix, 0.35f } },
                  { { S::Lfo1, xmod_a_to_b_pm, 0.3f } },
                  { { "Darken", { { flt1_cutoff, -0.45f } } }, { "A into B", { { xmod_a_to_b_pm, 0.45f } } }, { "B into A", { { xmod_b_to_a_am, 0.5f }, { engB_level, 0.35f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Slow Glass", "Pad", "Bell", soft,
                  { { master_gain, -8.5f }, { engA_partials, 90 }, { engA_unison_v, 4 }, { engA_unison_det, 0.2f }, { engB_wt_pos, 0.1f }, { engB_level, 0.35f }, { engB_unison_v, 4 }, { env1_a, 1100 }, { env1_r, 2400 }, { lfo1_rate, 0.06f }, { flt1_cutoff, 6500 },
                    { reverb_enable, 1 }, { reverb_size, 0.9f }, { reverb_decay, 9 }, { reverb_mix, 0.42f } },
                  { { S::Lfo1, engB_wt_pos, 0.7f }, { S::Lfo1, engA_blur, 0.4f } },
                  { { "Darken", { { flt1_cutoff, -0.32f } } }, { "Glass", { { engB_level, 0.5f } } }, { "Prism", { { engA_prism, 0.12f } } }, { "Swell", { { env1_a, -0.35f } } } } },
                { "Velvet Static", "Pad", "Folded Sine", comb,
                  { { master_gain, -4.3f }, { engA_blur, 0.6f }, { engA_unison_v, 5 }, { engA_unison_det, 0.35f }, { engB_wt_pos, 0.05f }, { engB_octave, -1 }, { engB_level, 0.5f }, { env1_a, 650 }, { env1_r, 1600 }, { flt1_cutoff, 2400 }, { lfo1_rate, 0.12f },
                    { chorus_enable, 1 }, { chorus_mix, 0.5f }, { reverb_enable, 1 }, { reverb_mix, 0.3f }, { dist_enable, 1 }, { dist_mix, 0 } },
                  { { S::Lfo1, flt1_cutoff, 0.15f, true }, { S::Lfo1, engB_wt_pos, 0.2f } },
                  { { "Tone", { { flt1_cutoff, 0.28f } } }, { "Fold", { { engB_wt_pos, 0.6f } } }, { "Grit", { { dist_mix, 0.6f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Cathedral Nerve", "Pad", "Organ", organ,
                  { { master_gain, -9.7f }, { engA_partials, 24 }, { engA_unison_v, 3 }, { engA_unison_det, 0.12f }, { engB_wt_pos, 0.8f }, { engB_octave, -1 }, { engB_level, 0.5f }, { engB_unison_v, 3 }, { env1_a, 280 }, { env1_r, 1400 }, { lfo1_rate, 0.18f },
                    { reverb_enable, 1 }, { reverb_size, 1 }, { reverb_decay, 12 }, { reverb_mix, 0.5f }, { reverb_damp, 0.25f } },
                  { { S::Lfo1, engB_wt_pos, 0.25f, true } },
                  { { "Darken", { { flt1_cutoff, -0.5f } } }, { "Stops", { { engB_wt_pos, -0.7f }, { engA_odd_even, 0.8f } } }, { "Choir", { { engA_blur, 0.9f }, { engA_unison_det, 0.5f } } }, { "Swell", { { env1_a, 0.25f } } } } },
                { "Polar Morning", "Pad", "Harmonic Sweep", bright,
                  { { master_gain, -3.8f }, { engA_level, 0.35f }, { engA_partials, 220 }, { engA_odd_even, -0.5f }, { engA_unison_v, 4 }, { engB_wt_pos, 0.5f }, { engB_unison_v, 5 }, { flt1_type, 3 }, { flt1_cutoff, 260 }, { env1_a, 1300 }, { env1_r, 2000 },
                    { lfo1_rate, 0.09f }, { reverb_enable, 1 }, { reverb_decay, 7 }, { reverb_mix, 0.4f } },
                  { { S::Lfo1, engB_wt_pos, 0.35f, true }, { S::Lfo1, engA_odd_even, 0.3f, true } },
                  { { "Thin air", { { flt1_cutoff, 0.35f } } }, { "Table", { { engB_wt_pos, -0.45f } } }, { "Ice", { { engA_level, 0.5f } } }, { "Swell", { { env1_a, -0.35f } } } } },
                { "Undertow", "Pad", nullptr, hollow,
                  { { master_gain, -8.3f }, { engA_octave, -1 }, { engA_partials, 110 }, { engA_unison_v, 6 }, { engA_unison_det, 0.3f }, { engB_wt_pos, 0.667f }, { engB_octave, -1 }, { engB_unison_v, 6 }, { engB_unison_det, 0.3f }, { flt1_cutoff, 520 },
                    { flt1_res, 0.25f }, { flt1_drive, 6 }, { env1_a, 800 }, { env1_r, 1500 }, { lfo1_sync, k1Bar }, { reverb_enable, 1 }, { reverb_mix, 0.3f } },
                  { { S::Lfo1, flt1_cutoff, 0.2f, true } },
                  { { "Surface", { { flt1_cutoff, 0.4f } } }, { "Resonance", { { flt1_res, 0.55f } } }, { "Current", { { flt1_drive, 0.7f } } }, { "Space", { { reverb_mix, 0.5f } } } }, wobble },

                //------------------------------------------------------------------ Keys
                { "Neural EP", "Keys", nullptr, tines,
                  { { engA_partials, 32 }, { engB_enable, 0 }, { env1_a, 1 }, { env1_d, 1800 }, { env1_s, 0.15f }, { env1_r, 260 }, { env2_a, 0.5f }, { env2_d, 350 }, { chorus_enable, 1 },
                    { chorus_mix, 0.35f }, { flt1_cutoff, 2500 }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  { { S::Env2, flt1_cutoff, 0.2f }, { S::Velocity, flt1_cutoff, 0.2f } },
                  { { "Darken", { { flt1_cutoff, -0.22f } } }, { "Bark", { { flt1_drive, 0.8f } } }, { "Chorus", { { chorus_mix, 0.5f }, { chorus_depth, 0.4f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "FM Tines", "Keys", nullptr, sine,
                  { { master_gain, -4 }, { engA_level, 0.5f }, { engB_wt_pos, 0 }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.04f }, { env1_a, 1 }, { env1_d, 1500 }, { env1_s, 0.1f }, { env1_r, 300 }, { env2_a, 0.5f },
                    { env2_d, 500 }, { reverb_enable, 1 }, { reverb_mix, 0.15f } },
                  { { S::Env2, engB_warp_amt, 0.14f }, { S::Velocity, engB_warp_amt, 0.06f } },
                  { { "Bite", { { engB_warp_amt, 0.3f } } }, { "Body", { { engA_level, -0.5f } } }, { "Decay", { { env1_d, 0.2f }, { env1_s, 0.4f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Drawbar Lobe", "Keys", "Organ", organ,
                  { { master_gain, -11.5f }, { engA_partials, 16 }, { engB_wt_pos, 0.5f }, { engB_level, 0.35f }, { env1_a, 3 }, { env1_s, 1 }, { env1_r, 50 }, { lfo1_rate, 6.3f }, { chorus_enable, 1 }, { chorus_rate, 1.2f } },
                  { { S::ModWheel, chorus_rate, 0.4f } },
                  { { "Drawbars", { { engB_wt_pos, 0.5f }, { engA_odd_even, 0.7f } } }, { "Reeds", { { engB_level, 0.5f } } }, { "Rotor", { { chorus_rate, 0.35f }, { chorus_depth, 0.4f } } }, { "Drive", { { flt1_drive, 0.8f } } } } },
                { "Glass Bells", "Keys", "Bell", bells,
                  { { master_gain, -7 }, { engA_partials, 64 }, { engB_level, 0.3f }, { engB_octave, 1 }, { env1_a, 0.5f }, { env1_d, 3500 }, { env1_s, 0 }, { env1_r, 2500 }, { reverb_enable, 1 }, { reverb_mix, 0.35f },
                    { reverb_decay, 5 } },
                  { { S::Velocity, engB_level, 0.25f } },
                  { { "Darken", { { flt1_cutoff, -0.45f } } }, { "Detune partials", { { engA_prism, 0.2f } } }, { "Glass", { { engB_level, 0.6f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Toy Clav", "Keys", "Pulse Width", square,
                  { { master_gain, 2 }, { engA_partials, 120 }, { engB_wt_pos, 0.75f }, { flt1_type, 2 }, { flt1_cutoff, 1400 }, { flt1_res, 0.3f }, { env1_a, 0.5f }, { env1_d, 600 }, { env1_s, 0.1f }, { env1_r, 60 },
                    { env2_d, 160 }, { chorus_enable, 1 }, { chorus_mix, 0 } },
                  { { S::Env2, flt1_cutoff, 0.25f }, { S::Velocity, flt1_cutoff, 0.15f } },
                  { { "Tone", { { flt1_cutoff, 0.14f } } }, { "Pulse", { { engB_wt_pos, -0.6f } } }, { "Wah", { { flt1_res, 0.5f } } }, { "Phaser", { { chorus_mix, 0.6f } } } } },
                { "Dream Piano", "Keys", nullptr, soft,
                  { { master_gain, -5 }, { engA_partials, 70 }, { engB_wt_pos, 0.33f }, { engB_level, 0.35f }, { engB_fine, 5 }, { env1_a, 2 }, { env1_d, 2400 }, { env1_s, 0.05f }, { env1_r, 450 }, { env2_a, 0.5f },
                    { env2_d, 900 }, { flt1_cutoff, 900 }, { flt1_keytrack, 0.6f }, { delay_enable, 1 }, { delay_blur, 0.9f }, { delay_mix, 0.18f }, { reverb_enable, 1 }, { reverb_mix, 0.25f } },
                  { { S::Env2, flt1_cutoff, 0.25f }, { S::Velocity, flt1_cutoff, 0.2f } },
                  { { "Tone", { { flt1_cutoff, 0.3f } } }, { "Sustain", { { env1_s, 0.6f } } }, { "Dream", { { delay_mix, 0.4f }, { delay_feedback, 0.3f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Harpsi Code", "Keys", "Sync Saw", comb,
                  { { engB_wt_pos, 0.4f }, { engB_level, 0.5f }, { engB_octave, 1 }, { env1_a, 0.3f }, { env1_d, 900 }, { env1_s, 0 }, { env1_r, 120 }, { flt1_type, 3 }, { flt1_cutoff, 180 }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  { { S::Velocity, engB_wt_pos, 0.2f } },
                  { { "Table", { { engB_wt_pos, 0.5f } } }, { "Body", { { flt1_cutoff, 0.35f } } }, { "Ring", { { env1_d, 0.25f }, { env1_r, 0.3f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Music Box", "Keys", "Bell", octaves,
                  { { engA_octave, 1 }, { engB_octave, 2 }, { engA_partials, 32 }, { engB_level, 0.35f }, { engB_wt_pos, 0.3f }, { env1_a, 0.3f }, { env1_d, 1100 }, { env1_s, 0 }, { env1_r, 900 },
                    { reverb_enable, 1 }, { reverb_mix, 0.3f } },
                  {},
                  { { "Damp", { { env1_d, -0.18f }, { env1_r, -0.25f } } }, { "Rust", { { engA_prism, 0.15f } } }, { "Tines", { { engB_level, 0.5f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Reed Relay", "Keys", "Organ", reed,
                  { { master_gain, -10.5f }, { engA_partials, 60 }, { engA_unison_v, 2 }, { engA_unison_det, 0.1f }, { engB_wt_pos, 0.25f }, { engB_level, 0.4f }, { env1_a, 25 }, { env1_s, 0.95f }, { env1_r, 110 }, { flt1_cutoff, 4200 }, { lfo1_rate, 4.5f }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  { { S::Lfo1, engA_level, 0.06f, true }, { S::ModWheel, flt1_cutoff, 0.2f }, { S::Velocity, flt1_cutoff, 0.1f } },
                  { { "Darken", { { flt1_cutoff, -0.4f } } }, { "Stops", { { engB_wt_pos, 0.7f }, { engB_level, 0.5f } } }, { "Musette", { { engA_unison_det, 0.5f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Felt Hammer", "Keys", nullptr, soft,
                  { { master_gain, -7.8f }, { engA_partials, 40 }, { engB_wt_pos, 0.1f }, { engB_level, 0.4f }, { engB_fine, 3 }, { env1_a, 4 }, { env1_d, 2000 }, { env1_s, 0 }, { env1_r, 350 }, { env2_a, 0.5f }, { env2_d, 280 }, { flt1_cutoff, 600 },
                    { flt1_keytrack, 0.7f }, { reverb_enable, 1 }, { reverb_mix, 0.18f } },
                  { { S::Env2, flt1_cutoff, 0.18f }, { S::Velocity, flt1_cutoff, 0.22f } },
                  { { "Remove felt", { { flt1_cutoff, 0.35f } } }, { "Una corda", { { engB_level, -0.4f } } }, { "Sustain", { { env1_s, 0.5f }, { env1_r, 0.25f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Reed Piano Cell", "Keys", nullptr, reed,
                  { { master_gain, -8.4f }, { engA_partials, 28 }, { engB_wt_pos, 0 }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.03f }, { engB_level, 0.45f }, { env1_a, 1 }, { env1_d, 1300 }, { env1_s, 0.12f }, { env1_r, 160 }, { env2_a, 0.5f }, { env2_d, 240 },
                    { flt1_cutoff, 1900 }, { flt1_drive, 6 }, { lfo1_rate, 5.6f }, { chorus_enable, 1 }, { chorus_mix, 0 }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  { { S::Env2, engB_warp_amt, 0.12f }, { S::Velocity, flt1_drive, 0.3f }, { S::Lfo1, voice_pan, 0.3f, true } },
                  { { "Tone", { { flt1_cutoff, 0.3f } } }, { "Bark", { { flt1_drive, 0.7f }, { engB_warp_amt, 0.12f } } }, { "Chorus", { { chorus_mix, 0.6f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Crystal Celeste", "Keys", "Bell", celeste,
                  { { master_gain, -5 }, { engA_partials, 40 }, { engB_wt_pos, 0.5f }, { engB_level, 0.2f }, { engB_octave, 1 }, { env1_a, 0.5f }, { env1_d, 1700 }, { env1_s, 0 }, { env1_r, 1100 }, { chorus_enable, 1 }, { chorus_mix, 0.25f }, { reverb_enable, 1 },
                    { reverb_mix, 0.28f } },
                  { { S::Velocity, engB_level, 0.2f } },
                  { { "Crystal", { { engB_level, 0.55f } } }, { "Darken", { { flt1_cutoff, -0.45f } } }, { "Damp", { { env1_d, -0.25f }, { env1_r, -0.25f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Pipe Dream", "Keys", "Organ", hollow,
                  { { master_gain, -5 }, { engA_partials, 48 }, { engA_octave, 1 }, { engA_level, 0.4f }, { engB_wt_pos, 0.35f }, { engB_unison_v, 2 }, { engB_unison_det, 0.06f }, { env1_a, 35 }, { env1_s, 1 }, { env1_r, 300 }, { env2_d, 70 },
                    { reverb_enable, 1 }, { reverb_decay, 5 }, { reverb_mix, 0.32f } },
                  { { S::Env2, engA_prism, 0.1f } },
                  { { "Registration", { { engB_wt_pos, 0.6f } } }, { "Flute", { { engA_level, 0.5f } } }, { "Chiff", { { engA_prism, 0.12f } } }, { "Space", { { reverb_mix, 0.45f } } } } },

                //------------------------------------------------------------------ Pluck
                { "Laser Pluck", "Pluck", nullptr, nullptr,
                  { { master_gain, -4 }, { engA_unison_v, 3 }, { engB_wt_pos, 0.667f }, { engB_unison_v, 5 }, { flt1_cutoff, 300 }, { flt1_res, 0.4f }, { env1_a, 0.5f }, { env1_d, 400 }, { env1_s, 0 }, { env1_r, 250 },
                    { env2_a, 0.3f }, { env2_d, 170 }, { delay_enable, 1 }, { delay_sync, kEighthD }, { delay_mix, 0.25f } },
                  { { S::Env2, flt1_cutoff, 0.55f } },
                  { { "Tone", { { flt1_cutoff, 0.3f } } }, { "Snap", { { env2_d, 0.3f } } }, { "Spread", { { engA_unison_det, 0.5f }, { engB_unison_det, 0.5f } } }, { "Echo", { { delay_mix, 0.4f } } } } },
                { "Kalimba Node", "Pluck", nullptr, tines,
                  { { master_gain, -4 }, { engA_partials, 32 }, { engB_wt_pos, 0 }, { engB_warp_mode, kPM }, { engB_level, 0.4f }, { engB_octave, 1 }, { env1_a, 0.3f }, { env1_d, 550 }, { env1_s, 0 }, { env1_r, 400 },
                    { env2_d, 60 }, { reverb_enable, 1 }, { reverb_mix, 0.2f } },
                  { { S::Env2, engB_warp_amt, 0.25f } },
                  { { "Tine", { { engB_level, 0.5f } } }, { "Metal", { { engA_prism, 0.25f } } }, { "Ring", { { env1_d, 0.25f }, { env1_r, 0.2f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Color Pluck", "Pluck", "Digital Comb", bright,
                  { { master_gain, 1 }, { engA_level, 0.3f }, { engB_wt_pos, 0.5f }, { flt2_enable, 1 }, { flt2_q, 45 }, { flt2_mix, 0.8f }, { flt2_scale, 1 }, { env1_a, 0.5f }, { env1_d, 700 }, { env1_s, 0 },
                    { env1_r, 500 }, { env2_d, 90 }, { flt1_cutoff, 1500 }, { reverb_enable, 1 }, { reverb_mix, 0.22f } },
                  { { S::Env2, flt1_cutoff, 0.4f } },
                  { { "Tone", { { flt1_cutoff, 0.3f } } }, { "Ring time", { { flt2_q, -0.6f } } }, { "Chord color", { { flt2_mix, -0.7f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Nylon Circuit", "Pluck", nullptr, strings,
                  { { engA_partials, 100 }, { engB_enable, 0 }, { flt1_cutoff, 700 }, { flt1_keytrack, 0.5f }, { env1_a, 0.5f }, { env1_d, 900 }, { env1_s, 0 }, { env1_r, 220 }, { env2_d, 200 }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  { { S::Env2, flt1_cutoff, 0.35f }, { S::Velocity, flt1_cutoff, 0.15f }, { S::Env2, engA_blur, -0.3f } },
                  { { "Tone", { { flt1_cutoff, 0.35f } } }, { "Hollow", { { engA_odd_even, -1 } } }, { "Ring", { { env1_d, 0.2f }, { env1_r, 0.3f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Stutter Pluck", "Pluck", nullptr, square,
                  { { engB_wt_pos, 0.9f }, { engB_octave, 1 }, { engB_level, 0.5f }, { flt1_cutoff, 2200 }, { env1_a, 0.5f }, { env1_d, 900 }, { env1_s, 0.2f }, { env1_r, 200 }, { lfo1_sync, kQuarter },
                    { delay_enable, 1 }, { delay_sync, kSixteenth }, { delay_mix, 0.2f } },
                  { { S::Lfo1, flt1_cutoff, 0.35f, true } },
                  { { "Tone", { { flt1_cutoff, 0.2f } } }, { "Octave", { { engB_level, 0.5f } } }, { "Echo", { { delay_mix, 0.3f }, { delay_feedback, 0.4f } } }, { "Drive", { { flt1_drive, 0.7f } } } }, gate },
                { "Quartz", "Pluck", "Folded Sine", bells,
                  { { master_gain, -3.5f }, { engA_level, 0.5f }, { engA_octave, 1 }, { engB_wt_pos, 0.15f }, { env1_a, 0.3f }, { env1_d, 480 }, { env1_s, 0 }, { env1_r, 380 }, { env2_d, 120 }, { chorus_enable, 1 },
                    { reverb_enable, 1 }, { reverb_mix, 0.28f } },
                  { { S::Env2, engB_wt_pos, 0.4f } },
                  { { "Fold", { { engB_wt_pos, 0.5f } } }, { "Darken", { { flt1_cutoff, -0.45f } } }, { "Ring", { { env1_d, 0.25f }, { env1_r, 0.25f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Harp Strand", "Pluck", nullptr, strings,
                  { { master_gain, -6.8f }, { engA_partials, 80 }, { engA_unison_v, 2 }, { engA_unison_det, 0.06f }, { engB_wt_pos, 0.33f }, { engB_level, 0.3f }, { flt1_cutoff, 1400 }, { flt1_keytrack, 0.5f }, { env1_a, 0.5f }, { env1_d, 1500 }, { env1_s, 0 },
                    { env1_r, 900 }, { env2_a, 0.3f }, { env2_d, 260 }, { reverb_enable, 1 }, { reverb_mix, 0.25f } },
                  { { S::Env2, flt1_cutoff, 0.22f }, { S::Velocity, flt1_cutoff, 0.2f } },
                  { { "Tone", { { flt1_cutoff, 0.3f } } }, { "Near bridge", { { engA_odd_even, -0.9f } } }, { "Damp", { { env1_d, -0.18f }, { env1_r, -0.2f } } }, { "Space", { { reverb_mix, 0.45f } } } } },
                { "Mute Funk", "Pluck", "Digital Comb", nullptr,
                  { { master_gain, -3.3f }, { engA_partials, 70 }, { engB_wt_pos, 0.2f }, { engB_level, 0.4f }, { flt1_cutoff, 420 }, { flt1_res, 0.35f }, { flt1_drive, 6 }, { env1_a, 0.5f }, { env1_d, 180 }, { env1_s, 0 }, { env1_r, 70 }, { env2_a, 0.3f }, { env2_d, 70 }, { delay_enable, 1 }, { delay_mix, 0 } },
                  { { S::Env2, flt1_cutoff, 0.4f }, { S::Velocity, flt1_cutoff, 0.15f } },
                  { { "Darken", { { flt1_cutoff, -0.2f } } }, { "Open hand", { { env1_d, 0.25f }, { env1_r, 0.2f } } }, { "Drive", { { flt1_drive, 0.75f } } }, { "Echo", { { delay_mix, 0.4f } } } } },
                { "Water Drop", "Pluck", "Vowels", sine,
                  { { master_gain, 3 }, { engA_level, 1 }, { engA_partials, 16 }, { engB_wt_pos, 0.7f }, { engB_level, 0.25f }, { engB_octave, 1 }, { env1_a, 0.5f }, { env1_d, 220 }, { env1_s, 0 }, { env1_r, 200 }, { env2_a, 0.3f }, { env2_d, 90 },
                    { delay_enable, 1 }, { delay_time, 280 }, { delay_feedback, 0.55f }, { delay_blur, 0.6f }, { delay_mix, 0.35f }, { reverb_enable, 1 }, { reverb_mix, 0.25f } },
                  { { S::Env2, engB_wt_pos, -0.7f }, { S::Env2, engA_fine, 0.5f } },
                  { { "Ripple", { { engB_level, 0.6f } } }, { "Size", { { env1_d, 0.2f }, { env2_d, 0.2f } } }, { "Echo", { { delay_mix, 0.35f }, { delay_feedback, 0.25f } } }, { "Cave", { { reverb_mix, 0.5f } } } } },
                { "Wire Act", "Pluck", "Sync Saw", bright,
                  { { master_gain, -5 }, { engA_level, 0.4f }, { engA_partials, 256 }, { engA_prism, 0.02f }, { engB_wt_pos, 0.3f }, { engB_level, 0.4f }, { flt1_cutoff, 2600 }, { env1_a, 0.3f }, { env1_d, 800 }, { env1_s, 0 }, { env1_r, 260 }, { env2_a, 0.3f },
                    { env2_d, 130 }, { chorus_enable, 1 }, { chorus_mix, 0.3f }, { reverb_enable, 1 }, { reverb_mix, 0 } },
                  { { S::Env2, flt1_cutoff, 0.25f }, { S::Env2, engB_wt_pos, 0.3f } },
                  { { "Darken", { { flt1_cutoff, -0.35f } } }, { "Stiffness", { { engA_prism, 0.2f } } }, { "Table", { { engB_wt_pos, 0.6f }, { engB_level, 0.5f }, { engA_level, -0.35f } } }, { "Space", { { reverb_mix, 0.4f } } } } },
                { "Tin Marimba", "Pluck", nullptr, celeste,
                  { { engA_partials, 32 }, { engB_wt_pos, 0 }, { engB_warp_mode, kPM }, { engB_level, 0.4f }, { env1_a, 0.3f }, { env1_d, 420 }, { env1_s, 0 }, { env1_r, 300 }, { env2_a, 0.1f }, { env2_d, 35 }, { reverb_enable, 1 },
                    { reverb_mix, 0.15f } },
                  { { S::Env2, engB_warp_amt, 0.4f }, { S::Velocity, engB_level, 0.2f } },
                  { { "Mallet", { { env2_d, 0.2f }, { engB_warp_amt, 0.08f } } }, { "Tin", { { engA_prism, 0.2f } } }, { "Ring", { { env1_d, 0.25f }, { env1_r, 0.2f } } }, { "Space", { { reverb_mix, 0.45f } } } } },

                //------------------------------------------------------------------ Texture
                { "Prism Rain", "Texture", "Bell", comb,
                  { { master_gain, -3 }, { engA_prism, 0.3f }, { engA_unison_v, 4 }, { engB_level, 0.3f }, { engB_octave, 2 }, { env1_a, 200 }, { env1_r, 2500 }, { lfo1_sync, kSixteenth }, { lfo2_rate, 0.05f },
                    { delay_enable, 1 }, { delay_blur, 0.7f }, { delay_feedback, 0.75f }, { delay_mix, 0.45f }, { reverb_enable, 1 }, { reverb_mix, 0.4f }, { reverb_decay, 9 } },
                  { { S::Lfo1, engB_level, 0.3f, true }, { S::Lfo2, engA_prism, 0.4f, true } },
                  { { "Darken", { { flt1_cutoff, -0.45f } } }, { "Prism", { { engA_prism, 0.5f } } }, { "Rain", { { engB_level, 0.6f } } }, { "Echo", { { delay_mix, 0.4f } } } }, steps },
                { "Event Horizon", "Texture", "FM Growl", bright,
                  { { master_gain, -7.5f }, { engA_octave, -2 }, { engA_partials, 512 }, { engA_unison_v, 5 }, { engB_octave, -1 }, { engB_warp_mode, kPM }, { engB_warp_amt, 0.2f }, { flt1_cutoff, 500 }, { flt1_res, 0.4f },
                    { env1_a, 2500 }, { env1_r, 4000 }, { lfo1_rate, 0.04f }, { reverb_enable, 1 }, { reverb_size, 1 }, { reverb_decay, 14 }, { reverb_mix, 0.5f } },
                  { { S::Lfo1, flt1_cutoff, 0.3f }, { S::Lfo1, engB_warp_amt, 0.3f } },
                  { { "Open", { { flt1_cutoff, 0.4f } } }, { "Distortion", { { engB_warp_amt, 0.5f } } }, { "Pull", { { flt1_res, 0.5f } } }, { "Fuse", { { env1_a, -0.45f } } } } },
                { "Data Stream", "Texture", "Digital Comb", square,
                  { { master_gain, -1 }, { engA_level, 0.4f }, { engB_warp_mode, kRM }, { engB_warp_amt, 0.8f }, { lfo1_sync, kSixteenth }, { lfo2_sync, kEighthT }, { lfo2_mode, 1 }, { dist_enable, 1 }, { dist_mode, 3 },
                    { dist_drive, 16 }, { dist_mix, 0.4f }, { delay_enable, 1 }, { delay_sync, kEighth }, { delay_mix, 0.3f } },
                  { { S::Lfo1, engB_wt_pos, 0.8f }, { S::Lfo2, flt1_cutoff, 0.3f, true }, { S::Lfo1, engB_semi, 0.4f, true } },
                  { { "Bandwidth", { { flt1_cutoff, -0.35f } } }, { "Crush", { { dist_drive, 0.4f }, { dist_mix, 0.5f } } }, { "Signal", { { engA_level, 0.5f } } }, { "Echo", { { delay_mix, 0.4f }, { delay_feedback, 0.3f } } } }, steps },
                { "Whale Lobe", "Texture", "Vowels", sine,
                  { { master_gain, -2 }, { engA_octave, -1 }, { engB_octave, -1 }, { glide_time, 900 }, { polyphony, 2 }, { env1_a, 1100 }, { env1_r, 2600 }, { lfo1_rate, 0.13f }, { delay_enable, 1 }, { delay_time, 900 },
                    { delay_blur, 0.9f }, { delay_feedback, 0.8f }, { delay_mix, 0.4f }, { reverb_enable, 1 }, { reverb_mix, 0.45f }, { reverb_decay, 10 } },
                  { { S::Lfo1, engB_wt_pos, 0.7f }, { S::Lfo1, engA_fine, 0.3f, true } },
                  { { "Voice", { { engB_level, -0.6f } } }, { "Darken", { { flt1_cutoff, -0.45f } } }, { "Distance", { { reverb_mix, 0.45f }, { engB_level, -0.2f } } }, { "Echo", { { delay_mix, -0.35f } } } } },
                { "Static Bloom", "Texture", "Harmonic Sweep", bright,
                  { { master_gain, -3.5f }, { engA_blur, 1 }, { engA_prism, -0.5f }, { engB_warp_mode, kFM }, { engB_warp_amt, 0.6f }, { flt2_enable, 1 }, { flt2_mix, 0.6f }, { flt2_q, 70 }, { env1_a, 1600 }, { env1_r, 3000 },
                    { lfo1_rate, 0.09f }, { ott_enable, 1 }, { ott_depth, 0.35f }, { reverb_enable, 1 }, { reverb_mix, 0.4f }, { reverb_decay, 8 } },
                  { { S::Lfo1, engB_wt_pos, 0.8f }, { S::Lfo1, engA_prism, 0.2f, true } },
                  { { "Darken", { { flt1_cutoff, -0.45f } } }, { "Resonance", { { flt2_mix, 0.4f } } }, { "Static", { { engB_warp_amt, -0.6f } } }, { "Squash", { { ott_depth, 0.6f } } } } },
                { "Riser Reflex", "Texture", "Sync Saw", nullptr,
                  { { engA_unison_v, 6 }, { engA_unison_det, 0.5f }, { engB_unison_v, 8 }, { engB_unison_det, 0.5f }, { env1_a, 1500 }, { env1_s, 1 }, { env1_r, 600 }, { env2_a, 4000 }, { env2_s, 1 },
                    { flt1_cutoff, 300 }, { flt1_res, 0.4f }, { reverb_enable, 1 }, { reverb_mix, 0.3f } },
                  { { S::Env2, flt1_cutoff, 0.6f }, { S::Env2, engB_wt_pos, 0.9f }, { S::Env2, engA_octave, 0.17f }, { S::Env2, engB_octave, 0.17f } },
                  { { "Rise time", { { env2_a, -0.25f } } }, { "Peak", { { flt1_res, 0.5f } } }, { "Spread", { { engA_unison_det, 0.4f }, { engB_unison_det, 0.4f } } }, { "Space", { { reverb_mix, 0.5f } } } } },
                { "Solar Wind", "Texture", "Harmonic Sweep", bright,
                  { { master_gain, 2 }, { engA_level, 0.4f }, { engA_partials, 400 }, { engA_prism, 0.8f }, { engA_unison_v, 6 }, { engA_unison_det, 0.8f }, { engB_level, 0.25f }, { engB_unison_v, 8 }, { engB_unison_det, 0.7f }, { flt1_type, 2 }, { flt1_cutoff, 1800 },
                    { flt1_res, 0.3f }, { env1_a, 2000 }, { env1_r, 3500 }, { lfo1_rate, 0.07f }, { lfo2_rate, 0.13f }, { reverb_enable, 1 }, { reverb_decay, 10 }, { reverb_mix, 0.45f } },
                  { { S::Lfo1, flt1_cutoff, 0.25f, true }, { S::Lfo2, engA_prism, 0.2f, true } },
                  { { "Gust", { { flt1_cutoff, 0.3f } } }, { "Focus", { { flt1_res, 0.5f } } }, { "Calm", { { engA_prism, -0.38f } } }, { "Swell", { { env1_a, -0.4f } } } } },
                { "Insect Choir", "Texture", "Digital Comb", bells,
                  { { master_gain, 2.6f }, { engA_octave, 2 }, { engA_level, 0.5f }, { engB_octave, 2 }, { engB_warp_mode, kRM }, { engB_warp_amt, 0.7f }, { engB_level, 0.4f }, { env1_a, 400 }, { env1_r, 1200 }, { lfo1_rate, 11 }, { lfo2_rate, 0.21f }, { delay_enable, 1 },
                    { delay_time, 170 }, { delay_feedback, 0.6f }, { delay_blur, 0.6f }, { delay_mix, 0.35f }, { reverb_enable, 1 }, { reverb_mix, 0.3f } },
                  { { S::Lfo1, engB_level, 0.4f, true }, { S::Lfo2, engB_wt_pos, 0.9f }, { S::Lfo2, lfo1_rate, 0.15f, true } },
                  { { "Darken", { { flt1_cutoff, -0.2f } } }, { "Swarm", { { engB_unison_det, 0.6f }, { engA_prism, 0.25f } } }, { "Wings", { { lfo1_rate, 0.12f }, { engB_level, 0.4f } } }, { "Distance", { { reverb_mix, 0.5f } } } }, gate },
                { "Broken Satellite", "Texture", "FM Growl", tines,
                  { { master_gain, 3.4f }, { engA_partials, 40 }, { engB_warp_mode, kSync }, { engB_warp_amt, 0.4f }, { engB_level, 0.45f }, { lfo1_sync, kEighth }, { lfo2_rate, 0.17f }, { env1_a, 60 }, { env1_r, 1800 }, { flt1_type, 2 }, { flt1_cutoff, 2200 },
                    { flt1_res, 0.45f }, { delay_enable, 1 }, { delay_sync, kEighthD }, { delay_feedback, 0.7f }, { delay_mix, 0.4f }, { reverb_enable, 1 }, { reverb_mix, 0.3f }, { dist_enable, 1 }, { dist_mix, 0 } },
                  { { S::Lfo1, engB_warp_amt, 0.6f }, { S::Lfo2, flt1_cutoff, 0.3f, true }, { S::Lfo1, engB_wt_pos, 0.5f } },
                  { { "Tuning", { { flt1_cutoff, -0.3f } } }, { "Telemetry", { { engB_level, 0.5f } } }, { "Data loss", { { dist_mix, 0.7f } } }, { "Orbit", { { delay_mix, 0.4f } } } }, steps },
                { "Submerged City", "Texture", "Organ", soft,
                  { { master_gain, -5 }, { engA_octave, -1 }, { engA_partials, 100 }, { engA_unison_v, 5 }, { engA_blur, 0.8f }, { engB_wt_pos, 0.6f }, { engB_octave, -1 }, { engB_level, 0.4f }, { flt1_cutoff, 380 }, { flt1_res, 0.3f }, { env1_a, 1800 }, { env1_r, 3500 },
                    { lfo1_rate, 0.05f }, { flt2_enable, 1 }, { flt2_scale, 3 }, { flt2_q, 55 }, { flt2_mix, 0.45f }, { reverb_enable, 1 }, { reverb_size, 1 }, { reverb_decay, 12 }, { reverb_mix, 0.5f } },
                  { { S::Lfo1, flt1_cutoff, 0.2f, true }, { S::Lfo1, engB_wt_pos, 0.3f, true } },
                  { { "Rise", { { flt1_cutoff, 0.4f } } }, { "Bells below", { { flt2_mix, 0.5f }, { flt2_q, 0.25f } } }, { "Pressure", { { flt1_drive, 0.8f } } }, { "Swell", { { env1_a, -0.4f } } } } },
                { "Grain Elevator", "Texture", "Vowels", vocal,
                  { { master_gain, 0.3f }, { engA_partials, 160 }, { engA_blur, 0.4f }, { engA_unison_v, 4 }, { engA_unison_det, 0.4f }, { engB_level, 0.5f }, { lfo1_sync, kSixteenth }, { lfo2_rate, 0.1f }, { env1_a, 250 }, { env1_r, 1500 }, { flt1_cutoff, 3200 },
                    { delay_enable, 1 }, { delay_time, 90 }, { delay_feedback, 0.8f }, { delay_blur, 1 }, { delay_mix, 0.5f }, { reverb_enable, 1 }, { reverb_mix, 0.3f } },
                  { { S::Lfo1, engA_level, 0.5f, true }, { S::Lfo1, engB_wt_pos, 0.8f }, { S::Lfo2, flt1_cutoff, 0.2f, true } },
                  { { "Tone", { { flt1_cutoff, 0.22f } } }, { "Grain", { { delay_blur, -0.8f } } }, { "Shift", { { engA_prism, 0.3f } } }, { "Space", { { reverb_mix, 0.45f } } } }, steps },
            };
        }
    }

    const std::vector<Preset>& getPresets()
    {
        static const auto presets = build();
        return presets;
    }

    void applyModulation (const Preset& preset, SynthState& state)
    {
        int slot = 0;
        for (const auto& m : preset.mods)
            state.matrix.setSlot (slot++, { m.source, m.bipolar, static_cast<std::int16_t> (m.dest), m.depth });
        for (size_t i = 0; i < preset.macros.size(); ++i)
        {
            const auto source = static_cast<ModSource> (static_cast<size_t> (S::Macro1) + i);
            state.setMacroName (static_cast<int> (i), preset.macros[i].name);
            for (const auto& t : preset.macros[i].targets)
                state.matrix.setSlot (slot++, { source, false, static_cast<std::int16_t> (t.dest), t.depth });
        }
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

        applyModulation (preset, state);
        ++state.revision;
    }
}
