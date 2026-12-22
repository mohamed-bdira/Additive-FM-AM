#include "SynthEngine.h"

namespace cortexia
{
    static constexpr double kSmoothingSeconds = 0.005;

    SynthEngine::SynthEngine (const params::RawValues& r, SynthState& s) : raw (r), state (s)
    {
        ctx.state = &s;
    }

    void SynthEngine::prepare (double sampleRate, int)
    {
        ctx.sampleRate = sampleRate;
        for (int i = 0; i < params::kCount; ++i)
        {
            auto& s = smoothed[static_cast<size_t> (i)];
            s.reset (sampleRate, params::isSmoothed (i) ? kSmoothingSeconds : 0.0);
            s.setCurrentAndTargetValue (raw[i]);
            ctx.params[static_cast<size_t> (i)] = raw[i];
        }
        voices.prepare (sampleRate);
        reset();
    }

    void SynthEngine::reset() noexcept
    {
        voices.reset();
        ctx.channels.fill ({});
    }

    void SynthEngine::updateParameters() noexcept
    {
        ctx.wavetable = state.wavetable.acquire();
        for (int i = 0; i < params::kCount; ++i)
            smoothed[static_cast<size_t> (i)].setTargetValue (raw[i]);
        state.matrix.collectActive (ctx.mods);
        ctx.compensated = needsCompensation();
        ctx.mpe = raw[params::mpe_enable] >= 0.5f;
    }

    void SynthEngine::advanceSmoothing (int numSamples) noexcept
    {
        for (size_t i = 0; i < smoothed.size(); ++i)
            ctx.params[i] = smoothed[i].isSmoothing() ? smoothed[i].skip (numSamples) : smoothed[i].getTargetValue();
    }

    void SynthEngine::renderChunk (float* left, float* right, int numSamples) noexcept
    {
        const float g0 = math::dbToGain (ctx.param (params::master_gain));
        advanceSmoothing (numSamples);
        const float g1 = math::dbToGain (ctx.param (params::master_gain));

        if (ctx.param (params::flt2_enable) >= 0.5f)
            voices.updateResonatorTuning (ctx);
        voices.render (left, right, numSamples, ctx);
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = math::lerp (g0, g1, static_cast<float> (i + 1) / static_cast<float> (numSamples));
            left[i] *= g;
            right[i] *= g;
        }
    }

    void SynthEngine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, double bpm) noexcept
    {
        buffer.clear();
        ctx.bpm = bpm;
        updateParameters();
        if (panicRequested.exchange (false))
            voices.allNotesOff (true);

        float* left = buffer.getWritePointer (0);
        float* right = buffer.getWritePointer (1);
        const int total = buffer.getNumSamples();
        auto event = midi.cbegin();
        int pos = 0;

        while (pos < total)
        {
            for (; event != midi.cend() && (*event).samplePosition <= pos; ++event)
                voices.handleMidi ((*event).data, (*event).numBytes, ctx);

            int n = std::min (kSubBlockSize, total - pos);
            if (event != midi.cend())
                n = std::min (n, (*event).samplePosition - pos);

            renderChunk (left + pos, right + pos, n);
            pos += n;
        }

        // Events stamped at or past the end of the block still count.
        for (; event != midi.cend(); ++event)
            voices.handleMidi ((*event).data, (*event).numBytes, ctx);
    }
}
