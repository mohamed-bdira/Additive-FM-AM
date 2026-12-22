#include "TestHelpers.h"

using namespace testing;

struct ModulationTests final : juce::UnitTest
{
    ModulationTests() : UnitTest ("Modulation", "modulation") {}

    static ModSlot slot (ModSource s, int dest, float depth, bool bipolar = false)
    {
        return { s, bipolar, static_cast<std::int16_t> (dest), depth };
    }

    void runTest() override
    {
        beginTest ("Matrix sums slots, clamps, and honours bipolar and curves");
        {
            ModulationMatrix m;
            ModSourceValues src {};
            src[(size_t) ModSource::Macro1] = 0.5f;
            src[(size_t) ModSource::Lfo1] = 1.0f;
            m.setSlot (0, slot (ModSource::Macro1, params::engB_wt_pos, 0.6f));
            m.setSlot (9, slot (ModSource::Lfo1, params::engB_wt_pos, 0.2f, true));
            m.setSlot (31, slot (ModSource::Lfo1, params::flt1_cutoff, -0.5f));
            m.setSlot (4, slot (ModSource::Lfo1, params::engA_level, 1.0f));
            ParamValues v {};
            for (int i = 0; i < params::kCount; ++i) v[(size_t) i] = params::def (i).def;
            v[params::flt1_cutoff] = 20000.0f;

            ModulationMatrix::Active active;
            m.collectActive (active);
            expectEquals (active.count, 4);
            active.apply (src, v);
            expectWithinAbsoluteError (v[params::engB_wt_pos], 0.5f, 1.0e-4f);
            expectWithinAbsoluteError (v[params::flt1_cutoff], std::sqrt (20.0f * 20000.0f), 1.0f);   // half the octaves
            expectEquals (v[params::engA_level], 1.0f);
            expectEquals (v[params::flt1_res], 0.15f);
        }

        beginTest ("Switches and polyphony cannot be modulated");
        {
            ModulationMatrix m;
            m.setSlot (0, slot (ModSource::Env2, params::polyphony, 1.0f));
            m.setSlot (1, slot (ModSource::Env2, params::engA_enable, 1.0f));
            expect (! m.getSlot (0).isActive() && ! m.getSlot (1).isActive());
        }

        beginTest ("MSEG shapes, tension and playback modes");
        {
            MsegTable t;
            t.render (MsegShape::sine());
            float worst = 0.0f;
            for (int i = 0; i < 100; ++i)
                worst = std::max (worst, std::abs (t.lookup ((float) i / 100.0f) - (0.5f + 0.5f * std::sin (math::kTwoPi * (float) i / 100.0f))));
            expectLessThan (worst, 0.03f);

            t.render (MsegShape::sawUp());
            MsegLfo lfo;
            lfo.start (MsegLfo::OneShot, 0.7f);
            for (int i = 0; i < 100; ++i) lfo.advance (t, MsegLfo::OneShot, 2.0f, 0.01f);
            expectWithinAbsoluteError (lfo.advance (t, MsegLfo::OneShot, 2.0f, 0.01f), 1.0f, 1.0e-4f);
            lfo.start (MsegLfo::Free, 0.7f);
            expectWithinAbsoluteError (lfo.advance (t, MsegLfo::Free, 2.0f, 0.01f), 0.7f, 1.0e-3f);
            lfo.start (MsegLfo::Retrigger, 0.7f);
            expectWithinAbsoluteError (lfo.advance (t, MsegLfo::Retrigger, 2.0f, 0.01f), 0.0f, 1.0e-3f);

            MsegShape broken { { { 0.9f, 5.0f, 9.0f }, { std::numeric_limits<float>::quiet_NaN(), -1.0f, 0.0f }, { 0.1f, 0.5f, 0.0f } } };
            broken.sanitise();
            expectEquals (broken.nodes.front().time, 0.0f);
            expectEquals (broken.nodes.back().time, 1.0f);
            for (auto& n : broken.nodes) expect (n.value >= 0.0f && n.value <= 1.0f);
        }

        beginTest ("Tempo-synced LFO produces tremolo at the right rate");
        {
            CortexiaAudioProcessor p;
            makeNeutral (p);
            setParam (p, params::engA_partials, 16.0f);
            for (int k = 1; k < kMaxPartials; ++k) p.state.setPartial (k, 0.0f);
            setParam (p, params::engA_level, 0.5f);
            setParam (p, params::lfo1_sync, 8.0f);   // 1/16 at the default 120 bpm = 8 Hz
            p.state.matrix.setSlot (0, slot (ModSource::Lfo1, params::engA_level, 0.2f, true));
            const auto out = render (p, 52000, { on (0, 81) });
            const float* x = out.getReadPointer (0) + 2000;
            const double carrier = std::abs (toneAt (x, 48000, 880.0, 48000.0));
            // 0.5 + 0.2 sin: each sideband is 0.2 / 0.5 / 2 of the carrier
            expectWithinAbsoluteError (std::abs (toneAt (x, 48000, 888.0, 48000.0)) / carrier, 0.2, 0.01);
        }

        beginTest ("Envelope to cutoff opens and closes the filter");
        {
            CortexiaAudioProcessor p;
            makeNeutral (p);
            setParam (p, params::flt1_enable, 1.0f);
            setParam (p, params::flt1_cutoff, 100.0f);
            setParam (p, params::env2_a, 1.0f);
            setParam (p, params::env2_d, 300.0f);
            p.state.matrix.setSlot (0, slot (ModSource::Env2, params::flt1_cutoff, 0.8f));
            const auto out = render (p, 48000, { on (0, 45) });
            const auto brightness = [&] (int start) { return std::abs (toneAt (out.getReadPointer (0) + start, 2400, 110.0 * 12, 48000.0)); };
            expectGreaterThan (brightness (600), 20.0 * brightness (40000));
        }

        beginTest ("Macros reach the master bus with no note playing");
        {
            CortexiaAudioProcessor p;
            makeNeutral (p);
            setParam (p, params::macro_1, 1.0f);
            const auto loud = render (p, 9600, { on (0, 60) }).getRMSLevel (0, 4000, 5000);
            p.state.matrix.setSlot (0, slot (ModSource::Macro1, params::master_gain, -1.0f));
            const auto quiet = render (p, 9600, { on (0, 60) }).getRMSLevel (0, 4000, 5000);
            expectLessThan (quiet, loud * 0.01f);
        }
    }
};

static ModulationTests modulationTests;
