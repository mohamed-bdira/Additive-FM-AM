#pragma once
#include <array>
#include "AlgorithmicReverb.h"
#include "DSP/Core/RenderContext.h"
#include "DimensionChorus.h"
#include "DistortionEffect.h"
#include "FxOrder.h"
#include "MasterLimiter.h"
#include "MultibandOtt.h"
#include "ParametricEq.h"
#include "SpectralDelay.h"

namespace cortexia
{
    // Distortion, OTT, chorus, spectral delay, reverb and EQ in any order -> master gain -> limiter.
    // Switching an effect fades it over 10 ms; an effect that is fully off costs nothing.
    class MasterFxChain
    {
    public:
        void prepare (double sr)
        {
            sampleRate = static_cast<float> (sr);
            distortion.prepare (sr); ott.prepare (sr); chorus.prepare (sr);
            delay.prepare (sr); reverb.prepare (sr); eq.prepare (sr); limiter.prepare (sr);
            reset();
        }

        void reset() noexcept
        {
            distortion.reset(); ott.reset(); chorus.reset(); delay.reset(); reverb.reset(); eq.reset(); limiter.reset();
            blend.fill (0.0f);
            dcL = dcR = 0.0f;
            primed = false;
        }

        // At most kSubBlockSize samples per call.
        void process (float* left, float* right, int n, const ParamValues& v, double bpm, FxOrder wanted) noexcept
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

            // A swap would make each effect hear a sudden jump. So the signal between all of them dips to
            // silence for a moment, the order changes there, and it comes back.
            if (! primed)
            {
                order = wanted;
                junction = 1.0f;
            }
            else if (junction <= 0.0f)
                order = wanted;
            const float from = junction, change = static_cast<float> (n) / (0.005f * sampleRate);
            junction = std::clamp (junction + (order == wanted ? change : -change), 0.0f, 1.0f);
            const auto dip = [&]
            {
                if (from >= 1.0f && junction >= 1.0f)
                    return;
                for (int i = 0; i < n; ++i)
                {
                    const float g = math::lerp (from, junction, static_cast<float> (i + 1) / static_cast<float> (n));
                    left[i] *= g;
                    right[i] *= g;
                }
            };

            dip();
            for (int i = 0; i < kNumFx; ++i)
            {
                switch (order[i])
                {
                    case Fx::Distortion:
                        run (Fx::Distortion, p (dist_enable) >= 0.5f, distortion, left, right, n,
                             DistortionEffect::Settings { static_cast<int> (p (dist_mode) + 0.5f), p (dist_drive), p (dist_mix) });
                        break;
                    case Fx::Ott:
                        run (Fx::Ott, p (ott_enable) >= 0.5f, ott, left, right, n,
                             MultibandOtt::Settings { p (ott_depth), p (ott_time), p (ott_gain) });
                        break;
                    case Fx::Chorus:
                        run (Fx::Chorus, p (chorus_enable) >= 0.5f, chorus, left, right, n,
                             DimensionChorus::Settings { p (chorus_rate), p (chorus_depth), p (chorus_mix) });
                        break;
                    case Fx::Delay:
                    {
                        const float beats = kSyncBeats[static_cast<size_t> (p (delay_sync) + 0.5f)];
                        const float delayMs = beats > 0.0f ? beats * 60000.0f / static_cast<float> (bpm) : p (delay_time);
                        run (Fx::Delay, p (delay_enable) >= 0.5f, delay, left, right, n,
                             SpectralDelay::Settings { delayMs, p (delay_feedback), p (delay_blur), p (delay_mix) });
                        break;
                    }
                    case Fx::Reverb:
                        run (Fx::Reverb, p (reverb_enable) >= 0.5f, reverb, left, right, n,
                             AlgorithmicReverb::Settings { p (reverb_size), p (reverb_decay), p (reverb_damp), p (reverb_mix) });
                        break;
                    case Fx::Eq:
                        run (Fx::Eq, p (eq_enable) >= 0.5f, eq, left, right, n,
                             ParametricEq::Settings { { { p (eq_low_freq), p (eq_low_gain), ParametricEq::kShelfQ },
                                                        { p (eq_mid1_freq), p (eq_mid1_gain), p (eq_mid1_q) },
                                                        { p (eq_mid2_freq), p (eq_mid2_gain), p (eq_mid2_q) },
                                                        { p (eq_high_freq), p (eq_high_gain), ParametricEq::kShelfQ } } });
                        break;
                    case Fx::Count: break;
                }
                dip();
            }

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

            run (Fx::Count, p (limiter_enable) >= 0.5f, limiter, left, right, n,
                 MasterLimiter::Settings { p (limiter_ceiling), p (limiter_release) });
            primed = true;
        }

        float getLimiterGain() const noexcept { return limiter.getGain(); }

    private:
        template <typename Effect, typename Settings>
        void run (Fx slot, bool enabled, Effect& effect, float* left, float* right, int n, const Settings& s) noexcept
        {
            float& b = blend[static_cast<size_t> (slot)];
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
        std::array<float, kNumFx + 1> blend {};     // the last one is the limiter
        FxOrder order;
        float junction = 1.0f;
        bool primed = false;
        DistortionEffect distortion;
        MultibandOtt ott;
        DimensionChorus chorus;
        SpectralDelay delay;
        AlgorithmicReverb reverb;
        ParametricEq eq;
        MasterLimiter limiter;
    };
}
