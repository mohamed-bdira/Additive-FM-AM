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
        fx.prepare (sampleRate);
        reset();
    }

    void SynthEngine::reset() noexcept
    {
        voices.reset();
        fx.reset();
        masterSources.fill (0.0f);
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
        advanceSmoothing (numSamples);
        for (int l = 0; l < kNumMsegs; ++l)
        {
            auto& phase = ctx.freeLfoPhase[static_cast<size_t> (l)];
            phase += ctx.lfoRateHz (ctx.params, l) * static_cast<float> (numSamples / ctx.sampleRate);
            phase -= std::floor (phase);
        }

        if (ctx.param (params::flt2_enable) >= 0.5f)
            voices.updateResonatorTuning (ctx);
        voices.render (left, right, numSamples, ctx);

        // The master bus is shared, so its modulation follows the most recent note. Macros are
        // global and work without one.
        if (const auto* lead = voices.getLeadVoice(); lead != nullptr && lead->isActive())
            masterSources = lead->getSources();
        for (int m = 0; m < kNumMacros; ++m)
            masterSources[static_cast<size_t> (ModSource::Macro1) + static_cast<size_t> (m)] = ctx.param (params::macro_1 + m);
        masterParams = ctx.params;
        ctx.mods.apply (masterSources, masterParams);
        fx.process (left, right, numSamples, masterParams, ctx.bpm);
        captureVisuals (left, right, numSamples);
    }

    void SynthEngine::captureVisuals (const float* left, const float* right, int numSamples) noexcept
    {
        constexpr int mask = 8191;
        for (int i = 0; i < numSamples; ++i)
            scope[static_cast<size_t> ((scopeWrite + i) & mask)] = 0.5f * (left[i] + right[i]);
        scopeWrite = (scopeWrite + numSamples) & mask;

        samplesToSnapshot -= numSamples;
        if (samplesToSnapshot > 0)
            return;
        samplesToSnapshot = static_cast<int> (ctx.sampleRate / 60.0);

        const auto* lead = voices.getLeadVoice();
        const bool sounding = lead != nullptr && lead->isActive();
        const float f0 = sounding ? std::max (lead->getFrequency(), 1.0f) : 110.0f;
        const float period = std::clamp (static_cast<float> (ctx.sampleRate) / f0, 8.0f, 2000.0f);

        // Start at the steepest rising zero crossing of one period, so the trace stands still.
        const int span = static_cast<int> (2.0f * period) + 2;
        const int search = static_cast<int> (period) + 1;
        int start = (scopeWrite - span - search) & mask;
        float steepest = 0.0f;
        for (int i = 0; i < search; ++i)
        {
            const int at = (scopeWrite - span - search + i) & mask;
            const float a = scope[static_cast<size_t> (at)], b = scope[static_cast<size_t> ((at + 1) & mask)];
            if (a <= 0.0f && b > 0.0f && b - a > steepest)
            {
                steepest = b - a;
                start = at;
            }
        }

        const float step = 2.0f * period / static_cast<float> (snapshot.timeWaveform.size() - 1);
        for (size_t i = 0; i < snapshot.timeWaveform.size(); ++i)
        {
            const float x = static_cast<float> (i) * step;
            const int k = static_cast<int> (x);
            snapshot.timeWaveform[i] = math::lerp (scope[static_cast<size_t> ((start + k) & mask)],
                                                   scope[static_cast<size_t> ((start + k + 1) & mask)], x - static_cast<float> (k));
        }

        const float level = sounding ? lead->getLevel() : 0.0f;
        for (size_t i = 0; i < snapshot.partialMags.size(); ++i)
            snapshot.partialMags[i] = sounding ? lead->getPartialMags()[i] * level : 0.0f;
        snapshot.activeVoices = voices.getNumActiveVoices();
        snapshot.cpuLoadPercent = cpuLoad;
        visuals.push (snapshot);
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
