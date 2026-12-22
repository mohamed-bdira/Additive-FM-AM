#include "TestHelpers.h"

using namespace testing;

struct SpectralTests final : juce::UnitTest
{
    SpectralTests() : UnitTest ("Spectral iFFT engine", "spectral") {}

    static void additive (CortexiaAudioProcessor& p, float partials)
    {
        makeNeutral (p);
        setParam (p, params::engA_partials, partials);
        setParam (p, params::env1_a, 0.1f);
        setParam (p, params::engA_level, 1.0f);
    }

    // What the additive engine should produce, summed in double precision.
    static std::vector<double> reference (int n, double sampleRate, int latency, int partials,
                                          const std::function<double (int)>& amp, const std::function<double (double)>& f0At)
    {
        std::vector<double> out ((size_t) n, 0.0);
        double phase = 0.0;
        for (int i = latency; i < n; ++i)
        {
            for (int k = 1; k <= partials; ++k)
                out[(size_t) i] += amp (k) * std::sin (juce::MathConstants<double>::twoPi * std::fmod (phase * k, 1.0));
            phase += f0At ((i - latency) / sampleRate) / sampleRate;
        }

        // The master bus removes DC with a 5 Hz one-pole, which shifts low partials slightly.
        double dc = 0.0;
        for (auto& v : out)
        {
            dc += (v - dc) * juce::MathConstants<double>::twoPi * 5.0 / sampleRate;
            v -= dc;
        }
        return out;
    }

    void runTest() override
    {
        beginTest ("Latency is 256 samples with the iFFT, zero without");
        {
            for (float partials : { 16.0f, 17.0f, 512.0f })
            {
                CortexiaAudioProcessor p;
                additive (p, partials);
                const auto out = render (p, 4800, { on (100, 60) });
                expectEquals (p.getLatencySamples(), partials > 16.0f ? 256 : 0);
                int first = 0;
                while (first < 4800 && std::abs (out.getSample (0, first)) < 1.0e-3f)
                    ++first;
                expectWithinAbsoluteError (first, 100 + p.getLatencySamples(), 6);
            }
        }

        beginTest ("Morph blends every partial from one shape to the other, and can be modulated");
        {
            // Partials on both sides of the bank/iFFT border
            const int low = 4, high = 40;
            for (float morph : { 0.0f, 0.25f, 1.0f })
                for (bool byMacro : { false, true })
                {
                    CortexiaAudioProcessor p;
                    additive (p, 64.0f);
                    for (int k = 0; k < kMaxPartials; ++k)
                    {
                        p.state.setPartial (k, k == low ? 0.8f : k == high ? 0.2f : 0.0f);
                        p.state.setMorphPartial (k, k == low ? 0.1f : k == high ? 0.6f : 0.0f);
                    }
                    if (byMacro)
                    {
                        p.state.matrix.setSlot (0, { ModSource::Macro1, false, params::engA_morph, 1.0f });
                        setParam (p, params::macro_1, morph);
                    }
                    else
                        setParam (p, params::engA_morph, morph);
                    const auto out = render (p, 48000, { on (0, 45) });
                    const double gain = 0.25 * juce::Decibels::decibelsToGain (-6.0);
                    expectWithinAbsoluteError (std::abs (toneAt (out.getReadPointer (0, 9600), 28800, 110.0 * (low + 1), 48000.0)) / gain, (double) math::lerp (0.8f, 0.1f, morph), 0.01);
                    expectWithinAbsoluteError (std::abs (toneAt (out.getReadPointer (0, 9600), 28800, 110.0 * (high + 1), 48000.0)) / gain, (double) math::lerp (0.2f, 0.6f, morph), 0.01);
                }
        }

        beginTest ("Low bank and iFFT match an exact additive reference, including the attack");
        {
            // Pitches whose partials fall between bins, at two sample rates
            for (double sampleRate : { 48000.0, 96000.0 })
                for (int note : { 29, 45, 58, 70 })
                {
                    CortexiaAudioProcessor p;
                    additive (p, 100.0f);
                    const double f0 = juce::MidiMessage::getMidiNoteInHertz (note);
                    const int partials = std::min (100, (int) (sampleRate * 0.45 / f0));
                    for (int k = 0; k < kMaxPartials; ++k)
                        p.state.setPartial (k, k < partials ? 1.0f / (float) (k + 1) : 0.0f);
                    const int n = 24000;
                    const auto out = render (p, n, { on (0, note) }, sampleRate);
                    const auto ref = reference (n, sampleRate, 256, partials, [] (int k) { return 1.0 / k; }, [f0] (double) { return f0; });

                    const double gain = 0.5 * 0.5 * juce::Decibels::decibelsToGain (-6.0);
                    double error = 0.0, power = 0.0;
                    for (int i = 300; i < n; ++i)
                    {
                        const double r = ref[(size_t) i] * gain;
                        error += juce::square (out.getSample (0, i) - r);
                        power += r * r;
                    }
                    const double db = 10.0 * std::log10 (error / power);
                    logMessage ("  " + juce::String (sampleRate) + " Hz, note " + juce::String (note) + ": residual " + juce::String (db, 1) + " dB");
                    expectLessThan (db, -45.0);
                }
        }

        beginTest ("Partials 16 and 17 stay phase-locked through a pitch bend");
        {
            CortexiaAudioProcessor p;
            additive (p, 64.0f);
            setParam (p, params::bend_range, 12.0f);
            for (int k = 0; k < kMaxPartials; ++k)
                p.state.setPartial (k, k == 15 || k == 16 ? 0.5f : 0.0f);
            std::vector<TimedMessage> events { on (0, 45) };
            for (int i = 0; i < 160; ++i)
                events.push_back ({ 4800 + i * 100, juce::MidiMessage::pitchWheel (1, juce::jmin (16383, 8192 + i * 52)) });
            const auto out = render (p, 60000, events);

            const double f0 = 110.0 * std::pow (2.0, (8192 + 159 * 52 - 8192) / 8191.0);
            const float* x = out.getReadPointer (0) + 28000;
            const double a16 = std::arg (toneAt (x, 24000, 16.0 * f0, 48000.0));
            const double a17 = std::arg (toneAt (x, 24000, 17.0 * f0, 48000.0));
            // For sines sharing one fundamental phase t: a_k = 2 pi k t - pi/2. The difference gives
            // t modulo 1, which must then explain a16 on its own.
            const double t = (a17 - a16) / juce::MathConstants<double>::twoPi;
            const double lock = std::remainder (a16 - (juce::MathConstants<double>::twoPi * 16.0 * t - juce::MathConstants<double>::halfPi),
                                                juce::MathConstants<double>::twoPi);
            logMessage ("  lock error " + juce::String (lock, 4) + " rad");
            expectWithinAbsoluteError (lock, 0.0, 0.35);    // 16x-magnified measurement error
        }

        beginTest ("Prism, odd/even, blur, curve and partial count shape the spectrum");
        {
            const auto level = [] (CortexiaAudioProcessor& p, double f)
            {
                const auto out = render (p, 24000, { on (0, 45) });
                return std::abs (toneAt (out.getReadPointer (0) + 4000, 19200, f, 48000.0));
            };
            const double f0 = 110.0;
            {
                CortexiaAudioProcessor p;
                additive (p, 64.0f);
                const double even = level (p, f0 * 20.0), odd = level (p, f0 * 21.0);
                setParam (p, params::engA_odd_even, -1.0f);
                expectLessThan (level (p, f0 * 20.0), even * 0.01);
                expectWithinAbsoluteError (level (p, f0 * 21.0), odd, odd * 0.05);
                setParam (p, params::engA_odd_even, 1.0f);
                expectLessThan (level (p, f0 * 21.0), odd * 0.01);
                setParam (p, params::engA_odd_even, 0.0f);
                setParam (p, params::engA_partials, 20.0f);
                expectLessThan (level (p, f0 * 21.0), odd * 0.01);
                setParam (p, params::engA_partials, 64.0f);
                for (int i = 128; i < kSpectralCurveSize; ++i)
                    p.state.setCurvePoint (i, 0.0f);     // cut everything above about 640 Hz
                expectLessThan (level (p, f0 * 21.0), odd * 0.01);
                expectGreaterThan (level (p, f0), 0.05);
            }
            {
                CortexiaAudioProcessor p;
                additive (p, 64.0f);
                setParam (p, params::engA_prism, 0.5f);
                const double shifted = f0 * (30.0 + 0.5 * 2.5 * std::sin (30 * 0.35));
                expectGreaterThan (level (p, shifted), 5.0 * level (p, f0 * 30.0));
            }
            {
                CortexiaAudioProcessor p;
                additive (p, 64.0f);
                for (int k = 0; k < kMaxPartials; ++k)
                    p.state.setPartial (k, k == 29 ? 1.0f : 0.0f);
                expectLessThan (level (p, f0 * 32.0), 1.0e-3);
                setParam (p, params::engA_blur, 1.0f);
                expectGreaterThan (level (p, f0 * 32.0), 5.0e-3);
            }
        }

        beginTest ("Unison widens the stereo image without changing loudness much");
        {
            double rms[2];
            for (int i = 0; i < 2; ++i)
            {
                CortexiaAudioProcessor p;
                additive (p, 256.0f);
                setParam (p, params::engA_unison_v, i == 0 ? 1.0f : 8.0f);
                const auto out = render (p, 48000, { on (0, 45) });
                rms[i] = out.getRMSLevel (0, 8000, 40000);
                double side = 0.0;
                for (int s = 8000; s < 48000; ++s)
                    side += std::abs (out.getSample (0, s) - out.getSample (1, s));
                if (i == 0) expectLessThan (side, 1.0); else expectGreaterThan (side, 500.0);
            }
            expectWithinAbsoluteError (rms[1] / rms[0], 1.0, 0.35);
        }
    }
};

static SpectralTests spectralTests;
