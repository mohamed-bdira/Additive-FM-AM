#include "TestHelpers.h"

using namespace testing;

struct FilterTests final : juce::UnitTest
{
    FilterTests() : UnitTest ("Filters", "filter") {}

    static double response (ZdfSvfFilter::Settings s, double freq, float amp = 0.01f)
    {
        ZdfSvfFilter f;
        f.reset();
        std::vector<float> l (32 * 1500), r (l.size());
        for (size_t i = 0; i < l.size(); ++i)
            l[i] = r[i] = amp * (float) std::sin (juce::MathConstants<double>::twoPi * freq * (double) i / 48000.0);
        for (size_t i = 0; i < l.size(); i += 32)
            f.process (l.data() + i, r.data() + i, 32, s, 48000.0);
        return juce::Decibels::gainToDecibels (std::abs (toneAt (r.data() + 14400, 33600, freq, 48000.0)) / amp);
    }

    void runTest() override
    {
        beginTest ("SVF slopes, passbands and nulls");
        {
            using F = ZdfSvfFilter;
            expectWithinAbsoluteError (response ({ F::LP24, 1000.0f, 0.3f, 0.0f }, 50.0), 0.0, 0.2);
            expectWithinAbsoluteError (response ({ F::LP24, 500.0f, 0.3f, 0.0f }, 4000.0) - response ({ F::LP24, 500.0f, 0.3f, 0.0f }, 2000.0), -24.0, 1.8);
            expectWithinAbsoluteError (response ({ F::LP12, 500.0f, 0.3f, 0.0f }, 4000.0) - response ({ F::LP12, 500.0f, 0.3f, 0.0f }, 2000.0), -12.0, 1.0);
            expectWithinAbsoluteError (response ({ F::HP, 4000.0f, 0.3f, 0.0f }, 500.0) - response ({ F::HP, 4000.0f, 0.3f, 0.0f }, 1000.0), -12.0, 1.0);
            expectWithinAbsoluteError (response ({ F::HP, 200.0f, 0.3f, 0.0f }, 5000.0), 0.0, 0.2);
            expectWithinAbsoluteError (response ({ F::BP, 1000.0f, 0.8f, 0.0f }, 1000.0), 0.0, 0.2);
            expectLessThan (response ({ F::Notch, 1000.0f, 0.5f, 0.0f }, 1000.0), -40.0);
            expectGreaterThan (response ({ F::LP24, 1000.0f, 0.95f, 0.0f }, 1000.0), 12.0);
        }

        beginTest ("Full resonance self-oscillates at the cutoff and stays bounded");
        {
            for (float cutoff : { 60.0f, 1000.0f, 8000.0f, 20000.0f })
                for (int type = 0; type < 5; ++type)
                {
                    ZdfSvfFilter f;
                    f.reset();
                    std::vector<float> l (48000, 0.0f), r (48000, 0.0f);
                    l[0] = r[0] = 1.0f;
                    for (size_t i = 0; i < l.size(); i += 32)
                        f.process (l.data() + i, r.data() + i, 32, { type, cutoff, 1.0f, 24.0f }, 48000.0);
                    float peak = 0.0f;
                    for (float v : l)
                    {
                        expect (math::isFinite (v));
                        peak = std::max (peak, std::abs (v));
                    }
                    expectLessThan (peak, 6.0f);
                    if (type == ZdfSvfFilter::LP12 && cutoff < 5000.0f)
                        expectGreaterThan (std::abs (toneAt (l.data() + 24000, 24000, cutoff, 48000.0)), 1.0e-3);
                }
        }

        beginTest ("Resonator tuning follows chords and scales");
        {
            const auto notes = [] (std::initializer_list<int> held, int scale)
            {
                std::array<bool, 128> on {};
                for (int n : held) on[(size_t) n] = true;
                ResonatorTuning t;
                t.update (on, scale);
                std::vector<int> out;
                for (float f : t.frequency)
                    if (f > 0.0f)
                        out.push_back (juce::roundToInt (69.0 + 12.0 * std::log2 (f / 440.0)));
                return out;
            };
            expect (notes ({ 36, 40, 43 }, 0) == std::vector<int> { 36, 40, 43, 48, 52, 55, 60, 64, 67, 72, 76, 79, 84, 88, 91, 96 });
            const auto minor = notes ({ 36 }, ResonatorTuning::Minor);
            expect (std::vector<int> (minor.begin(), minor.begin() + 8) == std::vector<int> { 36, 38, 39, 41, 43, 44, 46, 48 });
            const auto major = notes ({ 36 }, ResonatorTuning::Major);
            expect (std::vector<int> (major.begin(), major.begin() + 8) == std::vector<int> { 36, 38, 40, 41, 43, 45, 47, 48 });
            const auto fifths = notes ({ 36, 48 }, ResonatorTuning::Fifths);    // an octave is still one pitch class
            expect (std::vector<int> (fifths.begin(), fifths.begin() + 5) == std::vector<int> { 36, 43, 48, 55, 60 });
            for (float f : { 12000.0f })
                expectLessThan (juce::MidiMessage::getMidiNoteInHertz (notes ({ 100 }, 0).back()), (double) f + 1.0);
        }

        beginTest ("Resonator turns a noisy FM bass into the held chord");
        {
            CortexiaAudioProcessor p;
            makeNeutral (p);
            setParam (p, params::engA_enable, 1.0f);
            setParam (p, params::engA_level, 0.0f);
            setParam (p, params::engB_enable, 1.0f);
            setParam (p, params::engB_fine, 37.0f);            // inharmonic FM spreads energy everywhere
            setParam (p, params::engB_semi, 5.0f);
            setParam (p, params::engB_warp_mode, 1.0f);
            setParam (p, params::engB_warp_amt, 1.0f);
            setParam (p, params::flt2_enable, 1.0f);
            setParam (p, params::flt2_mix, 1.0f);
            setParam (p, params::flt2_q, 80.0f);
            const auto out = render (p, 96000, { on (0, 36), on (0, 43) });
            const float* x = out.getReadPointer (0) + 24000;
            const auto band = [x] (double note)
            {
                // energy in a quarter-tone window around the note
                double e = 0.0;
                const double f = 440.0 * std::pow (2.0, (note - 69.0) / 12.0);
                for (int i = -6; i <= 6; ++i)
                    e += std::norm (toneAt (x, 72000, f * std::pow (2.0, i * 0.04 / 12.0), 48000.0));
                return e;
            };
            double in = 0.0, between = 0.0;
            for (int n : { 60, 67, 72, 79 }) in += band (n);
            for (int n : { 63, 64, 70, 76 }) between += band (n);
            logMessage ("  chord to non-chord energy " + juce::String (10.0 * std::log10 (in / between), 1) + " dB");
            expectGreaterThan (in / between, 4.0);
            expect (allFinite (out));
        }
    }
};

static FilterTests filterTests;
