#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <memory>
#include "DSP/Core/DspConstants.h"
#include "DSP/Core/MathApprox.h"
#include "DSP/Core/VoiceModBus.h"
#include "MipmapWavetable.h"

namespace cortexia
{
    // Oversampled wavetable oscillator with audio-rate PM / FM / AM / RM / hard sync from Engine A.
    class WavetableFmEngine
    {
    public:
        enum WarpMode { None = 0, PM, FM, AM, RM, Sync };

        struct Settings
        {
            float f0 = 440.0f;
            float position = 0.0f;
            int warpMode = None;
            float warpAmount = 0.0f;
            float crossPm = 0.0f;
            float crossAm = 0.0f;
            int unison = 1;
            float detune = 0.0f;       // semitones to the outermost voice
            float width = 0.0f;
            int quality = 0;           // log2 of the oversampling factor
        };

        void prepare (double hostRate)
        {
            sampleRate = hostRate;
            for (size_t i = 0; i < oversamplers.size(); ++i)
            {
                oversamplers[i] = std::make_unique<juce::dsp::Oversampling<float>> (
                    2, i + 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false, false);
                oversamplers[i]->initProcessing (static_cast<size_t> (kSubBlockSize));
            }
        }

        void reset (juce::Random& random) noexcept
        {
            for (size_t u = 0; u < phases.size(); ++u)
                phases[u] = u == 0 ? 0.0f : random.nextFloat();
            for (auto& o : oversamplers)
                o->reset();
            lastModulator = 0.0f;
            primed = false;
            activeQuality = -1;
        }

        // Total delay through the up- and downsampling filters, in host samples.
        float getLatency (int quality) const noexcept
        {
            return quality > 0 ? oversamplers[static_cast<size_t> (quality - 1)]->getLatencyInSamples() : 0.0f;
        }

        // Overwrites left/right with one sub-block and writes the mono sum to bus.engineBAudio.
        void process (const MipmapWavetable& table, const Settings& s, VoiceModBus& bus, float* left, float* right) noexcept
        {
            const int quality = std::clamp (s.quality, 0, 2);
            if (quality != activeQuality)
            {
                if (quality > 0)
                    oversamplers[static_cast<size_t> (quality - 1)]->reset();
                activeQuality = quality;
            }
            if (! primed)
            {
                last = s;
                primed = true;
            }

            if (quality == 0)
            {
                generate (table, s, bus.engineAAudio.data(), left, right, kSubBlockSize, static_cast<float> (sampleRate));
            }
            else
            {
                auto& os = *oversamplers[static_cast<size_t> (quality - 1)];
                const float* in[2] { bus.engineAAudio.data(), silence.data() };
                auto up = os.processSamplesUp (juce::dsp::AudioBlock<const float> (in, 2, static_cast<size_t> (kSubBlockSize)));
                const int n = static_cast<int> (up.getNumSamples());

                std::copy_n (up.getChannelPointer (0), n, modulator.data());
                generate (table, s, modulator.data(), up.getChannelPointer (0), up.getChannelPointer (1), n,
                          static_cast<float> (sampleRate) * static_cast<float> (1 << quality));

                float* out[2] { left, right };
                juce::dsp::AudioBlock<float> down (out, 2, static_cast<size_t> (kSubBlockSize));
                os.processSamplesDown (down);
            }

            for (size_t i = 0; i < kSubBlockSize; ++i)
                bus.engineBAudio[i] = 0.5f * (left[i] + right[i]);
            last = s;
        }

    private:
        static constexpr int kMaxOversampled = kSubBlockSize * 4;
        using Buffer = std::array<float, static_cast<size_t> (kMaxOversampled)>;

        void generate (const MipmapWavetable& table, const Settings& s, const float* mod,
                       float* left, float* right, int n, float rate) noexcept
        {
            const float step = 1.0f / static_cast<float> (n);
            const bool isPm = s.warpMode == PM, isFm = s.warpMode == FM, isAm = s.warpMode == AM,
                       isRm = s.warpMode == RM, isSync = s.warpMode == Sync;

            // Everything the unison voices share: phase offset, increment scale and gain per sample.
            for (int i = 0; i < n; ++i)
            {
                const auto k = static_cast<size_t> (i);
                const float t = static_cast<float> (i + 1) * step;
                const float m = mod[i];
                const float amt = math::lerp (last.warpAmount, s.warpAmount, t);
                const float xAm = math::lerp (last.crossAm, s.crossAm, t);
                const float shaped = 0.5f + 0.5f * m;

                offset[k] = m * 2.0f * ((isPm ? amt : 0.0f) + math::lerp (last.crossPm, s.crossPm, t));
                scale[k] = isFm ? 1.0f + m * amt * 4.0f : isSync ? 1.0f + 3.0f * amt : 1.0f;
                gain[k] = (isAm ? 1.0f - amt + amt * shaped : isRm ? 1.0f - amt + amt * m : 1.0f)
                        * (1.0f - xAm + xAm * shaped);
            }

            // Increments elapsed before each sample. Shared too, except in Sync, where phases restart.
            float elapsed = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                advance[static_cast<size_t> (i)] = elapsed;
                elapsed += scale[static_cast<size_t> (i)];
            }

            const int frames = table.getNumFrames();
            const float lastFrame = static_cast<float> (frames - 1);
            const float topFrame = static_cast<float> (std::max (0, frames - 2));
            const int frameStride = frames > 1 ? MipmapWavetable::kStride : 0;
            for (int i = 0; i < n; ++i)
            {
                const auto k = static_cast<size_t> (i);
                const float x = math::lerp (last.position, s.position, static_cast<float> (i + 1) * step) * lastFrame;
                const float whole = std::min (std::floor (x), topFrame);
                frameOffset[k] = static_cast<int> (whole) * MipmapWavetable::kStride;
                frameMix[k] = x - whole;
            }

            std::fill_n (left, n, 0.0f);
            std::fill_n (right, n, 0.0f);
            const int unison = std::clamp (s.unison, 1, kMaxWavetableUnison);
            const float level = 0.5f / std::sqrt (static_cast<float> (unison));

            for (int u = 0; u < unison; ++u)
            {
                const float pos = unison > 1 ? 2.0f * static_cast<float> (u) / static_cast<float> (unison - 1) - 1.0f : 0.0f;
                const float f0 = s.f0 * math::semitonesToRatio (pos * s.detune);
                const float inc = f0 / rate;
                const float* data = table.getMip (MipmapWavetable::selectMip (f0 * (isSync ? 1.0f + 3.0f * s.warpAmount : 1.0f), rate));

                float phase = phases[static_cast<size_t> (u)];
                float previous = lastModulator;
                if (! isSync)
                {
                    for (int i = 0; i < n; ++i)
                    {
                        const auto k = static_cast<size_t> (i);
                        const float r = phase + inc * advance[k] + offset[k];
                        const float wrapped = r - std::floor (r);
                        readPhase[k] = wrapped < 1.0f ? wrapped : 0.0f;
                    }
                    phase += inc * elapsed;
                    phase -= std::floor (phase);
                }
                else for (int i = 0; i < n; ++i)
                {
                    const auto k = static_cast<size_t> (i);
                    if (previous <= 0.0f && mod[i] > 0.0f)
                        phase = inc * scale[k] * mod[i] / (mod[i] - previous);   // reset between samples
                    previous = mod[i];

                    float r = phase + offset[k];
                    r -= std::floor (r);
                    readPhase[k] = r < 1.0f ? r : 0.0f;
                    phase += inc * scale[k];
                    phase -= std::floor (phase);
                }
                phases[static_cast<size_t> (u)] = phase;

                const float angle = (pos * s.width + 1.0f) * 0.125f;
                const float gl = 1.41421356f * math::cosCycles (angle) * level;
                const float gr = 1.41421356f * math::sinCycles (angle) * level;
                MipmapWavetable::addBlended (data, frameOffset.data(), frameStride, readPhase.data(), frameMix.data(), gain.data(), gl, gr, left, right, n);
            }
            lastModulator = mod[n - 1];
        }

        double sampleRate = 48000.0;
        std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 2> oversamplers;
        std::array<float, kMaxWavetableUnison> phases {};
        alignas (32) Buffer modulator {}, offset {}, scale {}, advance {}, gain {}, frameMix {}, readPhase {};
        alignas (32) std::array<int, static_cast<size_t> (kMaxOversampled)> frameOffset {};
        std::array<float, kSubBlockSize> silence {};
        Settings last;
        float lastModulator = 0.0f;
        int activeQuality = -1;
        bool primed = false;
    };
}
