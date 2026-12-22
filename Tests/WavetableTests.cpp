#include "PluginEditor.h"
#include "DSP/Engines/FactoryWavetables.h"
#include "TestHelpers.h"

using namespace testing;
using namespace cortexia::wavetables;

struct WavetableTests final : juce::UnitTest
{
    WavetableTests() : UnitTest ("Wavetable editing", "wavetable") {}

    using Wave = std::vector<float>;
    static float worst (const Wave& a, const Wave& b)
    {
        float w = a.size() == b.size() ? 0.0f : 99.0f;
        for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
            w = std::max (w, std::abs (a[i] - b[i]));
        return w;
    }

    static Wave sine (int harmonic, float phase = 0.0f)
    {
        Wave v ((size_t) kWavetableSize);
        for (size_t i = 0; i < v.size(); ++i)
            v[i] = std::sin (juce::MathConstants<float>::twoPi * (float) harmonic * (float) i / (float) kWavetableSize + phase);
        return v;
    }

    static float peak (const Wave& v) { float p = 0.0f; for (float x : v) p = std::max (p, std::abs (x)); return p; }

    template <typename T>
    static T* find (juce::Component& root, const juce::String& title)
    {
        for (auto* c : root.getChildren())
        {
            if (auto* t = dynamic_cast<T*> (c); t != nullptr && c->getTitle() == title)
                return t;
            if (auto* t = find<T> (*c, title))
                return t;
        }
        return nullptr;
    }

    static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::Point<float> from, int mods = juce::ModifierKeys::leftButtonModifier)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (mods), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, from, now, 1, at != from };
    }

    static void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> to, int mods = juce::ModifierKeys::leftButtonModifier)
    {
        c.mouseDown (mouse (c, from, from, mods));
        for (int i = 1; i <= 8; ++i)
            c.mouseDrag (mouse (c, from + (to - from) * ((float) i / 8.0f), from, mods));
        c.mouseUp (mouse (c, to, from, mods));
    }

    void runTest() override
    {
        auto random = getRandom();

        beginTest ("Harmonics and back again");
        {
            const auto h = analyse (sine (5, 0.7f));
            expectWithinAbsoluteError (h.amps[4], 1.0f, 1.0e-4f);
            expectWithinAbsoluteError (std::remainder (h.phases[4] - 0.7f, juce::MathConstants<float>::twoPi), 0.0f, 1.0e-3f);
            expectLessThan (h.amps[3], 1.0e-4f);
            for (int s = 0; s < (int) Shape::Count; ++s)
            {
                const auto wave = makeShape ((Shape) s);
                expectWithinAbsoluteError (peak (wave), 1.0f, 0.01f);
                expectGreaterThan (analyse (wave).amps[0], 0.3f);
                // No DC to give back, and the last bit of a jump is above what a table keeps
                const auto once = synthesise (analyse (wave));
                expectLessThan (worst (once, synthesise (analyse (once))), 2.0e-3f);
                expectLessOrEqual (peak (once), 1.0001f);
            }
        }

        beginTest ("Processing one frame");
        {
            auto quiet = sine (2);
            for (auto& v : quiet) v *= 0.2f;
            expectWithinAbsoluteError (peak (normalise (quiet)), 1.0f, 1.0e-5f);
            expectEquals (peak (normalise (Wave ((size_t) kWavetableSize))), 0.0f);
            expectLessThan (worst (invert (sine (3)), sine (3, juce::MathConstants<float>::pi)), 1.0e-5f);

            const auto saw = makeShape (Shape::Saw);
            const auto before = analyse (saw), after = analyse (soften (saw));
            expectWithinAbsoluteError (after.amps[1] / after.amps[0], before.amps[1] / before.amps[0], 0.01f);
            expectLessThan (after.amps[100] / after.amps[0], 0.1f * before.amps[100] / before.amps[0]);

            // Rotated by any amount, the same wave comes back in step.
            for (int shift : { 100, 700, 1500 })
            {
                auto turned = saw;
                std::rotate (turned.begin(), turned.begin() + shift, turned.end());
                const auto a = analyse (alignToFundamental (turned)), b = analyse (alignToFundamental (saw));
                for (size_t k = 0; k < 20; ++k)
                    expectWithinAbsoluteError (std::abs (std::remainder (a.phases[k] - b.phases[k], juce::MathConstants<float>::twoPi)), 0.0f, 0.03f);
            }
        }

        beginTest ("Morphing keeps its level where a crossfade cancels");
        {
            const auto a = sine (1), b = sine (1, 3.0f);
            Wave faded (a.size());
            for (size_t i = 0; i < a.size(); ++i) faded[i] = 0.5f * (a[i] + b[i]);
            expectLessThan (peak (faded), 0.1f);
            expectWithinAbsoluteError (peak (morph (a, b, 0.5f)), 1.0f, 0.01f);

            const Frames keys { makeFrame (sine (1)), makeFrame (sine (2)), makeFrame (makeShape (Shape::Saw)) };
            for (int n : { 3, 5, 64, 256 })
            {
                const auto out = spread (keys, n);
                expectEquals ((int) out.size(), n);
                expect (out.front() == keys.front() && out.back() == keys.back());
                float jump = 0.0f;
                for (size_t i = 1; i < out.size(); ++i)
                    jump = std::max (jump, std::abs (analyse (*out[i]).amps[0] - analyse (*out[i - 1]).amps[0]));
                expectLessThan (jump, 2.0f / (float) (n - 1) + 0.01f);
            }
            expect (spread (keys, 3) == keys);
            expectEquals ((int) spread ({ keys[0] }, 8).size(), 8);
        }

        beginTest ("A recorded note becomes a table, in step with its pitch");
        {
            // A brightness sweep with vibrato
            for (const double hz : { 82.4, 233.0, 700.0 })
            {
                Wave note (48000);
                double phase = 0.0;
                for (size_t i = 0; i < note.size(); ++i)
                {
                    const double t = (double) i / 48000.0;
                    phase += juce::MathConstants<double>::twoPi * hz * (1.0 + 0.004 * std::sin (30.0 * t)) / 48000.0;
                    for (int k = 1; k <= 8; ++k)
                        note[i] += (float) (0.2 * std::pow (0.2 + 0.7 * t, k - 1) * std::sin (k * phase + 0.4));
                }
                const auto all = framesFromRecording (note.data(), (int) note.size(), 48000.0, 64);
                const auto frames = split (all);
                expectEquals ((int) frames.size(), 64);
                const auto first = analyse (*frames.front()), last = analyse (*frames.back());
                expectWithinAbsoluteError (first.amps[1] / first.amps[0], 0.2f, 0.05f);
                expectWithinAbsoluteError (last.amps[1] / last.amps[0], 0.9f, 0.08f);
                for (const auto& f : frames)
                    expectLessThan (std::abs (std::remainder (analyse (*f).phases[0], juce::MathConstants<float>::twoPi)), 0.05f);
            }
            Wave noise (48000);
            for (auto& v : noise) v = random.nextFloat() - 0.5f;
            expect (framesFromRecording (noise.data(), 48000, 48000.0, 64).empty());
            expect (framesFromRecording (noise.data(), 100, 48000.0, 64).empty());
            expect (framesFromRecording (Wave (48000).data(), 48000, 48000.0, 64).empty());
        }

        beginTest ("Reused frames are identical to freshly prepared ones, and quick");
        {
            CortexiaAudioProcessor p;
            Frames frames;
            for (int f = 0; f < kWavetableFrames; ++f)
                frames.push_back (makeFrame (sine (1 + f % 7, (float) f)));
            p.state.setWavetable ("Long", frames);
            frames[40] = makeFrame (makeShape (Shape::Saw));
            std::swap (frames[3], frames[200]);
            frames.erase (frames.begin() + 10);
            const auto start = juce::Time::getMillisecondCounterHiRes();
            p.state.setWavetable ("Long", frames);
            const double ms = juce::Time::getMillisecondCounterHiRes() - start;
            logMessage ("  One frame of 256 changed: " + juce::String (ms, 1) + " ms");
            expectLessThan (ms, 100.0);
            const auto all = join (frames);
            const MipmapWavetable fresh (all.data(), (int) frames.size());
            const auto edited = p.state.wavetable.get();
            expectEquals (edited->getNumFrames(), 255);
            bool same = true;
            for (int m = 0; m < kWavetableMips; ++m)
                for (int i = -1; i < 255 * MipmapWavetable::kStride - 1; ++i)
                    same = same && juce::exactlyEqual (edited->getMip (m)[i], fresh.getMip (m)[i]);
            expect (same);
        }

        beginTest ("Names: factory names stay reserved");
        {
            CortexiaAudioProcessor p;
            const auto frames = p.state.getWavetable().frames;
            p.state.setWavetable ("Basic Shapes", frames);
            expectEquals (p.state.getWavetableName(), juce::String ("Basic Shapes edit"));
            p.state.setWavetable ("   ", frames);
            expectEquals (p.state.getWavetableName(), juce::String ("Untitled"));
            p.state.setWavetable ("Kept", {});
            expectEquals (p.state.getWavetableName(), juce::String ("Untitled"));
        }

        beginTest ("Save as WAV and load again; recordings load as cycles, bad files say why");
        {
            const juce::TemporaryFile folder ("");
            folder.getFile().createDirectory();
            const auto file = folder.getFile().getChildFile ("My table.wav");
            CortexiaAudioProcessor a, b;
            a.state.setWavetable ("My table", { makeFrame (sine (1)), makeFrame (sine (4, 1.0f)), makeFrame (makeShape (Shape::Triangle)) });
            expect (a.state.saveWavetableFile (file).wasOk());
            expect (a.state.saveWavetableFile (file).wasOk());      // over itself
            expect (b.state.loadWavetableFile (file).wasOk());
            expectEquals (b.state.getWavetableName(), juce::String ("My table"));
            expectLessThan (worst (a.state.getWavetableFrames(), b.state.getWavetableFrames()), 1.0e-3f);
            expect (a.state.saveWavetableFile (folder.getFile().getChildFile ("no").getChildFile ("such.wav")).failed());
            file.replaceWithText ("not audio");
            expect (b.state.loadWavetableFile (file).failed());
            expectEquals (b.state.getWavetableName(), juce::String ("My table"));
            folder.getFile().deleteRecursively();
        }

        beginTest ("Drawing in the editor: one drag is one undo step, and it is heard");
        {
            CortexiaAudioProcessor p;
            setParam (p, params::engA_enable, 0.0f);
            std::unique_ptr<CortexiaAudioProcessorEditor> editor (dynamic_cast<CortexiaAudioProcessorEditor*> (p.createEditor()));
            auto& e = editor->getWavetableEditor();
            e.open();
            const int count = e.getNumFrames();
            e.selectFrame (1);
            expectEquals (e.getFrame(), 1);
            p.history.update();
            expect (! p.history.canUndo());                         // looking is not an edit
            const auto original = p.state.getWavetable().frames;
            const auto quiet = render (p, 9600, { on (0, 57) });

            auto* wave = find<juce::Component> (e, "Waveform");
            const float w = (float) wave->getWidth(), h = (float) wave->getHeight();
            drag (*wave, { w * 0.25f, h * 0.9f }, { w * 0.75f, h * 0.2f });
            const auto drawn = p.state.getWavetable().frames;
            expect (drawn[0] == original[0] && drawn[1] != original[1] && drawn[2] == original[2]);
            expectWithinAbsoluteError ((*drawn[1])[1024], juce::jmap (h * 0.55f, h - 8.0f, 22.0f, -1.0f, 1.0f), 0.02f);
            float jump = 0.0f;
            for (size_t i = 520; i < 1530; ++i) jump = std::max (jump, std::abs ((*drawn[1])[i] - (*drawn[1])[i - 1]));
            expectLessThan (jump, 0.02f);                           // no holes between mouse events
            expectEquals (p.state.getWavetableName(), juce::String ("Basic Shapes edit"));
            const auto loud = render (p, 9600, { on (0, 57) });
            float difference = 0.0f;
            for (int i = 0; i < 9600; ++i) difference = std::max (difference, std::abs (loud.getSample (0, i) - quiet.getSample (0, i)));
            expectGreaterThan (difference, 0.05f);

            p.history.update();
            expectEquals (p.history.getUndoName(), juce::String ("Wavetable"));
            p.history.undo();
            expect (p.state.getWavetable().frames == original);
            expectEquals (p.state.getWavetableName(), juce::String ("Basic Shapes"));
            p.history.redo();
            expect (p.state.getWavetable().frames == drawn);

            // A straight line replaces what the drag had drawn so far; smoothing takes the edges off.
            drag (*wave, { 0.0f, h * 0.5f }, { w - 1.0f, h * 0.5f }, juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
            expectLessThan (std::abs ((*p.state.getWavetable().frames[1])[700]), 0.1f);
            e.setShape (makeShape (Shape::Square), "Square");
            drag (*wave, { w * 0.45f, h * 0.5f }, { w * 0.55f, h * 0.5f }, juce::ModifierKeys::rightButtonModifier);
            const auto& smoothed = *p.state.getWavetable().frames[1];
            expectLessThan (std::abs (smoothed[1024] - smoothed[1023]), 0.2f);
            expectWithinAbsoluteError (smoothed[300], 1.0f, 1.0e-4f);

            // Harmonics: raise the third, then remove it
            e.setShape (sine (1), "Sine");
            auto* bars = find<juce::Component> (e, "Harmonics");
            const float bw = (float) bars->getWidth() / 64.0f, bh = (float) bars->getHeight();
            drag (*bars, { bw * 2.5f, 24.0f }, { bw * 2.5f, 24.0f });
            auto spectrum = analyse (*p.state.getWavetable().frames[1]);
            expectWithinAbsoluteError (spectrum.amps[2] / spectrum.amps[0], 1.0f, 0.01f);
            expectLessThan (spectrum.amps[1], 1.0e-3f);
            drag (*bars, { bw * 2.5f, bh * 0.5f }, { bw * 2.5f, bh * 0.5f }, juce::ModifierKeys::rightButtonModifier);
            expectLessThan (analyse (*p.state.getWavetable().frames[1]).amps[2], 1.0e-3f);
            expectEquals (e.getNumFrames(), count);

            // Automation of the position does not move the pen to another frame in the middle of a drag.
            const auto before = p.state.getWavetable().frames;
            wave->mouseDown (mouse (*wave, { 10.0f, 50.0f }, { 10.0f, 50.0f }));
            setParam (p, params::engB_wt_pos, 1.0f);
            wave->mouseDrag (mouse (*wave, { 90.0f, 60.0f }, { 10.0f, 50.0f }));
            wave->mouseUp (mouse (*wave, { 90.0f, 60.0f }, { 10.0f, 50.0f }));
            const auto after = p.state.getWavetable().frames;
            expect (after[1] != before[1] && after.back() == before.back());
        }

        beginTest ("Frames: add, delete, move, morph, process and the keyboard");
        {
            CortexiaAudioProcessor p;
            std::unique_ptr<CortexiaAudioProcessorEditor> editor (dynamic_cast<CortexiaAudioProcessorEditor*> (p.createEditor()));
            auto& e = editor->getWavetableEditor();
            e.open();
            p.history.perform ("Set", [&] { p.state.setWavetable ("T", { makeFrame (sine (1)), makeFrame (sine (2)), makeFrame (sine (3)) }); });
            e.selectFrame (1);
            const auto keys = p.state.getWavetable().frames;
            const auto now = [&p] { return p.state.getWavetable().frames; };

            e.addFrame();
            expectEquals (e.getFrame(), 2);
            expect (now() == Frames { keys[0], keys[1], keys[1], keys[2] });
            p.history.undo();
            e.open();                                               // shows what undo brought back
            expect (now() == keys);
            expectEquals (e.getFrame(), 1);
            e.deleteFrame();
            expect (now() == Frames { keys[0], keys[2] });
            expectEquals (e.getFrame(), 1);
            p.history.undo();
            e.selectFrame (0);
            e.moveFrame (0, 2);
            expect (now() == Frames { keys[1], keys[2], keys[0] });
            expectEquals (e.getFrame(), 2);
            expectEquals (p.history.getUndoName(), juce::String ("Move frame"));
            p.history.undo();

            // The same by dragging the first thumbnail past the second
            e.selectFrame (0);
            auto* strip = find<juce::Component> (e, "Frames");
            drag (*strip, { 30.0f, 20.0f }, { 130.0f, 20.0f });
            expect (now() == Frames { keys[1], keys[0], keys[2] });
            p.history.undo();

            e.selectFrame (0);
            expect (e.keyPressed (juce::KeyPress (juce::KeyPress::rightKey)));
            expectEquals (e.getFrame(), 1);
            e.morphTo (64);
            expectEquals (e.getNumFrames(), 64);
            expectEquals (e.getFrame(), 32);
            e.process ("Invert", invert, false);
            e.process ("Normalize", normalise, true);
            expectEquals (p.history.getUndoName(), juce::String ("Normalize"));
            for (int i = 0; i < 200; ++i)
                e.addFrame();
            expectEquals (e.getNumFrames(), (int) kWavetableFrames);
            while (e.getNumFrames() > 1)
                e.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
            e.deleteFrame();
            expectEquals (e.getNumFrames(), 1);
            e.selectFrame (5);
            expectEquals (e.getFrame(), 0);

            // Everything it covers comes back when it closes.
            auto* knobs = find<ui::WavetableView> (*editor, "Wavetable frames");
            expect (! knobs->getParentComponent()->isVisible());
            expect (e.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
            expect (! e.isVisible() && knobs->getParentComponent()->isVisible());
        }
    }
};

static WavetableTests wavetableTests;
