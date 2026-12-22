#include "TestHelpers.h"

using namespace testing;

struct FilterTests final : juce::UnitTest
{
    FilterTests() : UnitTest ("Filters", "filter") {}

    static double response (FilterSettings s, double freq, float amp = 0.01f)
    {
        VoiceFilter f;
        f.prepare (48000.0);
        std::vector<float> l (32 * 1500), r (l.size());
        for (size_t i = 0; i < l.size(); ++i)
            l[i] = r[i] = amp * (float) std::sin (juce::MathConstants<double>::twoPi * freq * (double) i / 48000.0);
        for (size_t i = 0; i < l.size(); i += 32)
            f.process (l.data() + i, r.data() + i, 32, s);
        return juce::Decibels::gainToDecibels (std::abs (toneAt (r.data() + 14400, 33600, freq, 48000.0)) / amp);
    }

    void runTest() override
    {
        beginTest ("SVF slopes, passbands and nulls");
        {
            using F = VoiceFilter;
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
                for (int type = 0; type < VoiceFilter::kNumTypes; ++type)
                {
                    VoiceFilter f;
                    f.prepare (48000.0);
                    std::vector<float> l (48000, 0.0f), r (48000, 0.0f);
                    l[0] = r[0] = 1.0f;
                    for (size_t i = 0; i < l.size(); i += 32)
                        f.process (l.data() + i, r.data() + i, 32, { type, cutoff, 1.0f, 24.0f });
                    float peak = 0.0f;
                    for (float v : l)
                    {
                        expect (math::isFinite (v));
                        peak = std::max (peak, std::abs (v));
                    }
                    expectLessThan (peak, 6.0f);
                    if ((type == VoiceFilter::LP12 || type == VoiceFilter::Ladder) && cutoff < 5000.0f)
                        expectGreaterThan (std::abs (toneAt (l.data() + 24000, 24000, cutoff, 48000.0)), 1.0e-3);
                }
        }

        beginTest ("The display shows what each filter really does");
        {
            for (int type = 0; type < VoiceFilter::kNumTypes; ++type)
                for (float cutoff : { 300.0f, 1500.0f })
                    for (float res : { 0.0f, 0.6f })
                        for (double hz : { 80.0, 300.0, 450.0, 760.0, 1500.0, 3000.0 })
                        {
                            const FilterSettings s { type, cutoff, res, 0.0f };
                            const double shown = juce::Decibels::gainToDecibels (VoiceFilter::magnitude (s, hz)), real = response (s, hz, 0.002f);
                            if (shown > -40.0)
                                expectWithinAbsoluteError (real, shown, 0.6, "type " + juce::String (type) + " cutoff " + juce::String (cutoff) + " res " + juce::String (res) + " at " + juce::String (hz));
                        }
        }

        beginTest ("Ladder: 24 dB slope, keeps half its bass, thickens with drive");
        {
            const FilterSettings s { VoiceFilter::Ladder, 500.0f, 0.0f, 0.0f };
            expectWithinAbsoluteError (response (s, 4000.0) - response (s, 2000.0), -24.0, 1.8);
            expectWithinAbsoluteError (response ({ VoiceFilter::Ladder, 2000.0f, 0.9f, 0.0f }, 40.0), -4.3, 0.5);
            expectGreaterThan (response ({ VoiceFilter::Ladder, 1000.0f, 0.95f, 0.0f }, 1000.0, 0.002f), 12.0);
        }

        beginTest ("Combs ring in tune with the note at full keytrack");
        {
            for (double rate : { 44100.0, 48000.0, 96000.0 })
                for (int type : { (int) VoiceFilter::Comb, (int) VoiceFilter::CombOdd })
                    for (float hz : { 55.0f, 261.63f, 1046.5f })
                    {
                        VoiceFilter f;
                        f.prepare (rate);
                        std::vector<float> l ((size_t) rate / 32 * 32), r (l.size());
                        l[0] = r[0] = 1.0f;
                        for (size_t i = 0; i < l.size(); i += 32)
                            f.process (l.data() + i, r.data() + i, 32, { type, hz, 0.97f, 0.0f });
                        // The strongest frequency near the fundamental, in cents from where it should be
                        double best = 0.0, strongest = 0.0;
                        const int start = (int) (rate * 0.02), length = (int) (rate * 0.4);
                        for (double cents = -40.0; cents <= 40.0; cents += 1.0)
                            if (const double level = std::abs (toneAt (l.data() + start, length, hz * std::pow (2.0, cents / 1200.0), rate)); level > strongest)
                            {
                                strongest = level;
                                best = cents;
                            }
                        expectWithinAbsoluteError (best, 0.0, 4.0, "type " + juce::String (type) + " " + juce::String (hz) + " Hz at " + juce::String (rate));
                        const double second = std::abs (toneAt (l.data() + start, length, 2.0 * hz, rate));
                        if (type == VoiceFilter::CombOdd) expectLessThan (second, strongest * 0.1);
                        else                              expectGreaterThan (second, strongest * 0.3);
                    }
        }

        beginTest ("Formant: vowels where they belong, smooth in between");
        {
            const auto a = FormantFilter::frequencies (1000.0f);
            expectWithinAbsoluteError (a[0], 730.0f, 2.0f);
            expectWithinAbsoluteError (a[1], 1090.0f, 3.0f);
            expectWithinAbsoluteError (FormantFilter::frequencies (20.0f)[0], 300.0f, 1.0f);
            expectWithinAbsoluteError (FormantFilter::frequencies (20000.0f)[1], 2290.0f, 5.0f);
            auto last = FormantFilter::frequencies (100.0f);
            for (float c = 100.0f; c < 10000.0f; c *= 1.02f)
            {
                const auto now = FormantFilter::frequencies (c);
                for (size_t i = 0; i < now.size(); ++i)
                    expectWithinAbsoluteError (now[i] / last[i], 1.0f, 0.03f);
                last = now;
            }
            expectGreaterThan (response ({ VoiceFilter::Formant, 1000.0f, 0.7f, 0.0f }, 730.0) - response ({ VoiceFilter::Formant, 1000.0f, 0.7f, 0.0f }, 250.0), 12.0);
        }

        beginTest ("Changing type mid-note starts clean, and sweeping stays free of clicks");
        {
            VoiceFilter f;
            f.prepare (48000.0);
            std::vector<float> l (32), r (32);
            for (int b = 0; b < 200; ++b)
            {
                std::fill (l.begin(), l.end(), 0.5f);
                std::fill (r.begin(), r.end(), 0.5f);
                f.process (l.data(), r.data(), 32, { VoiceFilter::Comb, 100.0f, 1.0f, 0.0f });
            }
            for (int type : { (int) VoiceFilter::Ladder, (int) VoiceFilter::Comb, (int) VoiceFilter::LP24 })
            {
                std::fill (l.begin(), l.end(), 0.0f);
                std::fill (r.begin(), r.end(), 0.0f);
                f.process (l.data(), r.data(), 32, { type, 100.0f, 1.0f, 0.0f });
                for (float v : l) expectEquals (v, 0.0f);
            }

            for (int type = VoiceFilter::Ladder; type < VoiceFilter::kNumTypes; ++type)
            {
                VoiceFilter sweep;
                sweep.prepare (48000.0);
                std::vector<float> x (48000), y (x.size());
                for (size_t i = 0; i < x.size(); ++i)
                    x[i] = y[i] = 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * 200.0 * (double) i / 48000.0);
                for (size_t i = 0; i < x.size(); i += 32)
                    sweep.process (x.data() + i, y.data() + i, 32, { type, 200.0f * std::pow (20.0f, (float) i / 48000.0f), 0.5f, 0.0f });
                float step = 0.0f;
                for (size_t i = 4801; i < x.size(); ++i)
                    step = std::max (step, std::abs (x[i] - x[i - 1]));
                expectLessThan (step, 0.09f, "type " + juce::String (type));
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
