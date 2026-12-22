#include "Randomizer.h"
#include "DSP/Engines/FactoryWavetables.h"
#include "FactoryPresets.h"

namespace cortexia
{
    using namespace params;

    int Randomizer::sectionOf (int p) noexcept
    {
        if (p >= arp_enable && p <= arp_hold)                 return Arpeggio;
        if (p >= engA_enable && p <= engA_unison_wid)         return Additive;
        if (p >= engB_enable && p <= split_freq)              return Wavetable;
        if (p >= flt1_enable && p <= flt2_mix)                return Filters;
        if (p >= env1_a && p <= env3_curve)                   return Envelopes;
        if (p >= lfo1_rate && p <= lfo4_mode)                 return Lfos;
        if (p >= dist_enable && p <= eq_high_gain)            return Effects;
        return -1;
    }

    void Randomizer::apply (juce::AudioProcessorValueTreeState& apvts, SynthState& state, juce::Random& random) const
    {
        const auto& presets = factory::getPresets();
        std::array<const factory::Preset*, kNumSections> donors;
        for (auto& d : donors)
            d = &presets[static_cast<size_t> (random.nextInt (static_cast<int> (presets.size())))];

        const auto donorValue = [] (const factory::Preset& d, int param)
        {
            float v = def (param).def;
            for (const auto& s : d.settings)
                if (s.param == param)
                    v = s.value;
            return v;
        };

        std::array<float, kCount> next;
        for (int i = 0; i < kCount; ++i)
        {
            const auto& d = def (i);
            float& v = next[static_cast<size_t> (i)];
            v = apvts.getRawParameterValue (d.id)->load();
            const int section = sectionOf (i);
            if (section < 0 || locked[static_cast<size_t> (section)])
                continue;

            const float target = donorValue (*donors[static_cast<size_t> (section)], i);
            if (d.kind == Kind::Float)
            {
                // Vary what the donor set; its defaults are usually defaults for a reason.
                const bool chosen = ! juce::exactlyEqual (target, d.def);
                const float n = toNormalised (d, target) + (chosen ? 0.12f * (random.nextFloat() + random.nextFloat() - 1.0f) : 0.0f);
                v = fromNormalised (d, math::lerp (toNormalised (d, v), n, amount));
            }
            else if (random.nextFloat() < amount)
                v = target;
        }

        const auto free = [this] (int s) { return ! locked[static_cast<size_t> (s)]; };

        // The presets are trimmed for equal loudness, so their trims are the best guess for a mix of them.
        float gain = 0.0f;
        for (int s : { Additive, Wavetable })
            gain += 0.5f * (free (s) ? donorValue (*donors[static_cast<size_t> (s)], master_gain) : next[master_gain]);
        next[master_gain] = std::min (0.0f, math::lerp (next[master_gain], gain, amount));

        // At least one engine has to be heard.
        const auto audible = [&next] (int enable, int level) { return next[static_cast<size_t> (enable)] >= 0.5f && next[static_cast<size_t> (level)] > 0.35f; };
        if (! audible (engA_enable, engA_level) && ! audible (engB_enable, engB_level) && (free (Additive) || free (Wavetable)))
        {
            const bool a = free (Additive);
            next[a ? engA_enable : engB_enable] = 1.0f;
            next[a ? engA_level : engB_level] = 0.7f;
        }

        if (free (Arpeggio) && random.nextFloat() < amount)
        {
            const auto& steps = donors[Arpeggio]->steps;
            for (int i = 0; i < kArpSteps; ++i)
            {
                const auto step = i < static_cast<int> (steps.size()) ? steps[static_cast<size_t> (i)] : factory::Step { 1.0f };
                state.setArpLevel (i, step.level);
                state.setArpTranspose (i, step.transpose);
            }
        }

        if (free (Additive))
        {
            const auto shape = donors[Additive]->partial;
            const auto target = presets[static_cast<size_t> (random.nextInt (static_cast<int> (presets.size())))].partial;
            const float phase = random.nextFloat(), depth = 0.35f * random.nextFloat(), period = 2.0f + 14.0f * random.nextFloat();
            for (int k = 1; k <= kMaxPartials; ++k)
            {
                float a = shape != nullptr ? shape (k) : 1.0f / static_cast<float> (k);
                a *= 1.0f - depth * (0.5f + 0.5f * math::sinCycles (phase + std::fmod (static_cast<float> (k) / period, 1.0f)));
                const float to = target != nullptr ? target (k) : 1.0f / static_cast<float> (k);
                state.setMorphPartial (k - 1, math::lerp (state.morphAmps[static_cast<size_t> (k - 1)].load(), to, amount));
                state.setPartial (k - 1, math::lerp (state.partialAmps[static_cast<size_t> (k - 1)].load(), a, amount));
            }
            for (int i = 0; i < kSpectralCurveSize; ++i)
                state.setCurvePoint (i, math::lerp (state.spectralCurve[static_cast<size_t> (i)].load(), 1.0f, amount));
        }

        if (free (Wavetable) && random.nextFloat() < amount)
            state.loadFactoryWavetable (donors[Wavetable]->wavetable != nullptr ? wavetables::indexOf (donors[Wavetable]->wavetable) : 0);

        if (free (Lfos) && random.nextFloat() < amount)
        {
            MsegShape (*const shapes[]) () { MsegShape::sine, MsegShape::triangle, MsegShape::sawDown, MsegShape::sawUp, MsegShape::square, MsegShape::pluck };
            for (int l = 0; l < kNumMsegs; ++l)
                state.setMseg (l, l == 0 && donors[Lfos]->lfo1 != nullptr ? donors[Lfos]->lfo1() : shapes[random.nextInt (6)]());
        }

        if (free (Modulation) && random.nextFloat() < amount)
        {
            const auto& d = *donors[Modulation];
            state.matrix.clear();
            for (int m = 0; m < kNumMacros; ++m)
                state.setMacroName (m, {});
            factory::applyModulation (d, state);
        }

        // A macro that raises an effect needs it switched on, silently, or the knob does nothing.
        if (free (Effects))
            for (int i = 0; i < kMaxModSlots; ++i)
            {
                const auto slot = state.matrix.getSlot (i);
                const std::pair<int, int> effects[] { { dist_enable, dist_mix }, { ott_enable, ott_depth }, { chorus_enable, chorus_mix },
                                                      { delay_enable, delay_mix }, { reverb_enable, reverb_mix } };
                for (const auto& [enable, mix] : effects)
                    if (slot.isActive() && slot.depth > 0.0f && slot.dest == mix && next[static_cast<size_t> (enable)] < 0.5f)
                    {
                        next[static_cast<size_t> (enable)] = 1.0f;
                        next[static_cast<size_t> (mix)] = 0.0f;
                    }
            }

        for (int i = 0; i < kCount; ++i)
        {
            auto* p = apvts.getParameter (def (i).id);
            if (! juce::exactlyEqual (apvts.getRawParameterValue (def (i).id)->load(), next[static_cast<size_t> (i)]))
                p->setValueNotifyingHost (p->convertTo0to1 (next[static_cast<size_t> (i)]));
        }
        ++state.revision;
    }
}
