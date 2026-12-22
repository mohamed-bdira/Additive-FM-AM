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

    void CortexiaVoice::prepare (double sr, int voiceIndex)
    {
        random.setSeed (0x5eed + voiceIndex);   // the same performance always bounces to the same audio
        sampleRate = sr;
        // Bit-reversed, so that any number of neighbouring voices spreads evenly over a hop
        static_assert (kHopSubBlocks == 8);
        static constexpr int order[] { 0, 4, 2, 6, 1, 5, 3, 7 };
        spectralSlot = order[voiceIndex % kHopSubBlocks];
        engineB.prepare (sr);
        filter1.prepare (sr);
        noise.seed (0x9e3779b9u * static_cast<std::uint32_t> (voiceIndex + 1));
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
            const float phase = u == 0 ? 0.0f : random.nextFloat();
            banks[static_cast<size_t> (u)].reset (phase);
            copies[static_cast<size_t> (u)] = {};
            copies[static_cast<size_t> (u)].harmonicPhase = phase;
        }

        engineB.reset (random);
        for (auto* pair : { &splitA, &splitB })
            for (auto& s : *pair)
                s.reset();

        filter1.reset();
        resonator.reset();
        sub.reset();
        noise.reset();
        partialMags.fill (0.0f);
        spectral.reset (spectralSlot);
        compensated = ctx.compensated;
        subBlockIndex = drain = 0;
        for (auto& d : delays)
            d.fill (0.0f);

        active = true;
        firstSubBlock = true;
        for (auto& e : envs)
            e.noteOn();
        for (int l = 0; l < kNumMsegs; ++l)
            lfos[static_cast<size_t> (l)].start (lfoMode (l), ctx.freeLfoPhase[static_cast<size_t> (l)]);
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

            // Once the envelope closes, the compensation delay still holds the end of the note.
            if (outRead == kSubBlockSize && ! envs[0].isActive() && ++drain > (compensated ? kHopSubBlocks : 0))
                active = false;
        }
    }

    MsegLfo::Mode CortexiaVoice::lfoMode (int lfo) const noexcept
    {
        return static_cast<MsegLfo::Mode> (pi (params::lfo1_mode + lfo * (params::lfo2_mode - params::lfo1_mode)));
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

        auto& frame = controls[static_cast<size_t> (subBlockIndex % static_cast<int> (controls.size()))];
        for (auto& g : frame.ampGain)
            g = envs[0].next() * velocity;

        const auto set = [this] (ModSource s, float v) { sources[static_cast<size_t> (s)] = v; };
        set (ModSource::Env1, envs[0].getValue());
        set (ModSource::Env2, envs[1].advance (kSubBlockSize));
        set (ModSource::Env3, envs[2].advance (kSubBlockSize));

        for (int l = 0; l < kNumMsegs; ++l)
            sources[static_cast<size_t> (ModSource::Lfo1) + static_cast<size_t> (l)] =
                lfos[static_cast<size_t> (l)].advance (ctx.state->msegTables[static_cast<size_t> (l)], lfoMode (l),
                                                       ctx.lfoRateHz (mod, l), static_cast<float> (kSubBlockSize / sampleRate));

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

        bendSemitones = bend;
        const float pitch = glidePitch + bend;
        f0A = math::midiToHz (pitch + 12.0f * std::round (p (params::engA_octave))
                              + std::round (p (params::engA_semi)) + 0.01f * p (params::engA_fine));
        f0B = math::midiToHz (pitch + 12.0f * std::round (p (params::engB_octave))
                              + std::round (p (params::engB_semi)) + 0.01f * p (params::engB_fine));
    }

    void CortexiaVoice::renderEngineA (const RenderContext& ctx) noexcept
    {
        aLeft.fill (0.0f);
        aRight.fill (0.0f);
        if (p (params::engA_enable) < 0.5f)
            return;

        SpectralWarps::Settings w;
        w.partials = compensated ? p (params::engA_partials) : static_cast<float> (kSimdPartials);
        w.morph = p (params::engA_morph);
        w.oddEven = p (params::engA_odd_even);
        w.prism = p (params::engA_prism);
        w.blur = p (params::engA_blur);
        w.f0 = f0A;

        // The upper partials only matter when a new iFFT frame is due.
        const bool hop = compensated && spectral.isFrameDue (subBlockIndex);
        const int numPartials = std::min (static_cast<int> (std::ceil (w.partials)), kMaxPartials);
        SpectralWarps::computeMagnitudes (*ctx.state, w, partialMags.data(), hop ? std::max (numPartials, kSimdPartials) : kSimdPartials);

        if (hop)
            std::fill (partialMags.begin() + std::max (numPartials, kSimdPartials), partialMags.end(), 0.0f);

        const int unison = std::clamp (activeUnisonA, 1, kMaxSpectralUnison);
        const float detune = p (params::engA_unison_det) * 0.5f;     // semitones to the outermost copy
        const float width = p (params::engA_unison_wid);
        const float gain = kAdditiveGain / std::sqrt (static_cast<float> (unison));
        const float modGain = 2.0f * gain;                           // a full sine or sawtooth peaks at 1
        const double samplePeriod = 1.0 / sampleRate;

        for (int u = 0; u < unison; ++u)
        {
            const float pos = unisonPosition (u, unison);
            auto& copy = copies[static_cast<size_t> (u)];
            copy.f0 = f0A * math::semitonesToRatio (pos * detune);
            panGains (pos * width, copy.gainL, copy.gainR);
            copy.gainL *= gain;
            copy.gainR *= gain;
        }

        if (hop)
            spectral.synthesize (subBlockIndex, copies.data(), unison, partialMags.data(), numPartials, w.prism, sampleRate);

        const auto& shift = SpectralWarps::prismShift();
        for (int u = 0; u < unison; ++u)
        {
            auto& copy = copies[static_cast<size_t> (u)];
            std::array<float, kSimdPartials> freqs;
            for (size_t k = 0; k < kSimdPartials; ++k)
                freqs[k] = copy.f0 * (static_cast<float> (k + 1) + w.prism * shift[k]);

            alignas (32) SubBlock tmp {};
            banks[static_cast<size_t> (u)].prepareSubBlock (freqs.data(), partialMags.data(), sampleRate, kSubBlockSize);
            banks[static_cast<size_t> (u)].processSubBlock (tmp.data(), kSubBlockSize);
            for (size_t i = 0; i < kSubBlockSize; ++i)
            {
                aLeft[i] += tmp[i] * copy.gainL;
                aRight[i] += tmp[i] * copy.gainR;
                bus.engineAAudio[i] += tmp[i] * modGain;
            }

            // The same frequencies the bank just rendered, so both halves of the spectrum agree.
            const double cycles = copy.f0 * samplePeriod * kSubBlockSize;
            copy.harmonicPhase += cycles;
            copy.harmonicPhase -= std::floor (copy.harmonicPhase);
            copy.prismPhase += cycles * static_cast<double> (w.prism);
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

    // Delays the low partials and Engine B to line up with the iFFT output. Engine B already carries
    // the latency of its oversampling filters, which counts towards the total.
    void CortexiaVoice::delayGenerators() noexcept
    {
        const int filterLatency = static_cast<int> (std::lround (engineB.getLatency (pi (params::oversampling))));
        SubBlock* const buffers[] { &aLeft, &aRight, &bLeft, &bRight };
        for (size_t c = 0; c < 4; ++c)
        {
            const int delay = kIfftHopSize - (c >= 2 ? filterLatency : 0);
            auto& line = delays[c];
            for (int i = 0; i < kSubBlockSize; ++i)
            {
                line[static_cast<size_t> ((delayWrite + i) & (kDelaySize - 1))] = (*buffers[c])[static_cast<size_t> (i)];
                (*buffers[c])[static_cast<size_t> (i)] = line[static_cast<size_t> ((delayWrite + i - delay) & (kDelaySize - 1))];
            }
        }
        delayWrite = (delayWrite + kSubBlockSize) & (kDelaySize - 1);
        spectral.read (aLeft.data(), aRight.data(), kSubBlockSize);
        for (size_t i = 0; i < kSubBlockSize; ++i)
            bus.engineBAudio[i] = 0.5f * (bLeft[i] + bRight[i]);
    }

    // Stores this sub-block's settings and returns the ones that belong to the audio leaving the delay.
    const CortexiaVoice::ControlFrame& CortexiaVoice::exchangeControls() noexcept
    {
        const int size = static_cast<int> (controls.size());
        auto& now = controls[static_cast<size_t> (subBlockIndex % size)];
        now.levelA = p (params::engA_level);
        now.levelB = p (params::engB_level);
        now.bToA = p (params::xmod_b_to_a_am);
        now.mixMode = pi (params::mix_mode);
        now.splitFreq = p (params::split_freq);
        now.filterOn = p (params::flt1_enable) >= 0.5f;
        now.filter = { pi (params::flt1_type),
                       p (params::flt1_cutoff) * math::semitonesToRatio ((glidePitch + bendSemitones - 60.0f) * p (params::flt1_keytrack)),
                       p (params::flt1_res), p (params::flt1_drive) };
        now.resonatorOn = p (params::flt2_enable) >= 0.5f;
        now.resonatorQ = p (params::flt2_q);
        now.resonatorMix = p (params::flt2_mix);
        now.bendRatio = math::semitonesToRatio (bendSemitones);
        now.subLevel = p (params::sub_level);
        now.subShape = pi (params::sub_shape);
        now.subHz = math::midiToHz (glidePitch + bendSemitones - 12.0f * std::round (p (params::sub_octave)));
        now.subDirect = p (params::sub_direct) >= 0.5f ? 1.0f : 0.0f;
        now.noiseLevel = p (params::noise_level);
        now.noiseColor = p (params::noise_color);
        now.parallelFilters = pi (params::flt_routing) == 1;
        panGains (p (params::voice_pan), now.panL, now.panR);

        if (firstSubBlock)
        {
            // Before the note began: same settings, closed gate.
            const auto current = now;
            for (auto& c : controls)
            {
                c = current;
                c.ampGain.fill (0.0f);
            }
            now = current;
            lastFrame = current;
            firstSubBlock = false;
        }
        return compensated ? controls[static_cast<size_t> ((subBlockIndex + 1) % size)] : now;
    }

    // B -> A amplitude modulation, engine levels and the crossover. The mix lands in aLeft/aRight.
    void CortexiaVoice::mixEngines (const ControlFrame& c) noexcept
    {
        const bool split = c.mixMode == 1;
        if (split)
            for (auto* pair : { &splitA, &splitB })
                for (auto& s : *pair)
                    s.setFrequency (c.splitFreq, sampleRate);

        for (size_t i = 0; i < kSubBlockSize; ++i)
        {
            const float t = static_cast<float> (i + 1) / kSubBlockSize;
            const float am = math::lerp (lastFrame.bToA, c.bToA, t);
            // engineBAudio peaks at 0.5, so 2x brings the modulator to full scale.
            const float ga = math::lerp (lastFrame.levelA, c.levelA, t) * (1.0f - am + am * (0.5f + bus.engineBAudio[i]));
            const float gb = math::lerp (lastFrame.levelB, c.levelB, t);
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
    }

    // Made here, behind the latency compensation, so they need no delay of their own. The noise goes
    // through the filters; the sub does too, or waits in subDry to be added after them.
    void CortexiaVoice::addSubAndNoise (const ControlFrame& c) noexcept
    {
        subDry.fill (0.0f);
        if (compensated && subBlockIndex < kHopSubBlocks)
            return;                                 // the note is not audible yet

        if (c.subLevel > 0.0f || lastFrame.subLevel > 0.0f)
        {
            alignas (32) SubBlock tmp;
            sub.process (tmp.data(), kSubBlockSize, static_cast<SubOscillator::Shape> (c.subShape), c.subHz, static_cast<float> (sampleRate));
            for (size_t i = 0; i < kSubBlockSize; ++i)
            {
                const float t = static_cast<float> (i + 1) / kSubBlockSize;
                const float x = tmp[i] * kAdditiveGain * math::lerp (lastFrame.subLevel, c.subLevel, t);
                const float direct = math::lerp (lastFrame.subDirect, c.subDirect, t);
                subDry[i] = x * direct;
                aLeft[i] += x - subDry[i];
                aRight[i] += x - subDry[i];
            }
        }
        if (c.noiseLevel > 0.0f || lastFrame.noiseLevel > 0.0f)
            noise.process (aLeft.data(), aRight.data(), kSubBlockSize, c.noiseColor, lastFrame.noiseLevel * kAdditiveGain,
                           c.noiseLevel * kAdditiveGain, static_cast<float> (sampleRate));
    }

    // Serial: mix -> filter 1 -> resonator. Parallel: both hear the mix and the resonator's mix
    // control crossfades between them.
    void CortexiaVoice::applyFilters (const ControlFrame& c, const RenderContext& ctx) noexcept
    {
        alignas (32) SubBlock wetL, wetR;
        const auto runResonator = [&]
        {
            resonator.process (aLeft.data(), aRight.data(), wetL.data(), wetR.data(), kSubBlockSize,
                               ctx.resonatorTuning, c.bendRatio, c.resonatorQ, sampleRate);
        };

        if (c.resonatorOn && c.parallelFilters)
            runResonator();
        if (c.filterOn)
            filter1.process (aLeft.data(), aRight.data(), kSubBlockSize, c.filter);
        if (c.resonatorOn && ! c.parallelFilters)
            runResonator();

        if (c.resonatorOn)
            for (size_t i = 0; i < kSubBlockSize; ++i)
            {
                const float mix = math::lerp (lastFrame.resonatorMix, c.resonatorMix, static_cast<float> (i + 1) / kSubBlockSize);
                aLeft[i] += (wetL[i] - aLeft[i]) * mix;
                aRight[i] += (wetR[i] - aRight[i]) * mix;
            }
    }

    void CortexiaVoice::renderSubBlock (const RenderContext& ctx) noexcept
    {
        updateModulation (ctx);
        updatePitch (ctx);

        bus.clear();
        renderEngineA (ctx);
        renderEngineB (ctx);
        if (compensated)
            delayGenerators();

        const auto& c = exchangeControls();
        mixEngines (c);
        addSubAndNoise (c);
        applyFilters (c, ctx);

        for (size_t i = 0; i < kSubBlockSize; ++i)
        {
            const float t = static_cast<float> (i + 1) / kSubBlockSize;
            const float gain = c.ampGain[i] * kVoiceGain;
            outLeft[i] = (aLeft[i] + subDry[i]) * gain * math::lerp (lastFrame.panL, c.panL, t);
            outRight[i] = (aRight[i] + subDry[i]) * gain * math::lerp (lastFrame.panR, c.panR, t);
        }
        lastFrame = c;
        ++subBlockIndex;
    }
}
