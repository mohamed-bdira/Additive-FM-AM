#include "DSP/Engines/FactoryWavetables.h"
#include "TestHelpers.h"

using namespace testing;

struct HistoryTests final : juce::UnitTest
{
    HistoryTests() : UnitTest ("Undo and compare", "history") {}

    static void turn (CortexiaAudioProcessor& p, int index, float value)
    {
        auto* param = p.apvts.getParameter (params::def (index).id);
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (value));
        param->endChangeGesture();
    }

    static float get (CortexiaAudioProcessor& p, int index) { return p.apvts.getRawParameterValue (params::def (index).id)->load(); }

    void runTest() override
    {
        beginTest ("Knob moves undo and redo in order, one step per drag");
        {
            CortexiaAudioProcessor p;
            auto& h = p.history;
            expect (! h.canUndo() && ! h.canRedo());
            turn (p, params::flt1_res, 0.5f);
            h.update();
            expectEquals (h.getUndoName(), juce::String ("Filter 1 Resonance"));

            auto* drive = p.apvts.getParameter ("flt1_drive");
            drive->beginChangeGesture();
            for (float v = 0.1f; v < 0.95f; v += 0.1f)
            {
                drive->setValueNotifyingHost (v);
                h.update();
            }
            drive->endChangeGesture();
            const float driven = get (p, params::flt1_drive);
            h.undo();
            expectEquals (get (p, params::flt1_drive), 0.0f);
            expectEquals (get (p, params::flt1_res), 0.5f);
            h.undo();
            expectWithinAbsoluteError (get (p, params::flt1_res), 0.15f, 1.0e-5f);
            expect (! h.canUndo());
            h.redo();
            h.redo();
            expectWithinAbsoluteError (get (p, params::flt1_drive), driven, 1.0e-4f);
            expect (! h.canRedo());
        }

        beginTest ("A new edit after undo drops the redo steps");
        {
            CortexiaAudioProcessor p;
            turn (p, params::flt1_res, 0.5f);
            p.history.undo();
            expect (p.history.canRedo());
            turn (p, params::flt1_res, 0.7f);
            p.history.update();
            expect (! p.history.canRedo());
        }

        beginTest ("Host automation is not an edit, and undo leaves it alone");
        {
            CortexiaAudioProcessor p;
            setParam (p, params::flt1_cutoff, 500.0f);
            p.history.update();
            expect (! p.history.canUndo());
            turn (p, params::flt1_res, 0.5f);
            setParam (p, params::flt1_cutoff, 900.0f);
            p.history.update();
            setParam (p, params::flt1_cutoff, 1500.0f);
            p.history.undo();
            expectWithinAbsoluteError (get (p, params::flt1_cutoff), 1500.0f, 1.0f);
            expectWithinAbsoluteError (get (p, params::flt1_res), 0.15f, 1.0e-5f);
        }

        beginTest ("Partials, curve, LFO shape, matrix, macro name and wavetable all undo");
        {
            CortexiaAudioProcessor p;
            const auto original = p.presets.createStateXml()->toString();
            const std::vector<std::function<void()>> edits {
                [&] { p.state.setPartial (5, 0.9f); },
                [&] { p.state.setMorphPartial (7, 0.6f); },
                [&] { FxOrder o; o.move (Fx::Reverb, 0); p.state.fxOrder.store (o); },
                [&] { p.state.setArpLevel (3, 0.0f); },
                [&] { p.state.setArpTranspose (6, -7); },
                [&] { p.state.setCurvePoint (20, 0.1f); },
                [&] { p.state.setMseg (1, MsegShape::pluck()); },
                [&] { p.state.matrix.setSlot (3, { ModSource::Lfo1, true, params::flt1_cutoff, 0.4f }); },
                [&] { p.state.setMacroName (2, "Air"); },
                [&] { p.state.loadFactoryWavetable (4); } };
            std::vector<juce::String> states;
            for (const auto& e : edits)
            {
                e();
                p.history.update();
                states.push_back (p.presets.createStateXml()->toString());
            }
            for (int i = (int) edits.size(); --i > 0;)
            {
                p.history.undo();
                expectEquals (p.presets.createStateXml()->toString(), states[(size_t) i - 1]);
            }
            p.history.undo();
            expectEquals (p.presets.createStateXml()->toString(), original);
            expect (p.state.wavetable.get() != nullptr);
            for (size_t i = 0; i < edits.size(); ++i)
                p.history.redo();
            expectEquals (p.presets.createStateXml()->toString(), states.back());
        }

        beginTest ("Loading a preset is one step, name included");
        {
            CortexiaAudioProcessor p;
            turn (p, params::flt1_res, 0.33f);
            p.history.perform ("Load preset", [&] { p.presets.loadPreset (7); });
            expectEquals (p.history.getUndoName(), juce::String ("Load preset"));
            p.history.undo();
            expectEquals (p.presets.getCurrentName(), juce::String ("Init"));
            expectWithinAbsoluteError (get (p, params::flt1_res), 0.33f, 1.0e-5f);
            p.history.redo();
            CortexiaAudioProcessor fresh;
            fresh.presets.loadPreset (7);
            expectEquals (p.presets.getCurrentName(), fresh.presets.getCurrentName());
            for (int i = 0; i < params::kCount; ++i)
                expectWithinAbsoluteError (get (p, i), get (fresh, i), 1.0e-3f * (params::def (i).max - params::def (i).min), params::def (i).id);
        }

        beginTest ("A and B hold separate patches with separate histories");
        {
            CortexiaAudioProcessor p;
            auto& h = p.history;
            turn (p, params::flt1_res, 0.4f);
            h.selectCompareSlot (1);
            expectEquals (get (p, params::flt1_res), 0.4f);        // B starts as a copy
            expect (! h.canUndo());
            turn (p, params::flt1_res, 0.8f);
            p.state.setPartial (3, 0.77f);
            h.selectCompareSlot (0);
            expectWithinAbsoluteError (get (p, params::flt1_res), 0.4f, 1.0e-5f);
            expectEquals (p.state.partialAmps[3].load(), 0.25f);
            h.undo();
            expectWithinAbsoluteError (get (p, params::flt1_res), 0.15f, 1.0e-5f);
            h.selectCompareSlot (1);
            expectWithinAbsoluteError (get (p, params::flt1_res), 0.8f, 1.0e-5f);
            expectEquals (p.state.partialAmps[3].load(), 0.77f);
            h.copyToOtherSlot();
            h.selectCompareSlot (0);
            expectWithinAbsoluteError (get (p, params::flt1_res), 0.8f, 1.0e-5f);
            h.undo();                                               // brings back what the copy replaced
            expectWithinAbsoluteError (get (p, params::flt1_res), 0.15f, 1.0e-5f);
        }

        beginTest ("Opening a session clears the history");
        {
            CortexiaAudioProcessor a, b;
            turn (a, params::flt1_res, 0.9f);
            juce::MemoryBlock data;
            a.getStateInformation (data);
            turn (b, params::flt1_drive, 6.0f);
            b.history.update();
            b.setStateInformation (data.getData(), (int) data.getSize());
            b.history.update();
            expect (! b.history.canUndo());
            expectEquals (get (b, params::flt1_res), get (a, params::flt1_res));
        }

        beginTest ("The history is bounded");
        {
            CortexiaAudioProcessor p;
            for (int i = 0; i < 300; ++i)
            {
                p.state.setPartial (0, (float) (i % 100) / 100.0f);
                p.history.update();
            }
            int undone = 0;
            for (; p.history.canUndo(); ++undone)
                p.history.undo();
            expectEquals (undone, (int) PatchHistory::kMaxSteps);
        }
    }
};

static HistoryTests historyTests;
