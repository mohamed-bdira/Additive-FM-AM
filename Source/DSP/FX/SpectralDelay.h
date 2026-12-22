#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include "DSP/Core/MathApprox.h"
#include "DelayLine.h"

namespace cortexia
{
    // Stereo delay whose repeats pass through an STFT that smears magnitudes over time and
    // scatters phases. Every pass around the feedback loop blurs further, dissolving the echoes
    // into a wash. The STFT's own latency is taken out of the delay time.
    class SpectralDelay
    {
    public:
        struct Settings { float timeMs = 375.0f, feedback = 0.4f, blur = 0.3f, mix = 0.3f; };
        static constexpr float kMaxSeconds = 4.0f;

        SpectralDelay() : fft (kOrder)
        {
            for (int i = 0; i < kSize; ++i)
                window[static_cast<size_t> (i)] = 0.5f - 0.5f * std::cos (math::kTwoPi * static_cast<float> (i) / kSize);
        }

        void prepare (double sr)
        {
            sampleRate = static_cast<float> (sr);
            for (auto& c : channels)
                c.line.prepare (static_cast<int> (sr * kMaxSeconds));
            reset();
        }

        void reset() noexcept
        {
            for (auto& c : channels)
            {
                c.line.clear();
                c.input.fill (0.0f);
                c.output.fill (0.0f);
                c.magnitude.fill (0.0f);
                c.lowpass = c.highpass = 0.0f;
            }
            position = 0;
            primed = false;
        }

        void process (float* left, float* right, int n, const Settings& s) noexcept
        {
            const float target = std::clamp (s.timeMs * 0.001f * sampleRate - static_cast<float> (kSize), 0.0f, kMaxSeconds * sampleRate - 1.0f);
            if (! primed) { delay = target; mix = s.mix; primed = true; }
            const float dm = (s.mix - mix) / static_cast<float> (n);
            const float glide = 1.0f - std::exp (-1.0f / (0.05f * sampleRate));
            const float lp = 1.0f - std::exp (-math::kTwoPi * 9000.0f / sampleRate);
            const float hp = 1.0f - std::exp (-math::kTwoPi * 90.0f / sampleRate);
            float* io[2] { left, right };

            for (int i = 0; i < n; ++i)
            {
                delay += (target - delay) * glide;     // moving the time bends the pitch, like tape
                mix += dm;

                for (size_t c = 0; c < 2; ++c)
                {
                    auto& ch = channels[c];
                    const auto p = static_cast<size_t> (position);
                    const float wet = ch.output[p];
                    ch.output[p] = 0.0f;

                    ch.lowpass += (wet - ch.lowpass) * lp;
                    ch.highpass += (ch.lowpass - ch.highpass) * hp;
                    const float feedback = 1.5f * math::fastTanh ((ch.lowpass - ch.highpass) * s.feedback * (1.0f / 1.5f));

                    ch.line.push (io[c][i] + feedback);
                    ch.input[p] = ch.line.read (delay);
                    io[c][i] += (wet - io[c][i]) * mix;
                }

                position = (position + 1) & (kSize - 1);
                // The two sides take turns, half a hop apart, to keep the load even.
                if ((position & (kHop / 2 - 1)) == 0)
                    blurFrame (channels[(position & (kHop / 2)) != 0 ? 1 : 0], s.blur);
            }
            mix = s.mix;
        }

    private:
        static constexpr int kOrder = 10, kSize = 1 << kOrder, kHop = kSize / 4;

        struct Channel
        {
            DelayLine line;
            std::array<float, kSize> input {}, output {};
            std::array<float, kSize / 2 + 1> magnitude {};
            float lowpass = 0.0f, highpass = 0.0f;
        };

        void blurFrame (Channel& ch, float blur) noexcept
        {
            for (int i = 0; i < kSize; ++i)
                work[static_cast<size_t> (i)] = ch.input[static_cast<size_t> ((position + i) & (kSize - 1))] * window[static_cast<size_t> (i)];
            std::fill (work.begin() + kSize, work.end(), 0.0f);

            if (blur > 0.001f)
            {
                fft.performRealOnlyForwardTransform (work.data(), true);
                const float follow = 1.0f - 0.94f * std::sqrt (blur);
                const float keep = math::cosCycles (blur * 0.25f), scatter = math::sinCycles (blur * 0.25f);
                for (int b = 0; b <= kSize / 2; ++b)
                {
                    float& re = work[static_cast<size_t> (2 * b)];
                    float& im = work[static_cast<size_t> (2 * b + 1)];
                    float& m = ch.magnitude[static_cast<size_t> (b)];
                    m += (std::sqrt (re * re + im * im) - m) * follow;
                    const float angle = random.nextFloat();
                    re = keep * re + scatter * m * math::cosCycles (angle);
                    im = keep * im + scatter * m * math::sinCycles (angle);
                }
                work[1] = work[static_cast<size_t> (kSize + 1)] = 0.0f;
                fft.performRealOnlyInverseTransform (work.data());
            }

            constexpr float scale = 1.0f / 1.5f;    // Hann^2 at 75% overlap
            for (int i = 0; i < kSize; ++i)
                ch.output[static_cast<size_t> ((position + i) & (kSize - 1))] += work[static_cast<size_t> (i)] * window[static_cast<size_t> (i)] * scale;
        }

        juce::dsp::FFT fft;
        std::array<float, kSize> window {};
        std::array<float, kSize * 2> work {};
        std::array<Channel, 2> channels;
        juce::Random random { 0x5eed };
        float sampleRate = 48000.0f, delay = 0.0f, mix = 0.3f;
        int position = 0;
        bool primed = false;
    };
}
