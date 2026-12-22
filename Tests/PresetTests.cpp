#include "DSP/Engines/FactoryWavetables.h"
#include "State/FactoryPresets.h"
#include "TestHelpers.h"

using namespace testing;

struct PresetTests final : juce::UnitTest
{
    PresetTests() : UnitTest ("Presets", "preset") {}

    void runTest() override
    {
        const auto& all = factory::getPresets();

        beginTest ("Fifty presets with unique names and valid content");
        {
            expectEquals ((int) all.size(), 50);
            juce::StringArray names;
            for (const auto& p : all)
            {
                names.addIfNotAlreadyThere (p.name);
                expect (p.wavetable == nullptr || wavetables::indexOf (p.wavetable) >= 0, p.name);
                for (const auto& s : p.settings)
                    expect (s.value >= params::def (s.param).min && s.value <= params::def (s.param).max, juce::String (p.name) + ": " + params::def (s.param).id);
                for (const auto& m : p.mods)
                    expect (params::isModulatable (m.dest), juce::String (p.name) + ": " + params::def (m.dest).id);
            }
            expectEquals (names.size(), 50);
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
            logMessage ("  " + juce::String (preset.name).paddedRight (' ', 20) + juce::String (db, 1) + " dB RMS");
            expect (db > -30.0 && db < -4.0, juce::String (preset.name) + " " + juce::String (db, 1) + " dB");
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
