#include "DSP/Modulation/Arpeggiator.h"
#include "TestHelpers.h"

using namespace testing;

struct ArpTests final : juce::UnitTest
{
    ArpTests() : UnitTest ("Arpeggiator", "arp") {}

    struct Event { int time, note, velocity; };
    static constexpr int kStep = 6000;      // 1/16 at 120 bpm, 48 kHz

    static Arpeggiator::Settings plain (int mode = Arpeggiator::Up)
    {
        Arpeggiator::Settings s;
        s.on = true;
        s.mode = mode;
        s.level.fill (1.0f);
        return s;
    }

    // Runs the arpeggiator alone, in awkward block sizes, and records what it plays.
    struct Runner
    {
        Arpeggiator arp;
        std::vector<Event> events;
        int time = 0;

        void run (const Arpeggiator::Settings& s, int samples, std::optional<double> ppq = {}, double jitter = 0.0)
        {
            const auto send = [this] (int, int note, int velocity) { events.push_back ({ time, note, velocity }); };
            const int start = time, end = time + samples;
            while (time < end)
            {
                const int block = std::min (441, end - time);
                if (ppq)
                    arp.beginBlock (s, 24000.0, *ppq + (time - start) / 24000.0 + (time / 441 % 2 == 0 ? jitter : -jitter));
                else
                    arp.beginBlock (s, 24000.0, {});
                for (int pos = 0; pos < block;)
                {
                    arp.tick (send);
                    const int n = arp.samplesToNext (std::min (32, block - pos));
                    arp.advance (n);
                    pos += n;
                    time += n;
                }
            }
            arp.tick (send);
        }

        std::vector<Event> ons() const
        {
            std::vector<Event> r;
            for (const auto& e : events)
                if (e.velocity > 0) r.push_back (e);
            return r;
        }
        juce::String notes() const
        {
            juce::StringArray t;
            for (const auto& e : ons()) t.add (juce::String (e.note));
            return t.joinIntoString (" ");
        }
        int stillOn() const
        {
            int n = 0;
            for (const auto& e : events) n += e.velocity > 0 ? 1 : -1;
            return n;
        }
    };

    static void chord (Arpeggiator& a) { a.keyDown (1, 64, 100); a.keyDown (1, 60, 100); a.keyDown (1, 67, 100); }

    void runTest() override
    {
        beginTest ("Orders and octaves");
        {
            const std::pair<int, const char*> cases[] { { Arpeggiator::Up, "60 64 67 72 76 79 60 64" }, { Arpeggiator::Down, "79 76 72 67 64 60 79 76" },
                                                        { Arpeggiator::UpDown, "60 64 67 72 76 79 76 72" }, { Arpeggiator::AsPlayed, "64 60 67 76 72 79 64 60" } };
            for (const auto& [mode, expected] : cases)
            {
                Runner r;
                auto s = plain (mode);
                s.octaves = 2;
                r.arp.beginBlock (s, 24000.0, {});
                chord (r.arp);
                r.run (s, kStep * 8 - 10);
                expectEquals (r.notes(), juce::String (expected));
            }
            Runner r;
            r.arp.beginBlock (plain (Arpeggiator::Chord), 24000.0, {});
            chord (r.arp);
            r.run (plain (Arpeggiator::Chord), kStep * 2 - 10);
            expectEquals (r.notes(), juce::String ("60 64 67 60 64 67"));

            Runner q;
            auto s = plain (Arpeggiator::Random);
            q.arp.beginBlock (s, 24000.0, {});
            chord (q.arp);
            q.run (s, kStep * 60);
            const auto ons = q.ons();
            int seen[3] {};
            for (size_t i = 0; i < ons.size(); ++i)
            {
                ++seen[ons[i].note == 60 ? 0 : ons[i].note == 64 ? 1 : 2];
                expect (i == 0 || ons[i].note != ons[i - 1].note);
            }
            expect (seen[0] > 8 && seen[1] > 8 && seen[2] > 8);
        }

        beginTest ("Steps are sample-exact, with gate, rests, levels, transpose and swing");
        {
            Runner r;
            auto s = plain();
            s.steps = 4;
            s.level = { 1.0f, 0.5f, 0.0f, 1.0f };
            s.transpose = { 0, 12, 0, -5 };
            s.gate = 0.25f;
            s.swing = 0.5f;
            r.arp.beginBlock (s, 24000.0, {});
            r.arp.keyDown (1, 60, 100);
            r.run (s, kStep * 8 - 100);
            const auto on = r.ons();
            expectEquals (r.notes(), juce::String ("60 72 55 60 72 55"));
            const int times[] { 0, 7500, 19500, 24000, 31500, 43500 };
            for (size_t i = 0; i < 6 && i < on.size(); ++i)
                expectWithinAbsoluteError (on[i].time, times[i], 1);
            expectEquals (on[1].velocity, 50);
            expectWithinAbsoluteError (r.events[1].time, 7500 / 4, 1);      // the first step is the longer one
            expectEquals (r.stillOn(), 0);
        }

        beginTest ("Follows the host's grid, wherever the key comes and however the host rounds");
        for (double jitter : { 0.0, 1.0e-4 })
        {
            Runner r;
            const auto s = plain();
            const double start = 15.9;      // a 1/16 line lies 0.1 beat ahead
            r.arp.beginBlock (s, 24000.0, start);
            r.arp.keyDown (1, 60, 100);
            r.run (s, 48000, start, jitter);
            const auto on = r.ons();
            expectEquals ((int) on.size(), 8);
            for (size_t i = 0; i < on.size(); ++i)
                expectWithinAbsoluteError (on[i].time, 2400 + (int) i * kStep, 4);

            Runner late;                     // 10% late: play at once instead of losing the step
            late.arp.beginBlock (s, 24000.0, 4.025);
            late.arp.keyDown (1, 60, 100);
            late.run (s, 6000, 4.025);
            expectEquals (late.ons().front().time, 0);
            expectWithinAbsoluteError (late.ons()[1].time, 5400, 1);

            // Jumping back, as a loop does, neither hangs nor doubles.
            r.events.clear();
            r.run (s, 12000 - 10, 8.0);
            expectEquals ((int) r.ons().size(), 2);
        }

        beginTest ("Releasing the keys ends the pattern; hold and the pedal keep it");
        {
            Runner r;
            auto s = plain();
            s.gate = 1.0f;
            r.arp.beginBlock (s, 24000.0, {});
            chord (r.arp);
            r.run (s, kStep * 2 + 100);
            expectEquals (r.stillOn(), 1);
            for (int n : { 60, 64, 67 }) r.arp.keyUp (1, n);
            r.run (s, 50000);
            expectEquals (r.stillOn(), 0);
            expectEquals ((int) r.ons().size(), 3);

            for (const bool pedal : { false, true })
            {
                Runner h;
                s.hold = ! pedal;
                h.arp.beginBlock (s, 24000.0, {});
                h.arp.setPedal (pedal);
                chord (h.arp);
                for (int n : { 60, 64, 67 }) h.arp.keyUp (1, n);
                h.run (s, kStep * 3 - 10);
                expectEquals (h.notes(), juce::String ("60 64 67"));
                h.arp.keyDown (1, 50, 100);       // a new chord takes over
                h.arp.keyDown (1, 53, 100);
                h.arp.keyUp (1, 50);
                h.events.clear();
                h.run (s, kStep * 2);
                expect (h.notes().startsWith ("50 53"), h.notes());
                h.arp.keyUp (1, 53);
                h.arp.setPedal (false);
                s.hold = false;
                h.run (s, kStep * 2);
                expectEquals (h.arp.getCurrentStep(), -1);
            }
        }

        beginTest ("Through the plugin: follows a playing host, and switches cleanly under a held chord");
        {
            struct Head final : juce::AudioPlayHead
            {
                juce::Optional<PositionInfo> getPosition() const override
                {
                    PositionInfo i;
                    i.setBpm (120.0);
                    i.setIsPlaying (playing);
                    i.setPpqPosition (ppq);
                    return i;
                }
                double ppq = 0.0;
                bool playing = true;
            } head;

            CortexiaAudioProcessor p;
            makeNeutral (p);
            setParam (p, params::engA_partials, 16.0f);
            setParam (p, params::env1_a, 0.1f);
            setParam (p, params::env1_r, 5.0f);
            setParam (p, params::arp_enable, 1.0f);
            setParam (p, params::arp_gate, 0.4f);
            p.setPlayHead (&head);
            const auto out = render (p, 48000, { on (0, 60), on (0, 67) }, 48000.0, 480, [&] (int pos) { head.ppq = 2.1 + pos / 24000.0; });
            int onsets = 0, firstOnset = -1;
            for (int i = 0; i + 240 <= 48000; i += 240)
                if (out.getMagnitude (i, 240) > 0.02f && (i == 0 || out.getMagnitude (i - 240, 240) < 0.002f))
                {
                    ++onsets;
                    if (firstOnset < 0) firstOnset = i;
                }
            expectEquals (onsets, 8);
            expectWithinAbsoluteError (firstOnset, 3600, 240);
            expect (p.getArpStep() >= 0);

            head.playing = false;
            int voices = 0;
            render (p, 96000, { on (0, 60), on (0, 64), on (0, 67), off (72000, 60), off (72000, 64), off (72000, 67) }, 48000.0, 480, [&] (int pos)
            {
                if (pos == 24000) setParam (p, params::arp_enable, 0.0f);
                if (pos == 28800) expectEquals (p.getNumActiveVoices(), 0);
                if (pos == 33600) setParam (p, params::arp_enable, 1.0f);      // the keys are still down
                if (pos > 33600 && pos < 72000) voices = std::max (voices, p.getNumActiveVoices());
            });
            expect (voices >= 1);
            expectEquals (p.getNumActiveVoices(), 0);
            p.setPlayHead (nullptr);
        }
    }
};

static ArpTests arpTests;
