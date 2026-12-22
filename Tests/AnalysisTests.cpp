#include <juce_audio_formats/juce_audio_formats.h>
#include "State/HarmonicAnalysis.h"
#include "TestHelpers.h"

using namespace testing;

struct AnalysisTests final : juce::UnitTest
{
    AnalysisTests() : UnitTest ("Audio to partials", "analysis") {}

    static juce::File write (const juce::AudioBuffer<float>& b, double sampleRate)
    {
        const auto file = juce::File::createTempFile (".wav");
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sampleRate)
                                                                                .withNumChannels (b.getNumChannels()).withBitsPerSample (24));
        writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return file;
    }

    void runTest() override
    {
        beginTest ("Finds pitch and harmonic levels across the keyboard");
        for (const double sr : { 44100.0, 96000.0 })
            for (const double f0 : { 41.2, 137.3, 441.7, 1760.0 })
            {
                juce::Random random (5);
                std::vector<float> x ((size_t) (sr * 1.2));
                const double amps[] { 0.5, 1.0, 0.1, 0.7, 0.0, 0.3, 0.02, 0.25 };
                for (size_t i = 0; i < x.size(); ++i)
                {
                    const double t = (double) i / sr;
                    double v = 0.0;
                    for (int k = 1; k <= 8; ++k)
                        v += amps[k - 1] * std::sin (juce::MathConstants<double>::twoPi * std::fmod (f0 * k * t + 0.13 * k * k, 1.0));
                    x[i] = (float) (0.3 * v * std::min (1.0, t * 50.0) * std::exp (-1.5 * t)) + 1.0e-4f * (random.nextFloat() - 0.5f);
                }
                const auto s = analyseHarmonics (x.data(), (int) x.size(), sr);
                const juce::String where = juce::String (f0, 1) + " Hz at " + juce::String (sr);
                expect (s.pitched, where);
                expectWithinAbsoluteError (s.fundamental / (float) f0, 1.0f, 0.0015f, where);
                for (int k = 1; k <= 8; ++k)
                    expectWithinAbsoluteError (s.amps[(size_t) k - 1], (float) amps[k - 1], 0.02f, where + ", partial " + juce::String (k));
            }

        beginTest ("A rendered Engine A note reads back as its own partials");
        {
            CortexiaAudioProcessor a, b;
            makeNeutral (a);
            juce::Random random (9);
            for (int k = 0; k < kMaxPartials; ++k)
                a.state.setPartial (k, k == 0 ? 1.0f : k < 60 ? (0.1f + 0.9f * random.nextFloat()) / std::sqrt ((float) (k + 1)) : 0.0f);
            const auto file = write (render (a, 48000, { on (0, 45) }), 48000.0);
            juce::String message;
            expect (b.importSpectrum (file, false, message).wasOk());
            expect (b.importSpectrum (file, true, message).wasOk());
            for (size_t k = 0; k < 60; ++k)
                expectEquals (b.state.morphAmps[k].load(), b.state.partialAmps[k].load());
            b.history.undo();
            file.deleteFile();
            logMessage ("  " + message);
            expect (message.contains ("A2"));
            for (int k = 0; k < 60; ++k)
                expectWithinAbsoluteError (b.state.partialAmps[(size_t) k].load(), a.state.partialAmps[(size_t) k].load(), 0.03f, "partial " + juce::String (k + 1));
            expectWithinAbsoluteError (b.apvts.getRawParameterValue ("engA_partials")->load(), 60.0f, 3.0f);
            b.history.undo();
            expectEquals (b.state.partialAmps[1].load(), 0.5f);
        }

        beginTest ("Noise, silence, clicks and files that are not audio are handled");
        {
            CortexiaAudioProcessor p;
            juce::Random random (3);
            juce::AudioBuffer<float> noise (2, 48000), silence (1, 48000), click (1, 300);
            for (int i = 0; i < 48000; ++i)
                for (int c = 0; c < 2; ++c)
                    noise.setSample (c, i, random.nextFloat() - 0.5f);
            silence.clear();
            click.clear();
            click.setSample (0, 5, 1.0f);
            juce::String message;
            auto file = write (noise, 48000.0);
            expect (p.importSpectrum (file, false, message).wasOk());
            expect (message.contains ("No clear pitch"), message);
            for (auto& a : p.state.partialAmps)
                expect (math::isFinite (a.load()));
            file.deleteFile();
            const auto before = p.presets.createStateXml()->toString();
            for (auto* b : { &silence, &click })
            {
                file = write (*b, 48000.0);
                expect (p.importSpectrum (file, false, message).failed());
                file.deleteFile();
            }
            file = juce::File::createTempFile (".wav");
            file.replaceWithText ("not audio");
            expect (p.importSpectrum (file, false, message).failed());
            file.deleteFile();
            expectEquals (p.presets.createStateXml()->toString(), before);
        }
    }
};

static AnalysisTests analysisTests;
