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
                    for (int id : { params::dist_enable, params::ott_enable, params::chorus_enable, params::delay_enable, params::reverb_enable })
                        setParam (p, id, 1.0f);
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
