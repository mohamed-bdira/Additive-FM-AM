#include "TestHelpers.h"

using namespace testing;

struct VoiceTests final : juce::UnitTest
{
    VoiceTests() : UnitTest ("Additive core and voices", "voice") {}

    static void sine (CortexiaAudioProcessor& p)
    {
        makeNeutral (p);
        setParam (p, params::engA_partials, 16.0f);
        for (int k = 0; k < kMaxPartials; ++k)
            p.state.setPartial (k, k == 0 ? 1.0f : 0.0f);
    }

    void runTest() override
    {
        beginTest ("Envelope segments land on time");
        {
            for (float curve : { 0.0f, 0.6f, 1.0f })
            {
                AhdsrEnvelope e;
                e.setSettings ({ 10.0f, 5.0f, 20.0f, 0.5f, 30.0f, curve }, 48000.0);
                e.noteOn();
                e.advance (478);
                expectLessThan (e.getValue(), 1.0f);
                e.advance (4);
                expectWithinAbsoluteError (e.getValue(), 1.0f, 1.0e-4f);
                e.advance (240 + 960 + 4);
                expectWithinAbsoluteError (e.getValue(), 0.5f, 1.0e-3f);
                e.noteOff();
                e.advance (1400);
                expect (e.isActive());
                e.advance (60);
                expect (! e.isActive());
            }
        }

        beginTest ("Polyphonic notes sound at the right pitch");
        {
            CortexiaAudioProcessor p;
            sine (p);
            const auto out = render (p, 48000, { on (0, 57), on (0, 64), on (0, 69) });
            const float* x = out.getReadPointer (0) + 8000;
            for (int note : { 57, 64, 69 })
            {
                const double f = juce::MidiMessage::getMidiNoteInHertz (note);
                const double target = std::abs (toneAt (x, 32000, f, 48000.0));
                expectGreaterThan (target, 0.05);
                expectLessThan (std::abs (toneAt (x, 32000, f * 1.03, 48000.0)), target * 0.01);
            }
        }

        beginTest ("Pitch bend follows the bend range");
        {
            CortexiaAudioProcessor p;
            sine (p);
            setParam (p, params::bend_range, 12.0f);
            const auto out = render (p, 48000, { on (0, 57), { 100, juce::MidiMessage::pitchWheel (1, 16383) } });
            expectGreaterThan (std::abs (toneAt (out.getReadPointer (0) + 8000, 32000, 440.0, 48000.0)), 0.05);
        }

        beginTest ("Output does not depend on host block size");
        {
            juce::AudioBuffer<float> ref;
            for (int block : { 256, 1, 17, 480, 2048 })
            {
                CortexiaAudioProcessor p;
                sine (p);
                auto out = render (p, 9600, { on (100, 60), on (777, 67), off (4000, 60) }, 48000.0, block);
                if (block == 256) { ref = out; continue; }
                float worst = 0.0f;
                for (int i = 0; i < 9600; ++i)
                    worst = std::max (worst, std::abs (out.getSample (0, i) - ref.getSample (0, i)));
                expectLessThan (worst, 1.0e-4f, "block " + juce::String (block));
            }
        }

        beginTest ("Stealing respects polyphony and does not click");
        {
            CortexiaAudioProcessor p;
            sine (p);
            setParam (p, params::polyphony, 2.0f);
            std::vector<TimedMessage> events;
            for (int i = 0; i < 12; ++i)
                events.push_back (on (i * 2400, 48 + i));
            int most = 0;
            const auto out = render (p, 30000, events, 48000.0, 256, [&] (int) { most = std::max (most, p.getNumActiveVoices()); });
            expectEquals (most, 2);
            // Two sines at most 250 Hz and amplitude 0.25 move under 0.02 per sample.
            expectLessThan (maxStep (out.getReadPointer (0), 30000), 0.03f);
            expect (allFinite (out));
        }

        beginTest ("Sustain pedal holds, release frees every voice");
        {
            CortexiaAudioProcessor p;
            sine (p);
            render (p, 4800, { { 0, juce::MidiMessage::controllerEvent (1, 64, 127) }, on (10, 60), off (1000, 60) });
            expectEquals (p.getNumActiveVoices(), 1);
            render (p, 24000, { { 0, juce::MidiMessage::controllerEvent (1, 64, 127) }, on (10, 60), off (1000, 60),
                                { 2000, juce::MidiMessage::controllerEvent (1, 64, 0) } });
            expectEquals (p.getNumActiveVoices(), 0);
        }

        beginTest ("Mono mode is legato and returns to the held key");
        {
            CortexiaAudioProcessor p;
            sine (p);
            setParam (p, params::polyphony, 1.0f);
            const auto out = render (p, 60000, { on (0, 57), on (10000, 69), off (20000, 69) });
            expectEquals (p.getNumActiveVoices(), 1);
            expectGreaterThan (std::abs (toneAt (out.getReadPointer (0) + 12000, 7000, 440.0, 48000.0)), 0.05);
            expectGreaterThan (std::abs (toneAt (out.getReadPointer (0) + 24000, 30000, 220.0, 48000.0)), 0.05);
        }
    }
};

static VoiceTests voiceTests;
