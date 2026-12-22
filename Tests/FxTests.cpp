#include "TestHelpers.h"

using namespace testing;

struct FxTests final : juce::UnitTest
{
    FxTests() : UnitTest ("Master FX", "fx") {}

    struct Stereo { std::vector<float> l, r; };

    template <typename Fx>
    static Stereo run (Fx& fx, const typename Fx::Settings& s, Stereo x)
    {
        for (size_t i = 0; i < x.l.size(); i += 32)
            fx.process (x.l.data() + i, x.r.data() + i, 32, s);
        return x;
    }

    static Stereo noise (int n, float amp)
    {
        juce::Random r (7);
        Stereo s { std::vector<float> ((size_t) n), std::vector<float> ((size_t) n) };
        for (auto* ch : { &s.l, &s.r })
            for (auto& v : *ch) v = amp * (r.nextFloat() * 2.0f - 1.0f);
        return s;
    }

    static Stereo impulse (int n)
    {
        Stereo s { std::vector<float> ((size_t) n, 0.0f), std::vector<float> ((size_t) n, 0.0f) };
        s.l[0] = s.r[0] = 1.0f;
        return s;
    }

    static double rms (const std::vector<float>& x, int from, int to)
    {
        double e = 0.0;
        for (int i = from; i < to; ++i) e += juce::square ((double) x[(size_t) i]);
        return std::sqrt (e / (to - from));
    }

    void runTest() override
    {
        beginTest ("Limiter never exceeds its ceiling");
        {
            MasterLimiter lim;
            lim.prepare (48000.0);
            const auto out = run (lim, { -3.0f, 80.0f }, noise (48000, 8.0f));
            float peak = 0.0f;
            for (float v : out.l) peak = std::max (peak, std::abs (v));
            expectLessOrEqual (peak, juce::Decibels::decibelsToGain (-3.0f) * 1.0001f);
            expectGreaterThan (peak, 0.6f);

            lim.reset();
            const auto clean = noise (4800, 0.3f);
            expect (run (lim, { -0.3f, 80.0f }, clean).l == clean.l, "quiet audio must pass untouched");
        }

        beginTest ("OTT pulls quiet up and loud down");
        {
            const auto gainFor = [] (float amp)
            {
                MultibandOtt ott;
                ott.prepare (48000.0);
                const auto in = noise (48000, amp);
                return juce::Decibels::gainToDecibels (rms (run (ott, { 1.0f, 1.0f, 0.0f }, in).l, 24000, 48000) / rms (in.l, 24000, 48000));
            };
            const double quiet = gainFor (0.01f), loud = gainFor (1.0f);
            logMessage ("  quiet " + juce::String (quiet, 1) + " dB, loud " + juce::String (loud, 1) + " dB");
            expectGreaterThan (quiet, 8.0);
            expectLessThan (loud, 0.0);

            MultibandOtt flat;
            flat.prepare (48000.0);
            const auto in = noise (48000, 0.1f);
            expectWithinAbsoluteError (rms (run (flat, { 0.0f, 1.0f, 0.0f }, in).l, 24000, 48000) / rms (in.l, 24000, 48000), 1.0, 0.03);
        }

        beginTest ("Delay repeats arrive on time and decay by the feedback amount");
        {
            SpectralDelay d;
            d.prepare (48000.0);
            Stereo x = impulse (96000);
            for (int i = 0; i < 480; ++i)   // 10 ms burst at 1 kHz, clear of the feedback filters
                x.l[(size_t) i] = x.r[(size_t) i] = (float) std::sin (math::kTwoPi * 1000.0f * (float) i / 48000.0f);
            const auto out = run (d, { 250.0f, 0.5f, 0.0f, 0.5f }, x);
            const double first = rms (out.l, 12000, 12480), second = rms (out.l, 24000, 24480);
            expectWithinAbsoluteError (first, rms (x.l, 0, 480) * 0.5, 0.01);
            expectWithinAbsoluteError (second / first, 0.5, 0.04);
            expectLessThan (rms (out.l, 6000, 11900), 1.0e-3);
        }

        beginTest ("Delay blur smears the echo and stays stable at full feedback");
        {
            SpectralDelay d;
            d.prepare (48000.0);
            const auto out = run (d, { 100.0f, 0.95f, 1.0f, 1.0f }, noise (480000, 0.5f));
            for (float v : out.l) expect (math::isFinite (v) && std::abs (v) < 8.0f);
        }

        beginTest ("Reverb decays by 60 dB in roughly the requested time");
        {
            for (float seconds : { 1.0f, 4.0f })
            {
                AlgorithmicReverb rv;
                rv.prepare (48000.0);
                const int n = (int) (seconds * 48000.0f) + 9600;
                const auto out = run (rv, { 0.6f, seconds, 0.0f, 1.0f }, impulse (n / 32 * 32));
                const int early = 9600, late = early + (int) (seconds * 24000.0f);
                const double drop = juce::Decibels::gainToDecibels (rms (out.l, late, late + 4800) / rms (out.l, early, early + 4800));
                logMessage ("  T60 " + juce::String (seconds, 1) + " s: " + juce::String (drop, 1) + " dB after half of it");
                expectWithinAbsoluteError (drop, -30.0, 6.0);
            }
        }

        beginTest ("Every effect combination stays finite across sample rates and extreme settings");
        {
            for (double sampleRate : { 22050.0, 44100.0, 192000.0 })
                for (int mode = 0; mode < 4; ++mode)
                {
                    CortexiaAudioProcessor p;
                    for (int id : { params::dist_enable, params::ott_enable, params::chorus_enable, params::delay_enable, params::reverb_enable, params::eq_enable })
                        setParam (p, id, 1.0f);
                    for (int id : { params::eq_low_gain, params::eq_mid1_gain, params::eq_mid2_gain, params::eq_high_gain })
                        setParam (p, id, 18.0f);
                    setParam (p, params::eq_mid1_q, 12.0f);
                    setParam (p, params::eq_high_freq, 20000.0f);
                    setParam (p, params::dist_mode, (float) mode);
                    setParam (p, params::dist_drive, 36.0f);
                    setParam (p, params::ott_depth, 1.0f);
                    setParam (p, params::delay_feedback, 0.95f);
                    setParam (p, params::delay_time, 30.0f);
                    setParam (p, params::reverb_decay, 20.0f);
                    const auto out = render (p, 24000, { on (0, 36), on (0, 48), on (200, 60), off (9000, 36) }, sampleRate, 441);
                    expect (allFinite (out));
                    expectGreaterThan (out.getMagnitude (0, 24000), 0.05f);
                    expectLessOrEqual (out.getMagnitude (0, 24000), 0.967f);
                }
        }

        beginTest ("EQ does nothing when flat, and each band does what it says");
        {
            ParametricEq eq;
            eq.prepare (48000.0);
            const ParametricEq::Settings flat { { { 100.0f, 0.0f }, { 400.0f, 0.0f, 1.0f }, { 2500.0f, 0.0f, 1.0f }, { 8000.0f, 0.0f } } };
            const auto dry = noise (4800, 0.5f);
            const auto same = run (eq, flat, dry);
            float worst = 0.0f;
            for (size_t i = 0; i < dry.l.size(); ++i) worst = std::max (worst, std::abs (same.l[i] - dry.l[i]));
            expectLessThan (worst, 1.0e-6f);

            // Gain of a steady sine through the real filter, in dB
            const auto measure = [&] (const ParametricEq::Settings& s, float hz)
            {
                eq.reset();
                Stereo x { std::vector<float> (48000), std::vector<float> (48000) };
                for (size_t i = 0; i < x.l.size(); ++i)
                    x.l[i] = x.r[i] = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * (double) i / 48000.0);
                const double before = rms (x.l, 24000, 48000);
                return (float) juce::Decibels::gainToDecibels (rms (run (eq, s, x).l, 24000, 48000) / before);
            };
            for (int band = 0; band < ParametricEq::kNumBands; ++band)
                for (float gain : { 12.0f, -12.0f })
                {
                    auto s = flat;
                    s[(size_t) band].gainDb = gain;
                    const bool shelf = band == 0 || band == 3;
                    const float f = s[(size_t) band].hz;
                    expectWithinAbsoluteError (measure (s, f), shelf ? gain * 0.5f : gain, 0.05f);
                    expectWithinAbsoluteError (measure (s, band == 0 ? 20.0f : band == 3 ? 20000.0f : f * 30.0f > 20000.0f ? f / 30.0f : f * 30.0f), shelf ? gain : 0.0f, 0.3f);
                    // The drawn curve is the real one.
                    for (float hz : { 50.0f, 300.0f, 3000.0f, 12000.0f })
                    {
                        float drawn = 1.0f;
                        for (int b = 0; b < ParametricEq::kNumBands; ++b)
                            drawn *= ParametricEq::Coefs::make (b, s[(size_t) b], 48000.0f).gainAt (hz, 48000.0f);
                        expectWithinAbsoluteError (juce::Decibels::gainToDecibels (drawn), measure (s, hz), 0.05f);
                    }
                }
        }

        beginTest ("Sweeping an EQ band does not click");
        {
            // A 220 Hz sine through a narrow boost sweeping four octaves, twice a second. Clicks are
            // broadband, so what is left far above the sine shows them.
            const auto residue = [&] (bool glide)
            {
                ParametricEq eq;
                eq.prepare (48000.0);
                ParametricEq::Settings s { { { 100.0f, 0.0f }, { 220.0f, 18.0f, 4.0f }, { 2500.0f, 0.0f, 1.0f }, { 8000.0f, 0.0f } } };
                double y1 = 0.0, y2 = 0.0, y3 = 0.0, worst = 0.0;
                for (int i = 0; i < 96000; i += 32)
                {
                    std::array<float, 32> l, r;
                    for (int k = 0; k < 32; ++k)
                        l[(size_t) k] = r[(size_t) k] = 0.1f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * (i + k) / 48000.0);
                    s[1].hz = 220.0f * std::pow (2.0f, 2.0f * (float) std::sin (juce::MathConstants<double>::twoPi * 2.0 * i / 48000.0));
                    if (glide)
                        eq.process (l.data(), r.data(), 32, s);
                    else
                        for (int k = 0; k < 32; ++k)            // the same jumps, without the glide
                            eq.process (l.data() + k, r.data() + k, 1, s);
                    for (float v : l)
                    {
                        if (i > 4800) worst = std::max (worst, std::abs (v - 3.0 * y1 + 3.0 * y2 - y3));
                        y3 = y2; y2 = y1; y1 = v;
                    }
                }
                return juce::Decibels::gainToDecibels (worst);
            };
            const auto smooth = residue (true), stepped = residue (false);
            logMessage ("  sweep residue: " + juce::String (smooth, 1) + " dB gliding, " + juce::String (stepped, 1) + " dB in steps");
            expect (smooth < -65.0 && smooth < stepped - 12.0);
        }

        beginTest ("Effect order: moves, repairs incomplete lists");
        {
            const auto text = [] (FxOrder o) { juce::String t; for (int i = 0; i < kNumFx; ++i) t << (int) o[i]; return t; };
            FxOrder o;
            expectEquals (text (o), juce::String ("012345"));
            o.move (Fx::Reverb, 1);
            expectEquals (text (o), juce::String ("041235"));
            o.move (Fx::Distortion, 99);
            expectEquals (text (o), juce::String ("412350"));
            expectEquals (text (FxOrder::fromList (std::vector<Fx> {})), juce::String ("012345"));
            expectEquals (text (FxOrder::fromList (std::vector<Fx> { Fx::Reverb, Fx::Distortion, Fx::Reverb, Fx::Count })), juce::String ("450123"));
        }

        beginTest ("The order decides what each effect hears");
        {
            // A distorted reverb is far more compressed than a reverbed distortion, and rings at another level.
            const auto level = [] (bool reverbFirst)
            {
                CortexiaAudioProcessor p;
                makeNeutral (p);
                setParam (p, params::engA_partials, 16.0f);
                setParam (p, params::dist_enable, 1.0f);
                setParam (p, params::dist_drive, 36.0f);
                setParam (p, params::reverb_enable, 1.0f);
                setParam (p, params::reverb_mix, 0.5f);
                setParam (p, params::env1_r, 5.0f);
                FxOrder o;
                if (reverbFirst) o.move (Fx::Reverb, 0);
                p.state.fxOrder.store (o);
                const auto out = render (p, 48000, { on (0, 50), off (12000, 50) });
                return juce::Decibels::gainToDecibels (out.getRMSLevel (0, 24000, 12000));     // the tail
            };
            const float normal = level (false), swapped = level (true);
            logMessage ("  tail: distortion first " + juce::String (normal, 1) + " dB, reverb first " + juce::String (swapped, 1) + " dB");
            expect (swapped > normal + 6.0f);
        }

        beginTest ("Reordering while playing does not click");
        {
            CortexiaAudioProcessor p;
            makeNeutral (p);
            setParam (p, params::engA_partials, 16.0f);
            for (int k = 1; k < kMaxPartials; ++k) p.state.setPartial (k, 0.0f);
            for (int id : { params::dist_enable, params::chorus_enable, params::delay_enable, params::reverb_enable })
                setParam (p, id, 1.0f);
            setParam (p, params::dist_drive, 0.0f);
            setParam (p, params::delay_time, 60.0f);
            const auto run = [&] (bool swaps)
            {
                p.state.fxOrder.store ({});
                const auto out = render (p, 96000, { on (0, 57) }, 48000.0, 480, [&] (int pos)
                {
                    if (swaps && pos >= 48000 && pos % 4800 == 0)
                    {
                        auto o = p.state.fxOrder.load();
                        o.move (static_cast<Fx> (pos / 4800 % kNumFx), pos / 4800 * 2 % kNumFx);
                        p.state.fxOrder.store (o);
                    }
                });
                expect (allFinite (out));
                return maxStep (out.getReadPointer (0, 24000), 72000);
            };
            const float steady = run (false), moving = run (true);
            logMessage ("  largest step: " + juce::String (steady, 5) + " steady, " + juce::String (moving, 5) + " while reordering");
            expect (moving < steady * 1.5f);
        }

        beginTest ("Toggling an effect does not click");
        {
            CortexiaAudioProcessor p;
            makeNeutral (p);
            for (int k = 1; k < kMaxPartials; ++k) p.state.setPartial (k, 0.0f);
            const auto out = render (p, 48000, { on (0, 57) }, 48000.0, 256, [&] (int pos)
            {
                if (pos == 12800) setParam (p, params::reverb_enable, 1.0f);
                if (pos == 25600) setParam (p, params::reverb_enable, 0.0f);
            });
            expectLessThan (maxStep (out.getReadPointer (0) + 2000, 46000), 0.012f);
        }
    }
};

static FxTests fxTests;
