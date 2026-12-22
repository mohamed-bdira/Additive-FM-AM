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
        arp.reset();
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

    void SynthEngine::playNote (int channel, int note, int velocity) noexcept
    {
        const std::uint8_t bytes[] { static_cast<std::uint8_t> ((velocity > 0 ? 0x90 : 0x80) | (channel - 1)), static_cast<std::uint8_t> (note), static_cast<std::uint8_t> (velocity) };
        voices.handleMidi (bytes, 3, ctx);
    }

    void SynthEngine::handleMidi (const std::uint8_t* d, int size) noexcept
    {
        if (size >= 3)
        {
            const int type = d[0] & 0xf0, channel = (d[0] & 0x0f) + 1, d1 = d[1] & 0x7f, d2 = d[2] & 0x7f;
            const bool pedal = type == 0xb0 && d1 == 64;
            if (type == 0x90 && d2 > 0)                 arp.keyDown (channel, d1, d2);
            else if (type == 0x90 || type == 0x80)      arp.keyUp (channel, d1);
            else if (pedal)                             arp.setPedal (d2 >= 64);
            else if (type == 0xb0 && (d1 == 120 || d1 == 123)) arp.clearKeys();
            // Keys feed the pattern instead of the voices, and the pedal keeps it going.
            if (arp.isOn() && (type == 0x90 || type == 0x80 || pedal))
                return;
        }
        voices.handleMidi (d, size, ctx);
    }

    void SynthEngine::updateArpeggiator (std::optional<double> ppq) noexcept
    {
        Arpeggiator::Settings s;
        s.on = raw[params::arp_enable] >= 0.5f;
        s.hold = raw[params::arp_hold] >= 0.5f;
        s.mode = static_cast<int> (raw[params::arp_mode] + 0.5f);
        s.octaves = static_cast<int> (raw[params::arp_octaves] + 0.5f);
        s.steps = static_cast<int> (raw[params::arp_steps] + 0.5f);
        s.beatsPerStep = static_cast<double> (params::kArpBeats[static_cast<size_t> (raw[params::arp_rate] + 0.5f)]);
        s.gate = raw[params::arp_gate];
        s.swing = raw[params::arp_swing];
        for (size_t i = 0; i < kArpSteps; ++i)
        {
            s.level[i] = state.arpLevels[i].load (std::memory_order_relaxed);
            s.transpose[i] = state.arpTransposes[i].load (std::memory_order_relaxed);
        }

        // Switching over mid-chord: whoever was playing lets go.
        if (s.on != arp.isOn())
        {
            if (s.on)
            {
                for (int c = 1; c <= 16; ++c)
                    ctx.channels[static_cast<size_t> (c)].sustain = false;
                voices.allNotesOff (false);
            }
            else
                arp.releaseAll ([this] (int channel, int note, int velocity) { playNote (channel, note, velocity); });
        }
        arp.beginBlock (s, 60.0 / ctx.bpm * ctx.sampleRate, ppq);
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
        {
            std::array<bool, 128> keys {};
            if (arp.isOn())
                arp.forEachKey ([&keys] (int note) { keys[static_cast<size_t> (note)] = true; });
            voices.updateResonatorTuning (ctx, keys);
        }
        voices.render (left, right, numSamples, ctx);

        // The master bus is shared, so its modulation follows the most recent note. Macros are
        // global and work without one.
        if (const auto* lead = voices.getLeadVoice(); lead != nullptr && lead->isActive())
            masterSources = lead->getSources();
        for (int m = 0; m < kNumMacros; ++m)
            masterSources[static_cast<size_t> (ModSource::Macro1) + static_cast<size_t> (m)] = ctx.param (params::macro_1 + m);
        masterParams = ctx.params;
        ctx.mods.apply (masterSources, masterParams);
        fx.process (left, right, numSamples, masterParams, ctx.bpm, state.fxOrder.load (std::memory_order_relaxed));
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

    void SynthEngine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, double bpm, std::optional<double> ppq) noexcept
    {
        buffer.clear();
        ctx.bpm = bpm;
        updateParameters();
        if (panicRequested.exchange (false))
        {
            arp.reset();
            voices.allNotesOff (true);
        }
        updateArpeggiator (ppq);
        const auto play = [this] (int channel, int note, int velocity) { playNote (channel, note, velocity); };

        float* left = buffer.getWritePointer (0);
        float* right = buffer.getWritePointer (1);
        const int total = buffer.getNumSamples();
        auto event = midi.cbegin();
        int pos = 0;

        while (pos < total)
        {
            for (; event != midi.cend() && (*event).samplePosition <= pos; ++event)
                handleMidi ((*event).data, (*event).numBytes);
            arp.tick (play);

            int n = arp.samplesToNext (std::min (kSubBlockSize, total - pos));
            if (event != midi.cend())
                n = std::min (n, (*event).samplePosition - pos);

            renderChunk (left + pos, right + pos, n);
            arp.advance (n);
            pos += n;
        }

        // Events stamped at or past the end of the block still count.
        for (; event != midi.cend(); ++event)
            handleMidi ((*event).data, (*event).numBytes);
        arpStep.store (arp.getCurrentStep(), std::memory_order_relaxed);
    }
}
