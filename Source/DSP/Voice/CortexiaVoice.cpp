#include "CortexiaVoice.h"

namespace cortexia
{
    namespace
    {
        constexpr float kVoiceGain = 0.5f;         // headroom for chords
        constexpr float kAdditiveGain = 0.5f;      // matches Engine B's peak level

        // Spreads n voices evenly over -1..1; a single voice sits in the centre.
        float unisonPosition (int v, int n) noexcept
        {
            return n > 1 ? 2.0f * static_cast<float> (v) / static_cast<float> (n - 1) - 1.0f : 0.0f;
        }

        // Equal-power pan, unity gain at the centre.
        void panGains (float pan, float& l, float& r) noexcept
        {
            const float c = (std::clamp (pan, -1.0f, 1.0f) + 1.0f) * 0.125f;   // 0..1/4 cycle
            l = 1.41421356f * math::cosCycles (c);
            r = 1.41421356f * math::sinCycles (c);
        }
    }

    CortexiaVoice::CortexiaVoice() = default;

    void CortexiaVoice::prepare (double sr)
    {
        sampleRate = sr;
        engineB.prepare (sr);
        reset();
    }

    void CortexiaVoice::reset() noexcept
    {
        for (auto& e : envs)
            e.reset();
        active = releasing = stealing = false;
        heldBySustain = keyDown = false;
        outRead = kSubBlockSize;
    }

    void CortexiaVoice::start (int note, float vel, int channel, float glideFrom, const RenderContext& ctx) noexcept
    {
        reset();
        noteNumber = note;
        midiChannel = channel;
        velocity = vel;
        polyPressure = 0.0f;
        glidePitch = glideFrom;
        glidePending = true;
        mod = ctx.params;
        sources.fill (0.0f);

        // The first copy starts at phase zero for a repeatable attack; detuned copies start
        // anywhere, otherwise every unison note would open with the same comb-filter sweep.
        activeUnisonA = pi (params::engA_unison_v);
        for (int u = 0; u < kMaxSpectralUnison; ++u)
        {
            unisonPhase[static_cast<size_t> (u)] = u == 0 ? 0.0f : random.nextFloat();
            banks[static_cast<size_t> (u)].reset (unisonPhase[static_cast<size_t> (u)]);
        }

        engineB.reset (random);
        for (auto* pair : { &splitA, &splitB })
            for (auto& s : *pair)
                s.reset();

        active = true;
        firstSubBlock = true;
        for (auto& e : envs)
            e.noteOn();
    }

    void CortexiaVoice::changeNote (int note, float vel, int channel) noexcept
    {
        midiChannel = channel;
        noteNumber = note;
        velocity = vel;
        glidePending = true;
    }

    void CortexiaVoice::release() noexcept
    {
        releasing = true;
        for (auto& e : envs)
            e.noteOff();
    }

    void CortexiaVoice::fadeOutFast() noexcept
    {
        stealing = releasing = true;
        envs[0].fadeOut (4.0f);
    }

    void CortexiaVoice::render (float* left, float* right, int numSamples, const RenderContext& ctx) noexcept
    {
        while (numSamples > 0 && active)
        {
            if (outRead == kSubBlockSize)
            {
                renderSubBlock (ctx);
                outRead = 0;
            }

            const int n = std::min (numSamples, kSubBlockSize - outRead);
            for (int i = 0; i < n; ++i)
            {
                left[i]  += outLeft[static_cast<size_t> (outRead + i)];
                right[i] += outRight[static_cast<size_t> (outRead + i)];
            }
            outRead += n;
            left += n;
            right += n;
            numSamples -= n;

            if (outRead == kSubBlockSize && ! envs[0].isActive())
                active = false;
        }
    }

    void CortexiaVoice::updateModulation (const RenderContext& ctx) noexcept
    {
        using namespace params;

        // Envelope and LFO settings come from the previous sub-block's modulated values, so their
        // own times and rates can be modulation targets.
        for (int e = 0; e < kNumEnvelopes; ++e)
        {
            const int o = e * (env2_a - env1_a);
            envs[static_cast<size_t> (e)].setSettings ({ p (env1_a + o), p (env1_h + o), p (env1_d + o),
                                                         p (env1_s + o), p (env1_r + o), p (env1_curve + o) }, sampleRate);
        }

        for (auto& g : ampGain)
            g = envs[0].next();

        const auto set = [this] (ModSource s, float v) { sources[static_cast<size_t> (s)] = v; };
        set (ModSource::Env1, envs[0].getValue());
        set (ModSource::Env2, envs[1].advance (kSubBlockSize));
        set (ModSource::Env3, envs[2].advance (kSubBlockSize));

        const auto& ch = ctx.channels[static_cast<size_t> (midiChannel)];
        for (int m = 0; m < kNumMacros; ++m)
            sources[static_cast<size_t> (ModSource::Macro1) + static_cast<size_t> (m)] = ctx.param (macro_1 + m);
        set (ModSource::Velocity, velocity);
        set (ModSource::ModWheel, ctx.mpe ? std::max (ch.modWheel, ctx.channels[1].modWheel) : ch.modWheel);
        set (ModSource::Aftertouch, std::max (ch.pressure, polyPressure));

        mod = ctx.params;
        ctx.mods.apply (sources, mod);
    }

    void CortexiaVoice::updatePitch (const RenderContext& ctx) noexcept
    {
        const float target = static_cast<float> (noteNumber);
        if (glidePending)
        {
            glidePending = false;
            const float subBlocks = p (params::glide_time) * 0.001f * static_cast<float> (sampleRate) / kSubBlockSize;
            glideSubBlocks = static_cast<int> (subBlocks);
            glideStep = glideSubBlocks > 0 ? (target - glidePitch) / static_cast<float> (glideSubBlocks) : 0.0f;
        }
        if (glideSubBlocks > 0)
        {
            glidePitch += glideStep;
            --glideSubBlocks;
        }
        else
            glidePitch = target;

        // MPE: the note's own channel bends +-48 semitones and the master channel adds its bend.
        float bend = ctx.channels[static_cast<size_t> (midiChannel)].bend;
        if (ctx.mpe && midiChannel != 1)
            bend = bend * 48.0f + ctx.channels[1].bend * p (params::bend_range);
        else
            bend *= p (params::bend_range);

        const float pitch = glidePitch + bend;
        f0A = math::midiToHz (pitch + 12.0f * std::round (p (params::engA_octave))
                              + std::round (p (params::engA_semi)) + 0.01f * p (params::engA_fine));
        f0B = math::midiToHz (pitch + 12.0f * std::round (p (params::engB_octave))
                              + std::round (p (params::engB_semi)) + 0.01f * p (params::engB_fine));
    }

    void CortexiaVoice::renderEngineA() noexcept
    {
        aLeft.fill (0.0f);
        aRight.fill (0.0f);
        if (p (params::engA_enable) < 0.5f)
            return;

        const int unison = std::clamp (activeUnisonA, 1, kMaxSpectralUnison);
        const float detune = p (params::engA_unison_det) * 0.5f;     // semitones to the outermost copy
        const float width = p (params::engA_unison_wid);
        const float gain = kAdditiveGain / std::sqrt (static_cast<float> (unison));

        const float modGain = 2.0f * gain;                           // a full sine or sawtooth peaks at 1

        std::array<float, kSimdPartials> freqs;

        for (int u = 0; u < unison; ++u)
        {
            const float pos = unisonPosition (u, unison);
            const float f0 = f0A * math::semitonesToRatio (pos * detune);
            for (int k = 0; k < kSimdPartials; ++k)
                freqs[static_cast<size_t> (k)] = f0 * static_cast<float> (k + 1);

            alignas (32) SubBlock tmp {};
            banks[static_cast<size_t> (u)].prepareSubBlock (freqs.data(), partialMags.data(), sampleRate, kSubBlockSize);
            banks[static_cast<size_t> (u)].processSubBlock (tmp.data(), kSubBlockSize);

            float gl, gr;
            panGains (pos * width, gl, gr);
            gl *= gain;
            gr *= gain;
            for (size_t i = 0; i < kSubBlockSize; ++i)
            {
                aLeft[i] += tmp[i] * gl;
                aRight[i] += tmp[i] * gr;
                bus.engineAAudio[i] += tmp[i] * modGain;
            }
        }
    }

    void CortexiaVoice::renderEngineB (const RenderContext& ctx) noexcept
    {
        if (p (params::engB_enable) < 0.5f || ctx.wavetable == nullptr)
        {
            bLeft.fill (0.0f);
            bRight.fill (0.0f);
            return;
        }

        WavetableFmEngine::Settings s;
        s.f0 = f0B;
        s.position = p (params::engB_wt_pos);
        s.warpMode = pi (params::engB_warp_mode);
        s.warpAmount = p (params::engB_warp_amt);
        s.crossPm = p (params::xmod_a_to_b_pm);
        s.crossAm = p (params::xmod_a_to_b_am);
        s.unison = pi (params::engB_unison_v);
        s.detune = p (params::engB_unison_det) * 0.5f;
        s.width = p (params::engB_unison_wid);
        s.quality = pi (params::oversampling);
        engineB.process (*ctx.wavetable, s, bus, bLeft.data(), bRight.data());
    }

    // B -> A amplitude modulation, engine levels and the crossover. Result lands in aLeft/aRight.
    void CortexiaVoice::mixEngines() noexcept
    {
        const float levelA = p (params::engA_level), levelB = p (params::engB_level);
        const float bToA = p (params::xmod_b_to_a_am);
        if (firstSubBlock)
        {
            lastLevelA = levelA;
            lastLevelB = levelB;
            lastBtoA = bToA;
        }

        const bool split = pi (params::mix_mode) == 1;
        if (split)
            for (auto* pair : { &splitA, &splitB })
                for (auto& s : *pair)
                    s.setFrequency (p (params::split_freq), sampleRate);

        for (size_t i = 0; i < kSubBlockSize; ++i)
        {
            const float t = static_cast<float> (i + 1) / kSubBlockSize;
            const float am = math::lerp (lastBtoA, bToA, t);
            // engineBAudio peaks at 0.5, so 2x brings the modulator to full scale.
            const float ga = math::lerp (lastLevelA, levelA, t) * (1.0f - am + am * (0.5f + bus.engineBAudio[i]));
            const float gb = math::lerp (lastLevelB, levelB, t);
            float al = aLeft[i] * ga, ar = aRight[i] * ga, bl = bLeft[i] * gb, br = bRight[i] * gb;
            if (split)
            {
                al = splitA[0].processLow (al);
                ar = splitA[1].processLow (ar);
                bl = splitB[0].processHigh (bl);
                br = splitB[1].processHigh (br);
            }
            aLeft[i] = al + bl;
            aRight[i] = ar + br;
        }
        lastLevelA = levelA;
        lastLevelB = levelB;
        lastBtoA = bToA;
    }

    void CortexiaVoice::renderSubBlock (const RenderContext& ctx) noexcept
    {
        updateModulation (ctx);
        updatePitch (ctx);
        for (int k = 0; k < kSimdPartials; ++k)
            partialMags[static_cast<size_t> (k)] = ctx.state->partialAmps[static_cast<size_t> (k)].load (std::memory_order_relaxed);

        bus.clear();
        renderEngineA();

        renderEngineB (ctx);
        mixEngines();

        float nextL, nextR;
        panGains (p (params::voice_pan), nextL, nextR);
        if (firstSubBlock)
        {
            panL = nextL;
            panR = nextR;
            firstSubBlock = false;
        }

        for (size_t i = 0; i < kSubBlockSize; ++i)
        {
            const float t = static_cast<float> (i + 1) / kSubBlockSize;
            const float gain = ampGain[i] * velocity * kVoiceGain;
            outLeft[i] = aLeft[i] * gain * math::lerp (panL, nextL, t);
            outRight[i] = aRight[i] * gain * math::lerp (panR, nextR, t);
        }
        panL = nextL;
        panR = nextR;
    }
}
