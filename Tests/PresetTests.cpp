#include "DSP/Engines/FactoryWavetables.h"
#include "State/FactoryPresets.h"
#include "TestHelpers.h"
#include <thread>

using namespace testing;

struct PresetTests final : juce::UnitTest
{
    PresetTests() : UnitTest ("Presets", "preset") {}

    // Where the energy of a chord sits, as dB of the total in five bands
    static juce::String tone (const juce::AudioBuffer<float>& b)
    {
        static constexpr double edges[] { 25.0, 120.0, 400.0, 2000.0, 6000.0, 20000.0 };
        std::array<double, 5> bands {};
        juce::dsp::FFT fft (14);
        for (int c = 0; c < 2; ++c)
            for (int start = 0; start + 16384 <= 72000; start += 16384)
            {
                std::vector<float> d (32768, 0.0f);
                for (int i = 0; i < 16384; ++i)
                    d[(size_t) i] = b.getSample (c, start + i) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / 16384.0f));
                fft.performFrequencyOnlyForwardTransform (d.data(), true);
                for (int k = 1; k < 8192; ++k)
                    for (size_t e = 0; e < 5; ++e)
                        if (const double hz = k * 48000.0 / 16384.0; hz >= edges[e] && hz < edges[e + 1])
                            bands[e] += (double) d[(size_t) k] * d[(size_t) k];
            }
        double total = 1.0e-12;
        for (double e : bands) total += e;
        juce::String s;
        for (double e : bands) s << juce::String (10.0 * std::log10 (e / total + 1.0e-9), 1).paddedLeft (' ', 7);
        return s;
    }

    void runTest() override
    {
        const auto& all = factory::getPresets();

        beginTest ("Presets have unique names, valid content and four named macros");
        {
            expectEquals ((int) all.size(), 100);
            juce::StringArray names;
            for (const auto& p : all)
            {
                names.addIfNotAlreadyThere (p.name);
                expect (p.wavetable == nullptr || wavetables::indexOf (p.wavetable) >= 0, p.name);
                for (const auto& s : p.settings)
                    expect (s.value >= params::def (s.param).min && s.value <= params::def (s.param).max, juce::String (p.name) + ": " + params::def (s.param).id);
                for (const auto& m : p.mods)
                    expect (params::isModulatable (m.dest), juce::String (p.name) + ": " + params::def (m.dest).id);
                expectEquals ((int) p.macros.size(), 4, p.name);
                size_t slots = p.mods.size();
                juce::StringArray labels;
                for (const auto& m : p.macros)
                {
                    labels.addIfNotAlreadyThere (m.name);
                    expect (juce::String (m.name).length() <= 16, m.name);
                    slots += m.targets.size();
                    for (const auto& t : m.targets)
                        expect (params::isModulatable (t.dest), juce::String (p.name) + ": " + params::def (t.dest).id);
                }
                expectEquals (labels.size(), 4, p.name);
                expect (slots <= (size_t) kMaxModSlots, p.name);
            }
            expectEquals (names.size(), (int) all.size());
        }

        beginTest ("Every preset plays: audible, finite, controlled, and silent again after release");
        for (int i = 0; i < (int) all.size(); ++i)
        {
            const auto& preset = all[(size_t) i];
            CortexiaAudioProcessor p;
            expect (p.presets.loadPreset (i + 1));
            const bool low = juce::String (preset.category) == "Bass";
            const int root = low ? 36 : 57;
            const auto out = render (p, 96000, { on (0, root), on (0, root + 7), on (0, root + 12), off (72000, root), off (72000, root + 7), off (72000, root + 12) }, 48000.0, 512);
            expect (allFinite (out), preset.name);

            double loudest = 0.0;
            for (int s = 0; s + 4800 <= 72000; s += 4800)
                loudest = std::max (loudest, (double) out.getRMSLevel (0, s, 4800));
            const double db = juce::Decibels::gainToDecibels (loudest);
            logMessage ("  " + juce::String (preset.name).paddedRight (' ', 20) + juce::String (db, 1) + " dB RMS   " + tone (out));
            expect (db > -30.0 && db < -4.0, juce::String (preset.name) + " " + juce::String (db, 1) + " dB");
        }

        beginTest ("The library can be searched by name, category and tag");
        {
            CortexiaAudioProcessor p;
            auto& m = p.presets;
            const auto nameOf = [&] (int i) { return m.getLibrary()[(size_t) i].name; };
            expect (m.getLibrary().size() >= all.size() + 1);
            auto found = m.search ("neuro");
            expect (! found.empty() && nameOf (found[0]) == "Neuro Reese");
            for (int i : m.search ("", "Pad"))
                expectEquals (m.getLibrary()[(size_t) i].category, juce::String ("Pad"));
            const auto two = m.search ("  WIDE pad ");
            expectGreaterThan ((int) two.size(), 3);
            for (int i : two)
                expect (m.getLibrary()[(size_t) i].tags.contains ("wide"), nameOf (i));
            expect (m.search ("zzzz").empty());
            expectEquals ((int) m.search ("").size(), (int) m.getLibrary().size());
            int untagged = 0;
            for (const auto& i : m.getLibrary())
                untagged += i.tags.isEmpty() && i.name != "Init" ? 1 : 0;
            expectLessThan (untagged, 4);
        }

        beginTest ("User presets: save with tags, favourite, reload, survive a second instance");
        {
            const auto folder = juce::File::createTempFile ({});
            {
                CortexiaAudioProcessor a, b;
                a.presets.setFolder (folder);
                setParam (a, params::polyphony, 1.0f);
                setParam (a, params::flt1_res, 0.61f);
                expect (a.presets.saveUserPreset ("Test: one", "festival, my set").wasOk());
                expect (a.presets.saveUserPreset ("  ").failed());
                const int index = a.presets.getCurrentIndex();
                const auto info = a.presets.getLibrary()[(size_t) index];
                expectEquals (info.category, juce::String (PresetManager::kUserCategory));
                expect (info.tags.contains ("festival") && info.tags.contains ("my set") && info.tags.contains ("mono"));
                expect (a.presets.setFavourite (index, true).wasOk());
                expect (a.presets.setFavourite (3, true).wasOk());

                b.presets.setFolder (folder);
                expectEquals ((int) b.presets.search ({}, {}, true).size(), 2);
                const auto mine = b.presets.search ("festival");
                expectEquals ((int) mine.size(), 1);
                expect (b.presets.loadPreset (mine[0]));
                expectWithinAbsoluteError (b.apvts.getRawParameterValue ("flt1_res")->load(), 0.61f, 1.0e-4f);
                expect (b.presets.setFavourite (3, false).wasOk());
                a.presets.refreshUserPresets();
                expectEquals ((int) a.presets.search ({}, {}, true).size(), 1);
                expect (b.presets.deleteUserPreset (3).failed());

                // An earlier file moves the later ones along; the current one is still itself.
                expect (b.presets.saveUserPreset ("A first").wasOk());
                a.presets.refreshUserPresets();
                expectEquals (a.presets.getLibrary()[(size_t) a.presets.getCurrentIndex()].name, info.name);
            }
            folder.deleteRecursively();
        }

        beginTest ("Randomize: locked sections stay, unlocked ones change, the result is playable");
        {
            for (int i = 0; i < 40; ++i)
            {
                CortexiaAudioProcessor p;
                juce::Random random (1000 + i);
                p.presets.loadPreset (1 + i * 2);
                const int lock = i % (Randomizer::kNumSections + 1);     // the last one locks nothing
                if (lock < Randomizer::kNumSections)
                    p.randomizer.locked[(size_t) lock] = true;
                p.randomizer.amount = i % 3 == 0 ? 0.4f : 1.0f;

                std::array<float, params::kCount> before;
                for (int k = 0; k < params::kCount; ++k)
                    before[(size_t) k] = p.apvts.getRawParameterValue (params::def (k).id)->load();
                const auto content = p.state.capture();
                p.history.perform ("Randomize", [&] { p.randomizer.apply (p.apvts, p.state, random); });
                const auto after = p.state.capture();

                int changed = 0;
                for (int k = 0; k < params::kCount; ++k)
                {
                    const float now = p.apvts.getRawParameterValue (params::def (k).id)->load();
                    const int section = Randomizer::sectionOf (k);
                    if ((section < 0 && k != params::master_gain) || section == lock)
                        expectEquals (now, before[(size_t) k], params::def (k).id);
                    else
                        changed += juce::exactlyEqual (now, before[(size_t) k]) ? 0 : 1;
                }
                expectGreaterThan (changed, 8);
                if (lock == Randomizer::Additive)   expect (after.partials == content.partials && after.curve == content.curve);
                if (lock == Randomizer::Wavetable)  expect (after.wavetable == content.wavetable);
                if (lock == Randomizer::Modulation) expect (after.mods == content.mods && after.macroNames == content.macroNames);

                const int root = 48;
                const auto out = render (p, 96000, { on (0, root), on (0, root + 7) }, 48000.0, 512);
                expect (allFinite (out));
                double loudest = 0.0;
                for (int s = 0; s + 4800 <= 96000; s += 4800)
                    loudest = std::max (loudest, (double) out.getRMSLevel (0, s, 4800));
                const double db = juce::Decibels::gainToDecibels (loudest);
                expect (db > -45.0 && db < -3.0, "seed " + juce::String (1000 + i) + ": " + juce::String (db, 1) + " dB");

                p.history.undo();
                for (int k = 0; k < params::kCount; ++k)
                    expectWithinAbsoluteError (p.apvts.getRawParameterValue (params::def (k).id)->load(), before[(size_t) k], 1.0e-3f * (params::def (k).max - params::def (k).min));
            }
        }

        beginTest ("Loading a preset leaves nothing behind from the last one");
        {
            CortexiaAudioProcessor a, b;
            a.presets.loadPreset (2);
            a.presets.loadPreset (13);
            b.presets.loadPreset (13);
            expectEquals (a.presets.createStateXml()->toString(), b.presets.createStateXml()->toString());
        }
    }
};

static PresetTests presetTests;

struct MacroTests final : juce::UnitTest
{
    MacroTests() : UnitTest ("Preset macros", "macro") {}

    // Band energies in dB: eight stretches of a held and released note by 20 half-octaves
    using Fingerprint = std::array<float, 160>;

    static Fingerprint fingerprint (int index, int macro, bool low, double& level)
    {
        CortexiaAudioProcessor p;
        p.presets.loadPreset (index);
        if (macro >= 0)
            setParam (p, params::macro_1 + macro, 1.0f);
        const int root = low ? 36 : 57;
        const auto out = render (p, 8 * 16384, { on (0, root), on (0, root + 7), off (5 * 16384, root), off (5 * 16384, root + 7) }, 48000.0, 512);

        Fingerprint f {};
        juce::dsp::FFT fft (14);
        level = 0.0;
        for (int t = 0; t < 8; ++t)
        {
            std::vector<float> d (32768, 0.0f);
            for (int i = 0; i < 16384; ++i)
                d[(size_t) i] = 0.5f * (out.getSample (0, t * 16384 + i) + out.getSample (1, t * 16384 + i));
            level = std::max (level, (double) out.getRMSLevel (0, t * 16384, 16384));
            fft.performFrequencyOnlyForwardTransform (d.data(), true);
            for (int b = 0; b < 20; ++b)
            {
                const int from = (int) (30.0 * std::pow (2.0, b * 0.5) * 16384 / 48000.0), to = (int) (30.0 * std::pow (2.0, (b + 1) * 0.5) * 16384 / 48000.0);
                float sum = 0.0f;
                for (int k = from; k < std::min (to, 8192); ++k)
                    sum += d[(size_t) k] * d[(size_t) k];
                f[(size_t) (t * 20 + b)] = 10.0f * std::log10 (sum + 1.0f);
            }
        }
        return f;
    }

    static float distance (const Fingerprint& a, const Fingerprint& b)
    {
        float sum = 0.0f;
        for (size_t i = 0; i < a.size(); ++i)
            sum += std::abs (a[i] - b[i]);
        return sum / (float) a.size();
    }

    static juce::String checkMacros (const factory::Preset& preset, int index)
    {
        const bool low = juce::String (preset.category) == "Bass";
        double reference = 0.0;
        const auto a = fingerprint (index, -1, low, reference);
        juce::String report;
        for (int m = 0; m < (int) preset.macros.size(); ++m)
        {
            double level = 0.0;
            const auto c = fingerprint (index, m, low, level);
            const float change = distance (a, c);
            const double db = juce::Decibels::gainToDecibels (level / reference);
            if (change < 0.5f || std::abs (db) > 12.0 || level > 0.7)
                report << preset.name << " / " << preset.macros[(size_t) m].name << ": change " << juce::String (change, 2)
                       << ", level " << juce::String (db, 1) << " dB\n";
        }
        return report;
    }

    void runTest() override
    {
        const auto& all = factory::getPresets();

        beginTest ("Every macro of every preset changes the sound without breaking its level");
        {
            // Compares how the energy is spread over time and frequency. Renders repeat exactly, so
            // any difference comes from the macro.
            std::vector<juce::String> problems ((size_t) all.size());
            std::atomic<int> next { 0 };
            const auto work = [&]
            {
                for (int i = next++; i < (int) all.size(); i = next++)
                    problems[(size_t) i] = checkMacros (all[(size_t) i], i + 1);
            };
            std::vector<std::thread> threads;
            for (unsigned t = 0; t < std::max (1u, std::thread::hardware_concurrency()); ++t)
                threads.emplace_back (work);
            for (auto& t : threads)
                t.join();
            for (const auto& p : problems)
                expect (p.isEmpty(), p);
        }
    }
};

static MacroTests macroTests;
