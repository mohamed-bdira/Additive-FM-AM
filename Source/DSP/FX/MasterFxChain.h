#pragma once
#include <array>
#include "AlgorithmicReverb.h"
#include "DSP/Core/RenderContext.h"
#include "DimensionChorus.h"
#include "DistortionEffect.h"
#include "MasterLimiter.h"
#include "MultibandOtt.h"
#include "SpectralDelay.h"

namespace cortexia
{
    // Distortion -> OTT -> chorus -> spectral delay -> reverb -> master gain -> limiter.
    // Switching an effect fades it over 10 ms; an effect that is fully off costs nothing.
    class MasterFxChain
    {
    public:
        void prepare (double sr)
        {
            sampleRate = static_cast<float> (sr);
            distortion.prepare (sr); ott.prepare (sr); chorus.prepare (sr);
            delay.prepare (sr); reverb.prepare (sr); limiter.prepare (sr);
            reset();
        }

        void reset() noexcept
        {
            distortion.reset(); ott.reset(); chorus.reset(); delay.reset(); reverb.reset(); limiter.reset();
            blend.fill (0.0f);
            dcL = dcR = 0.0f;
            primed = false;
        }

        // At most kSubBlockSize samples per call.
        void process (float* left, float* right, int n, const ParamValues& v, double bpm) noexcept
        {
            using namespace params;
            const auto p = [&v] (int i) { return v[static_cast<size_t> (i)]; };

            // FM and ring modulation leave DC behind; remove it before anything non-linear.
            const float dcCoef = math::kTwoPi * 5.0f / sampleRate;
            for (int i = 0; i < n; ++i)
            {
                dcL += (left[i] - dcL) * dcCoef;
                dcR += (right[i] - dcR) * dcCoef;
                left[i] -= dcL;
                right[i] -= dcR;
            }

            run (0, p (dist_enable) >= 0.5f, distortion, left, right, n,
                 DistortionEffect::Settings { static_cast<int> (p (dist_mode) + 0.5f), p (dist_drive), p (dist_mix) });
            run (1, p (ott_enable) >= 0.5f, ott, left, right, n,
                 MultibandOtt::Settings { p (ott_depth), p (ott_time), p (ott_gain) });
            run (2, p (chorus_enable) >= 0.5f, chorus, left, right, n,
                 DimensionChorus::Settings { p (chorus_rate), p (chorus_depth), p (chorus_mix) });

            const float beats = kSyncBeats[static_cast<size_t> (p (delay_sync) + 0.5f)];
            const float delayMs = beats > 0.0f ? beats * 60000.0f / static_cast<float> (bpm) : p (delay_time);
            run (3, p (delay_enable) >= 0.5f, delay, left, right, n,
                 SpectralDelay::Settings { delayMs, p (delay_feedback), p (delay_blur), p (delay_mix) });
            run (4, p (reverb_enable) >= 0.5f, reverb, left, right, n,
                 AlgorithmicReverb::Settings { p (reverb_size), p (reverb_decay), p (reverb_damp), p (reverb_mix) });

            const float target = math::dbToGain (p (master_gain));
            if (! primed)
                gain = target;
            const float step = (target - gain) / static_cast<float> (n);
            for (int i = 0; i < n; ++i)
            {
                gain += step;
                left[i] *= gain;
                right[i] *= gain;
            }
            gain = target;

            run (5, p (limiter_enable) >= 0.5f, limiter, left, right, n,
                 MasterLimiter::Settings { p (limiter_ceiling), p (limiter_release) });
            primed = true;
        }

        float getLimiterGain() const noexcept { return limiter.getGain(); }

    private:
        template <typename Effect, typename Settings>
        void run (size_t slot, bool enabled, Effect& effect, float* left, float* right, int n, const Settings& s) noexcept
        {
            float& b = blend[slot];
            if (! primed)
                b = enabled ? 1.0f : 0.0f;          // no fade-in on the first block after a reset
            const float target = enabled ? 1.0f : 0.0f;
            if (b <= 0.0f && ! enabled)
                return;
            if (b >= 1.0f && enabled)
            {
                effect.process (left, right, n, s);
                return;
            }

            if (b <= 0.0f)
                effect.reset();
            std::array<float, kSubBlockSize> dryL, dryR;
            std::copy_n (left, n, dryL.begin());
            std::copy_n (right, n, dryR.begin());
            effect.process (left, right, n, s);

            const float step = (target > b ? 1.0f : -1.0f) / (0.01f * sampleRate);
            for (int i = 0; i < n; ++i)
            {
                b = std::clamp (b + step, 0.0f, 1.0f);
                const auto k = static_cast<size_t> (i);
                left[i] = math::lerp (dryL[k], left[i], b);
                right[i] = math::lerp (dryR[k], right[i], b);
            }
        }

        float sampleRate = 48000.0f, gain = 1.0f, dcL = 0.0f, dcR = 0.0f;
        std::array<float, 6> blend {};
        bool primed = false;
        DistortionEffect distortion;
        MultibandOtt ott;
        DimensionChorus chorus;
        SpectralDelay delay;
        AlgorithmicReverb reverb;
        MasterLimiter limiter;
    };
}
