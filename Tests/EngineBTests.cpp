#include "TestHelpers.h"
#include "DSP/Engines/FactoryWavetables.h"

using namespace testing;

struct EngineBTests final : juce::UnitTest
{
    EngineBTests() : UnitTest ("Wavetable engine and cross-modulation", "engineB") {}

    static void onlyB (CortexiaAudioProcessor& p, float position)
    {
        makeNeutral (p);
        setParam (p, params::engB_enable, 1.0f);
        setParam (p, params::engA_enable, 0.0f);
        setParam (p, params::engB_wt_pos, position);
        setParam (p, params::engA_partials, 16.0f);
    }

    void runTest() override
    {
        beginTest ("This processor's fast table reader matches the plain one");
        {
            juce::Random r (4);
            constexpr int stride = kWavetableSize + 4, n = 4096;
            std::vector<float> table ((size_t) stride * 3 + 1), phase (n), mix (n), gain (n), l (n, 0.1f), rr (n, -0.1f), l2 (l), r2 (rr);
            std::vector<int> offset (n);
            for (auto& v : table) v = r.nextFloat() * 2.0f - 1.0f;
            for (size_t i = 0; i < n; ++i)
            {
                phase[i] = i == 0 ? 0.0f : i == 1 ? 0.99999994f : r.nextFloat();
                mix[i] = r.nextFloat();
                gain[i] = r.nextFloat();
                offset[i] = stride * r.nextInt (2);
            }
            addBlended (table.data() + 1, offset.data(), stride, phase.data(), mix.data(), gain.data(), 0.7f, 0.3f, l.data(), rr.data(), n);
            addBlendedPlain (table.data() + 1, offset.data(), stride, phase.data(), mix.data(), gain.data(), 0.7f, 0.3f, l2.data(), r2.data(), n);
            float worst = 0.0f;
            for (size_t i = 0; i < n; ++i)
                worst = std::max ({ worst, std::abs (l[i] - l2[i]), std::abs (rr[i] - r2[i]) });
            expect (worst < 2.0e-6f, juce::String (worst, 9));
        }

        beginTest ("Mips hold only the harmonics they promise");
        {
            const auto frames = wavetables::generate (0);
            const MipmapWavetable table (frames.data() + 42 * kWavetableSize, 1);   // a sawtooth
            juce::dsp::FFT fft (kWavetableOrder);
            for (int m = 0; m < kWavetableMips; ++m)
            {
                std::vector<float> d (kWavetableSize * 2, 0.0f);
                std::copy_n (table.getMip (m), kWavetableSize, d.begin());
                fft.performFrequencyOnlyForwardTransform (d.data(), true);
                const int top = MipmapWavetable::harmonicsInMip (m);
                expectGreaterThan (d[(size_t) std::min (top, 1023)], 0.2f);
                float above = 0.0f;
                for (int b = top + 1; b < kWavetableSize / 2; ++b)
                    above = std::max (above, d[(size_t) b]);
                expectLessThan (above, 1.0e-2f);
            }
        }

        beginTest ("Every factory table is finite, normalised and distinct");
        {
            for (int i = 0; i < wavetables::getFactoryNames().size(); ++i)
            {
                const auto f = wavetables::generate (i);
                float peak = 0.0f, difference = 0.0f;
                for (size_t s = 0; s < f.size(); ++s)
                {
                    expect (math::isFinite (f[s]));
                    peak = std::max (peak, std::abs (f[s]));
                }
                for (size_t s = 0; s < (size_t) kWavetableSize; ++s)
                    difference += std::abs (f[s] - f[f.size() - (size_t) kWavetableSize + s]);
                expectWithinAbsoluteError (peak, 1.0f, 1.0e-4f);
                expectGreaterThan (difference, 10.0f);
            }
        }

        beginTest ("High notes stay free of audible aliasing");
        {
            for (int quality : { 0, 1, 2 })
                for (int note : { 60, 84, 103 })
                {
                    CortexiaAudioProcessor p;
                    onlyB (p, 0.667f);
                    setParam (p, params::oversampling, (float) quality);
                    const auto out = render (p, 30000, { on (0, note) });
                    const double f0 = juce::MidiMessage::getMidiNoteInHertz (note);
                    const double ratio = inharmonicRatio (out.getReadPointer (0) + 8000, f0, 48000.0, 50.0, 18000.0);
                    logMessage ("  " + juce::String (1 << quality) + "x note " + juce::String (note) + ": aliasing "
                                + juce::String (juce::Decibels::gainToDecibels (ratio), 1) + " dB");
                    expectLessThan (ratio, 0.001);
                }
        }

        beginTest ("Engine A phase-modulates Engine B with the expected Bessel sidebands");
        {
            for (int source : { 0, 1 })
            {
                CortexiaAudioProcessor p;
                onlyB (p, 0.0f);     // sine carrier
                setParam (p, params::engA_enable, 1.0f);
                setParam (p, params::engA_level, 0.0f);     // modulator only
                for (int k = 0; k < kMaxPartials; ++k)
                    p.state.setPartial (k, k == 0 ? 1.0f : 0.0f);
                setParam (p, params::engB_octave, 2.0f);
                setParam (p, params::engB_warp_mode, 1.0f);
                // offset = m * 2 * amount cycles, so an amount of 0.1 is a modulation index of 0.4 pi
                setParam (p, source == 0 ? params::engB_warp_amt : params::xmod_a_to_b_pm, 0.1f);
                const auto out = render (p, 48000, { on (0, 57) });
                const float* x = out.getReadPointer (0) + 8000;
                const double carrier = std::abs (toneAt (x, 32000, 880.0, 48000.0));
                const double side = std::abs (toneAt (x, 32000, 1100.0, 48000.0));
                const double index = 0.4 * juce::MathConstants<double>::pi;
                const double j0 = besselJ (0, index), j1 = besselJ (1, index);
                expectWithinAbsoluteError (side / carrier, j1 / j0, 0.02);
            }
        }

        beginTest ("FM, AM, RM and Sync modes all reshape the spectrum without going unstable");
        {
            for (int mode : { 2, 3, 4, 5 })
            {
                CortexiaAudioProcessor p;
                onlyB (p, 0.0f);
                setParam (p, params::engA_enable, 1.0f);
                setParam (p, params::engA_level, 0.0f);
                setParam (p, params::engB_semi, 7.0f);
                setParam (p, params::engB_warp_mode, (float) mode);
                setParam (p, params::engB_warp_amt, 0.7f);
                const auto out = render (p, 30000, { on (0, 57) });
                const double f = juce::MidiMessage::getMidiNoteInHertz (64);
                expectGreaterThan (inharmonicRatio (out.getReadPointer (0) + 8000, f, 48000.0, 50.0, 18000.0), 0.02);
                expect (allFinite (out));
                expectLessThan (out.getMagnitude (0, 30000), 1.0f);
            }
        }

        beginTest ("Crossover sums flat and routes A low, B high");
        {
            for (double f : { 50.0, 200.0, 1000.0, 8000.0 })
            {
                LinkwitzRileyCrossover x;
                x.setFrequency (200.0f, 48000.0);
                std::vector<float> sum (24000), low (24000);
                for (int i = 0; i < 24000; ++i)
                {
                    float l, h;
                    x.process ((float) std::sin (juce::MathConstants<double>::twoPi * f * i / 48000.0), l, h);
                    sum[(size_t) i] = l + h;
                    low[(size_t) i] = l;
                }
                expectWithinAbsoluteError (std::abs (toneAt (sum.data() + 4800, 19200, f, 48000.0)), 1.0, 0.01);
                if (juce::exactlyEqual (f, 200.0))
                    expectWithinAbsoluteError (std::abs (toneAt (low.data() + 4800, 19200, f, 48000.0)), 0.5, 0.01);
            }

            CortexiaAudioProcessor p;
            makeNeutral (p);
            setParam (p, params::engB_enable, 1.0f);
            setParam (p, params::engA_partials, 16.0f);
            for (int k = 0; k < kMaxPartials; ++k)
                p.state.setPartial (k, k == 0 ? 1.0f : 0.0f);
            setParam (p, params::engB_octave, 3.0f);
            setParam (p, params::mix_mode, 1.0f);
            setParam (p, params::split_freq, 400.0f);
            const auto low = render (p, 30000, { on (0, 45) });    // A at 110 Hz, B at 880 Hz
            const double a = std::abs (toneAt (low.getReadPointer (0) + 8000, 20000, 110.0, 48000.0));
            const double b = std::abs (toneAt (low.getReadPointer (0) + 8000, 20000, 880.0, 48000.0));
            expectGreaterThan (a, 0.05);
            expectGreaterThan (b, 0.05);
            setParam (p, params::engA_octave, 3.0f);
            setParam (p, params::engB_octave, 0.0f);
            const auto swapped = render (p, 30000, { on (0, 45) });
            expectLessThan (std::abs (toneAt (swapped.getReadPointer (0) + 8000, 20000, 110.0, 48000.0)), b * 0.02);
            expectLessThan (std::abs (toneAt (swapped.getReadPointer (0) + 8000, 20000, 880.0, 48000.0)), a * 0.06);
        }

        beginTest ("User wavetables survive a state round trip");
        {
            CortexiaAudioProcessor a, b;
            std::vector<float> frames ((size_t) (3 * kWavetableSize));
            for (size_t i = 0; i < frames.size(); ++i)
                frames[i] = std::sin (0.01f * (float) i);
            a.state.setUserWavetable ("Mine", frames);
            juce::MemoryBlock data;
            a.getStateInformation (data);
            b.setStateInformation (data.getData(), (int) data.getSize());
            expectEquals (b.state.getWavetableName(), juce::String ("Mine"));
            const auto got = b.state.getWavetableFrames();
            expectEquals ((int) got.size(), (int) frames.size());
            float worst = 0.0f;
            for (size_t i = 0; i < got.size() && i < frames.size(); ++i)
                worst = std::max (worst, std::abs (got[i] - frames[i]));
            expectLessThan (worst, 1.0e-4f);
        }
    }
};

static EngineBTests engineBTests;
