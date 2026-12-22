#include "PluginEditor.h"
#include "UI/EqEditor.h"
#include "TestHelpers.h"

using namespace testing;

struct UiTests final : juce::UnitTest
{
    UiTests() : UnitTest ("Editor", "ui") {}

    static void snapshot (juce::Component& c, const juce::String& name)
    {
        // Set CORTEXIA_SHOTS to a folder to keep the images.
        const auto folder = juce::SystemStats::getEnvironmentVariable ("CORTEXIA_SHOTS", {});
        const auto image = c.createComponentSnapshot (c.getLocalBounds(), true, folder.isEmpty() ? 1.0f : 1.5f);
        if (folder.isEmpty())
            return;
        juce::FileOutputStream out (juce::File (folder).getChildFile (name + ".png"));
        out.setPosition (0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream (image, out);
    }

    template <typename T>
    static void collect (juce::Component& root, std::vector<T*>& out)
    {
        for (auto* c : root.getChildren())
        {
            if (auto* t = dynamic_cast<T*> (c)) out.push_back (t);
            collect (*c, out);
        }
    }

    void runTest() override
    {
        beginTest ("Every filter type has its curve, and its first knob the right name");
        {
            CortexiaAudioProcessor p;
            setParam (p, params::flt1_cutoff, 900.0f);
            setParam (p, params::flt1_res, 0.6f);
            std::unique_ptr<CortexiaAudioProcessorEditor> editor (dynamic_cast<CortexiaAudioProcessorEditor*> (p.createEditor()));
            std::vector<ui::FilterPanel*> panels;
            collect (*editor, panels);
            expectEquals ((int) panels.size(), 1);
            for (int type = 0; type < VoiceFilter::kNumTypes; ++type)
            {
                setParam (p, params::flt1_type, (float) type);
                std::vector<juce::Slider*> sliders;
                collect (*panels[0], sliders);
                const juce::String knob = type == VoiceFilter::Formant ? "Vowel" : type == VoiceFilter::Comb || type == VoiceFilter::CombOdd ? "Pitch" : "Cutoff";
                expect (std::any_of (sliders.begin(), sliders.end(), [&] (auto* s) { return s->getTitle().endsWith (knob); }), knob);
                std::vector<ui::FilterCurve*> curves;
                collect (*panels[0], curves);
                curves[0]->refresh();
                snapshot (*panels[0], "filter-" + juce::String (type));
            }
        }

        beginTest ("Editor opens, paints every page and closes while audio runs");
        {
            CortexiaAudioProcessor p;
            p.presets.loadPreset (2);
            setParam (p, params::engA_unison_v, 3.0f);
            setParam (p, params::engA_morph, 0.4f);
            setParam (p, params::engB_wt_pos, 0.45f);
            setParam (p, params::engB_warp_amt, 0.2f);
            setParam (p, params::flt1_cutoff, 2600.0f);
            setParam (p, params::flt1_res, 0.6f);
            p.state.matrix.setSlot (20, { ModSource::Env2, false, params::flt1_cutoff, 0.35f });
            p.state.matrix.setSlot (21, { ModSource::Lfo1, true, params::engB_wt_pos, 0.2f });
            p.state.matrix.setSlot (22, { ModSource::Macro1, false, params::engB_warp_amt, 0.5f });

            for (int i : { 2, 5, 11 }) p.state.setArpLevel (i, 0.0f);
            for (int i : { 3, 8, 14 }) { p.state.setArpLevel (i, 0.6f); p.state.setArpTranspose (i, i == 8 ? -5 : 7); }
            std::unique_ptr<CortexiaAudioProcessorEditor> editor (dynamic_cast<CortexiaAudioProcessorEditor*> (p.createEditor()));
            expect (editor != nullptr);
            render (p, 48000, { on (0, 40), on (0, 47), on (0, 52) }, 48000.0, 800, [&] (int) { editor->getVisualizer().update(); });
            const char* names[] { "envelopes", "lfos", "matrix", "effects", "arp" };
            for (int page = 0; page < 5; ++page)
            {
                editor->getDeck().showPage (page);
                snapshot (*editor, names[page]);
            }
            editor->getBrowser().open();
            snapshot (*editor, "browser");
            editor->getBrowser().close();
            {
                ui::CortexiaLookAndFeel look;
                p.randomizer.locked[1] = p.randomizer.locked[3] = true;
                ui::RandomizePanel panel (p);
                panel.setLookAndFeel (&look);
                snapshot (panel, "randomize");
                panel.setLookAndFeel (nullptr);
            }
            editor->setSize (960, 600);
            snapshot (*editor, "small");
        }

        beginTest ("Controls stay inside their parents");
        {
            CortexiaAudioProcessor p;
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            std::vector<ui::ModKnob*> knobs;
            collect (*editor, knobs);
            expectGreaterThan ((int) knobs.size(), 60);
            for (auto* k : knobs)
            {
                expect (k->getParentComponent()->getLocalBounds().contains (k->getBounds()), k->getParentComponent()->getName() + k->getBounds().toString());
                expect (k->getWidth() >= 36 && k->getHeight() >= 40, k->getBounds().toString());
            }
        }

        beginTest ("The preset browser filters and loads, one undo step at a time");
        {
            CortexiaAudioProcessor p;
            std::unique_ptr<CortexiaAudioProcessorEditor> editor (dynamic_cast<CortexiaAudioProcessorEditor*> (p.createEditor()));
            auto& b = editor->getBrowser();
            b.open();
            const int all = b.getNumShown();
            expectGreaterThan (all, 80);
            b.setSection (2);
            expect (b.getNumShown() > 5 && b.getNumShown() < 40);
            b.setSection (0);
            b.setSearch ("neuro reese");
            expectEquals (b.getNumShown(), 1);
            b.select (0);
            expectEquals (p.presets.getCurrentName(), juce::String ("Neuro Reese"));
            expectEquals (p.history.getUndoName(), juce::String ("Load preset"));
            b.setSearch ({});
            p.history.undo();
            expectEquals (p.presets.getCurrentName(), juce::String ("Init"));
        }

        beginTest ("Effects are reordered by dragging and with the arrow keys, one undo step each");
        {
            CortexiaAudioProcessor p;
            std::unique_ptr<CortexiaAudioProcessorEditor> editor (dynamic_cast<CortexiaAudioProcessorEditor*> (p.createEditor()));
            editor->getDeck().showPage (3);
            std::vector<juce::Component*> all;
            collect (*editor, all);
            const auto it = std::find_if (all.begin(), all.end(), [] (auto* c) { return c->getTitle() == "Move Distortion"; });
            expect (it != all.end());
            auto& grip = **it;
            const auto event = [&] (float dx)
            {
                const auto now = juce::Time::getCurrentTime();
                const auto source = juce::Desktop::getInstance().getMainMouseSource();
                const juce::Point<float> down (5.0f, 5.0f);
                // Distances are measured from the press, wherever the handle has moved to since.
                return juce::MouseEvent (source, down + juce::Point<float> (dx, 0.0f), {}, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                         &grip, &grip, now, down, now, 1, true);
            };
            const auto order = [&p] { juce::String t; for (int i = 0; i < kNumFx; ++i) t << (int) p.state.fxOrder.load()[i]; return t; };
            grip.mouseDrag (event (40.0f));
            expectEquals (order(), juce::String ("012345"));
            grip.mouseDrag (event (290.0f));
            expectEquals (order(), juce::String ("120345"));
            snapshot (*editor, "reorder");
            grip.mouseDrag (event (2000.0f));
            expectEquals (order(), juce::String ("123450"));      // never past the limiter
            grip.mouseUp (event (2000.0f));
            p.history.update();
            expect (grip.keyPressed (juce::KeyPress (juce::KeyPress::leftKey)));
            expectEquals (order(), juce::String ("123405"));
            p.history.update();
            p.history.undo();
            expectEquals (order(), juce::String ("123450"));
            p.history.undo();
            expectEquals (order(), juce::String ("012345"));
        }

        beginTest ("EQ points follow the mouse and the keys");
        {
            CortexiaAudioProcessor p;
            std::unique_ptr<CortexiaAudioProcessorEditor> editor (dynamic_cast<CortexiaAudioProcessorEditor*> (p.createEditor()));
            editor->getDeck().showPage (3);
            std::vector<ui::EqEditor::Point*> points;
            collect (*editor, points);
            expectEquals ((int) points.size(), 4);
            const auto get = [&p] (int id) { return p.apvts.getRawParameterValue (params::def (id).id)->load(); };
            setParam (p, params::eq_enable, 1.0f);

            auto& mid = *points[1];
            const auto event = [&mid] (juce::Point<float> moved)
            {
                const auto now = juce::Time::getCurrentTime();
                const juce::Point<float> down (9.0f, 9.0f);
                return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), down + moved, juce::ModifierKeys::leftButtonModifier,
                                         juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &mid, &mid, now, down, now, 1, true);
            };
            const auto before = mid.getPosition();
            mid.mouseDown (event ({}));
            mid.mouseDrag (event ({ 20.0f, -30.0f }));
            const auto after = mid.getPosition();
            mid.mouseUp (event ({}));
            expectWithinAbsoluteError (after.x - before.x, 20, 1);          // the point stays under the mouse
            expectWithinAbsoluteError (after.y - before.y, -30, 1);
            expectGreaterThan (get (params::eq_mid1_freq), 800.0f);
            expectGreaterThan (get (params::eq_mid1_gain), 4.0f);

            juce::MouseWheelDetails wheel { 0.0f, 0.5f, false, false, false };
            mid.mouseWheelMove (event ({}), wheel);
            expectGreaterThan (get (params::eq_mid1_q), 1.2f);
            points[3]->keyPressed (juce::KeyPress (juce::KeyPress::downKey));
            expectWithinAbsoluteError (get (params::eq_high_gain), -0.5f, 0.001f);
            setParam (p, params::eq_low_gain, -9.0f);
            setParam (p, params::eq_high_gain, 6.0f);
            ui::connectSource (p, ModSource::Lfo1, params::eq_mid2_gain, nullptr);
            points[2]->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));      // also refreshes the drawing
            mid.mouseEnter (event ({}));
            snapshot (*editor, "eq");
            mid.mouseDoubleClick (event ({}));
            expectWithinAbsoluteError (get (params::eq_mid1_gain), 0.0f, 0.001f);
            expectWithinAbsoluteError (get (params::eq_mid1_freq), 400.0f, 1.0f);
            expectWithinAbsoluteError (get (params::eq_mid1_q), 1.0f, 0.001f);
        }

        beginTest ("Dropping a source on a knob connects it once");
        {
            CortexiaAudioProcessor p;
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            std::vector<ui::ModKnob*> knobs;
            collect (*editor, knobs);
            int accepted = 0;
            for (auto* k : knobs)
            {
                const juce::DragAndDropTarget::SourceDetails d (ui::makeModPayload (ModSource::Lfo2), editor.get(), {});
                if (! k->isInterestedInDragSource (d)) continue;
                if (++accepted > 3) break;
                k->itemDropped (d);
                k->itemDropped (d);
            }
            int active = 0;
            for (int i = 0; i < kMaxModSlots; ++i)
                if (const auto s = p.state.matrix.getSlot (i); s.isActive())
                {
                    ++active;
                    expect (s.source == ModSource::Lfo2 && s.bipolar);
                }
            expectEquals (active, 3);
        }

        beginTest ("Partial editor maps every partial to its own place");
        {
            for (int k = 1; k <= kMaxPartials; ++k)
                expectEquals ((int) ui::PartialEditor::xToPartial (ui::PartialEditor::partialToX ((float) k + 0.5f)), k);
        }

        beginTest ("Capture B to A copies the wavetable's harmonics, including phase modulation");
        {
            CortexiaAudioProcessor p;
            setParam (p, params::engB_warp_mode, 0.0f);
            setParam (p, params::engB_wt_pos, 1.0f);     // square
            p.captureEngineB();
            expectWithinAbsoluteError (p.state.partialAmps[0].load(), 1.0f, 1.0e-3f);
            expectWithinAbsoluteError (p.state.partialAmps[2].load(), 1.0f / 3.0f, 0.01f);
            expectLessThan (p.state.partialAmps[1].load(), 0.01f);

            for (int k = 0; k < kMaxPartials; ++k) p.state.setPartial (k, k == 0 ? 1.0f : 0.0f);
            setParam (p, params::engB_wt_pos, 0.0f);     // sine carrier
            setParam (p, params::engB_warp_mode, 1.0f);
            setParam (p, params::engB_warp_amt, 0.1f);
            p.captureEngineB();
            // sin (x + I sin x): harmonic n has amplitude |J(n-1) (I) -/+ J(n+1) (I)|
            const double I = 0.4 * juce::MathConstants<double>::pi;
            const double h1 = besselJ (0, I) - besselJ (2, I), h2 = besselJ (1, I) + besselJ (3, I);
            expectWithinAbsoluteError ((double) p.state.partialAmps[1].load() / p.state.partialAmps[0].load(), h2 / h1, 0.01);
        }
    }
};

static UiTests uiTests;
