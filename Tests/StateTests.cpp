#include "PluginProcessor.h"

using namespace cortexia;

struct StateTests final : juce::UnitTest
{
    StateTests() : UnitTest ("Parameters and state", "state") {}

    static void set (CortexiaAudioProcessor& p, int index, float value)
    {
        auto* param = p.apvts.getParameter (params::def (index).id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    }
    static float get (CortexiaAudioProcessor& p, int index) { return p.apvts.getRawParameterValue (params::def (index).id)->load(); }

    void runTest() override
    {
        beginTest ("Every parameter registers with its default and round-trips its mapping");
        {
            static_assert (sizeof (CortexiaAudioProcessor) < 64 * 1024, "Must fit on small stacks");
            CortexiaAudioProcessor p;
            expectEquals (p.getParameters().size(), static_cast<int> (params::kCount));
            for (int i = 0; i < params::kCount; ++i)
            {
                const auto& d = params::def (i);
                const float tolerance = (d.max - d.min) * 1.0e-3f;
                expectWithinAbsoluteError (get (p, i), d.def, tolerance, d.id);
                for (float n : { 0.0f, 0.1f, 0.5f, 0.9f, 1.0f })
                    expectWithinAbsoluteError (params::toNormalised (d, params::fromNormalised (d, n)), n, 1.0e-3f, d.id);
            }
        }

        beginTest ("Full state survives save and restore");
        {
            CortexiaAudioProcessor a, b;
            set (a, params::flt1_cutoff, 432.0f);
            set (a, params::engB_warp_mode, 3.0f);
            set (a, params::polyphony, 5.0f);
            a.state.setPartial (100, 0.77f);
            a.state.setCurvePoint (40, 1.5f);
            a.state.setMseg (2, { { { 0.0f, 0.25f, 0.5f }, { 0.3f, 1.0f, -0.5f }, { 1.0f, 0.1f, 0.0f } } });
            const ModSlot slot { ModSource::Lfo2, true, static_cast<std::int16_t> (params::engB_wt_pos), -0.35f };
            a.state.matrix.setSlot (31, slot);

            juce::MemoryBlock data;
            a.getStateInformation (data);
            set (b, params::flt1_res, 0.9f);   // must return to default: a never changed it
            b.setStateInformation (data.getData(), static_cast<int> (data.getSize()));

            expectWithinAbsoluteError (get (b, params::flt1_cutoff), 432.0f, 0.5f);
            expectEquals (get (b, params::engB_warp_mode), 3.0f);
            expectEquals (get (b, params::polyphony), 5.0f);
            expectWithinAbsoluteError (get (b, params::flt1_res), 0.15f, 1.0e-4f);
            expectEquals (b.state.partialAmps[100].load(), 0.77f);
            expectEquals (b.state.spectralCurve[40].load(), 1.5f);
            expect (b.state.getMseg (2).nodes == a.state.getMseg (2).nodes);
            expect (b.state.matrix.getSlot (31) == slot);
        }

        beginTest ("Corrupt state is rejected or sanitised");
        {
            CortexiaAudioProcessor p;
            const char junk[] = "not a preset at all";
            p.setStateInformation (junk, sizeof (junk));
            expectWithinAbsoluteError (get (p, params::flt1_cutoff), 12000.0f, 1.0f);

            auto xml = p.presets.createStateXml();
            auto* spectral = xml->getChildByName ("SpectralData");
            spectral->getChildByName ("Partials")->deleteAllTextElements();
            spectral->getChildByName ("Partials")->addTextElement ("AADAfwAAwH8AAIC/");   // NaN, NaN, -1
            expect (p.presets.restoreStateXml (*xml));
            for (auto& v : p.state.partialAmps)
                expect (math::isFinite (v.load()) && v.load() >= 0.0f && v.load() <= 1.0f);
        }
    }
};

static StateTests stateTests;
