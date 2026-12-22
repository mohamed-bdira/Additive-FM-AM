#pragma once
#include <bit>
#include <utility>
#include <complex>
#include <vector>
#include "DSP/Filters/ZdfSvfFilter.h"

namespace cortexia
{
    // Four one-pole low-passes in a loop, solved without a unit delay so that the cutoff stays true.
    // Everything entering the loop saturates: it gets thicker when pushed and sings at full resonance.
    class LadderFilter
    {
    public:
        // Just past 4, where the loop starts to oscillate
        static float feedback (float resonance) noexcept { return 4.1f * std::clamp (resonance, 0.0f, 1.0f); }

        // Resonance takes the bass away. Half of it is given back.
        static float compensation (float k) noexcept { return 1.0f + 0.5f * k; }

        void reset() noexcept { state = {}; }

        void process (float* const* io, int n, const FilterSettings& s, double sampleRate) noexcept
        {
            const float w = std::tan (math::kPi * std::clamp (s.cutoff / static_cast<float> (sampleRate), 1.0e-4f, 0.49f));
            const float g1 = w / (1.0f + w), k1 = feedback (s.resonance), d1 = math::dbToGain (s.driveDb);
            if (! primed)
            {
                g = g1; k = k1; drive = d1;
                primed = true;
            }
            const float step = 1.0f / static_cast<float> (n);
            const float dg = (g1 - g) * step, dk = (k1 - k) * step, dd = (d1 - drive) * step;
            for (int i = 0; i < n; ++i)
            {
                g += dg; k += dk; drive += dd;
                const float g2 = g * g, solve = 1.0f / (1.0f + k * g2 * g2);
                for (size_t c = 0; c < 2; ++c)
                {
                    auto& z = state[c];
                    const float x = filterDrive (io[c][i], drive) * compensation (k);
                    const float held = (1.0f - g) * (g2 * g * z[0] + g2 * z[1] + g * z[2] + z[3]);
                    float y = kFilterSaturation * math::fastTanh ((x - k * held) * solve * (1.0f / kFilterSaturation));
                    for (auto& pole : z)
                    {
                        const float v = (y - pole) * g;
                        y = v + pole;
                        pole = y + v;
                    }
                    io[c][i] = y;
                }
            }
            g = g1; k = k1; drive = d1;
        }

        void restart() noexcept { reset(); primed = false; }

    private:
        std::array<std::array<float, 4>, 2> state {};
        float g = 0.1f, k = 0.0f, drive = 1.0f;
        bool primed = false;
    };

    // A short delay fed back into itself, tuned so that its first peak sits on the cutoff. Fed back
    // upside down it is half as long and keeps only the odd harmonics, like a closed pipe.
    class CombFilter
    {
    public:
        static constexpr float kLowest = 20.0f;

        static float feedback (float resonance) noexcept { return 0.3f + 0.685f * std::sqrt (std::clamp (resonance, 0.0f, 1.0f)); }
        static float level (float f) noexcept { return std::sqrt (1.0f - f * f); }    // equal power for noise

        static float delay (float cutoff, bool odd, double sampleRate) noexcept
        {
            const float period = static_cast<float> (sampleRate) / std::max (cutoff, kLowest);
            return std::max (3.0f, odd ? 0.5f * period : period);
        }

        // Each trip loses 10% at 10 kHz through (a, 1 - 2a, a), which delays by exactly one sample,
        // so the tuning can allow for it.
        static float damping (double sampleRate) noexcept
        {
            return static_cast<float> (std::min (0.25, 0.05 / (1.0 - std::cos (2.0 * 3.14159265358979 * 10000.0 / sampleRate))));
        }

        void prepare (double sampleRate)
        {
            const auto size = std::bit_ceil (static_cast<unsigned> (sampleRate / static_cast<double> (kLowest)) + 8u);
            for (auto& l : lines)
                l.assign (size, 0.0f);
            mask = size - 1;
            restart();
        }

        void restart() noexcept
        {
            if (std::exchange (used, false))
                for (auto& l : lines)
                    std::fill (l.begin(), l.end(), 0.0f);
            recent = {};
            primed = false;
        }

        void process (float* const* io, int n, const FilterSettings& s, bool odd, double sampleRate) noexcept
        {
            const float t1 = delay (s.cutoff, odd, sampleRate), f1 = feedback (s.resonance), d1 = math::dbToGain (s.driveDb);
            if (! primed)
            {
                time = t1; f = f1; drive = d1;
                primed = true;
            }
            used = true;
            const float a = damping (sampleRate), sign = odd ? -1.0f : 1.0f;
            const float step = 1.0f / static_cast<float> (n);
            const float dt = (t1 - time) * step, df = (f1 - f) * step, dd = (d1 - drive) * step;
            for (int i = 0; i < n; ++i)
            {
                time += dt; f += df; drive += dd;
                const float back = std::max (2.0f, time - 1.0f);
                const auto whole = static_cast<unsigned> (back);
                const float t = back - static_cast<float> (whole), gain = level (f);
                for (size_t c = 0; c < 2; ++c)
                {
                    auto& line = lines[c];
                    const auto at = [&] (unsigned ago) { return line[(position - ago) & mask]; };
                    const float p = at (whole - 1), q = at (whole), r = at (whole + 1), u = at (whole + 2);
                    const float now = q + 0.5f * t * (r - p + t * (2.0f * p - 5.0f * q + 4.0f * r - u + t * (3.0f * (q - r) + u - p)));
                    auto& h = recent[c];
                    const float returned = a * (now + h[1]) + (1.0f - 2.0f * a) * h[0];
                    h[1] = h[0];
                    h[0] = now;
                    const float y = filterDrive (io[c][i], drive) + kLoopLimit * math::fastTanh (sign * f * returned * (1.0f / kLoopLimit));
                    line[position & mask] = y;
                    io[c][i] = y * gain;
                }
                ++position;
            }
            time = t1; f = f1; drive = d1;
        }

    private:
        static constexpr float kLoopLimit = 6.0f;       // the loop carries more than comes out of it

        std::array<std::vector<float>, 2> lines;
        std::array<std::array<float, 2>, 2> recent {};
        unsigned position = 0, mask = 0;
        float time = 100.0f, f = 0.3f, drive = 1.0f;
        bool primed = false, used = false;
    };

    // Three band-passes at the resonances of the mouth. The cutoff glides through the vowels from
    // dark to bright, the resonance goes from a hint of a vowel to a whistle.
    class FormantFilter
    {
    public:
        static constexpr int kVowels = 5, kFormants = 3;
        static constexpr std::array<const char*, kVowels> kNames { "U", "O", "A", "E", "I" };
        static constexpr float kFirst = 100.0f, kLast = 10000.0f;       // the cutoffs of U and I
        static constexpr std::array<float, kFormants> kGains { 1.5f, -1.05f, 0.75f };     // turned over in between, so neighbours do not cancel

        // 0 is U, 4 is I
        static float vowel (float cutoff) noexcept
        {
            const float x = math::log2 (std::clamp (cutoff, kFirst, kLast) / kFirst) * (1.0f / 6.64385619f);
            return std::clamp (x, 0.0f, 1.0f) * static_cast<float> (kVowels - 1);
        }

        static std::array<float, kFormants> frequencies (float cutoff) noexcept
        {
            static constexpr float table[kVowels][kFormants] { { 300, 870, 2240 }, { 570, 840, 2410 }, { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 } };
            const float v = vowel (cutoff);
            const int below = std::min (static_cast<int> (v), kVowels - 2);
            std::array<float, kFormants> hz;
            for (size_t i = 0; i < kFormants; ++i)
                hz[i] = table[below][i] * math::pow2 (math::log2 (table[below + 1][i] / table[below][i]) * (v - static_cast<float> (below)));
            return hz;
        }

        static float damping (float resonance) noexcept { return 0.5f * math::pow2 (-3.6f * std::clamp (resonance, 0.0f, 1.0f)); }

        // Narrower bands let less through. This makes up for half of it.
        static float level (float k) noexcept { return std::sqrt (0.5f * k); }

        void restart() noexcept { state = {}; primed = false; }

        void process (float* const* io, int n, const FilterSettings& s, double sampleRate) noexcept
        {
            const auto hz = frequencies (s.cutoff);
            const float k1 = damping (s.resonance), d1 = math::dbToGain (s.driveDb), step = 1.0f / static_cast<float> (n);
            std::array<float, kFormants> g1, dg;
            for (size_t j = 0; j < kFormants; ++j)
                g1[j] = std::tan (math::kPi * std::min (0.45f, hz[j] / static_cast<float> (sampleRate)));
            if (! primed)
            {
                g = g1; k = k1; drive = d1;
                primed = true;
            }
            for (size_t j = 0; j < kFormants; ++j)
                dg[j] = (g1[j] - g[j]) * step;
            const float dk = (k1 - k) * step, dd = (d1 - drive) * step;
            for (int i = 0; i < n; ++i)
            {
                k += dk; drive += dd;
                const float in[2] { filterDrive (io[0][i], drive), filterDrive (io[1][i], drive) };
                const float gain = level (k);
                float out[2] {};
                for (size_t j = 0; j < kFormants; ++j)
                {
                    g[j] += dg[j];
                    const SvfStage::Coefficients c { g[j], k };
                    for (size_t ch = 0; ch < 2; ++ch)
                    {
                        state[j][ch].tick (in[ch], c);
                        out[ch] += state[j][ch].band * gain * kGains[j];
                    }
                }
                io[0][i] = out[0];
                io[1][i] = out[1];
            }
            g = g1; k = k1; drive = d1;
        }

    private:
        std::array<std::array<SvfStage, 2>, kFormants> state {};
        std::array<float, kFormants> g {};
        float k = 0.5f, drive = 1.0f;
        bool primed = false;
    };

    // Filter 1 of a voice: whichever kind its settings ask for
    class VoiceFilter
    {
    public:
        // The order is the parameter's, so only ever add at the end.
        enum Type { LP12 = ZdfSvfFilter::LP12, LP24, BP, HP, Notch, Ladder, Comb, CombOdd, Formant, kNumTypes };

        void prepare (double sr)
        {
            sampleRate = sr;
            comb.prepare (sr);
            reset();
        }

        void reset() noexcept
        {
            svf.reset();
            ladder.restart();
            comb.restart();
            formant.restart();
        }

        void process (float* left, float* right, int numSamples, const FilterSettings& s) noexcept
        {
            // A kind that comes back later must not play what it held when it was left.
            if (const int now = std::max (s.type, static_cast<int> (Notch)); std::exchange (kind, now) != now)
                reset();
            float* io[2] { left, right };
            switch (s.type)
            {
                case Ladder:  ladder.process (io, numSamples, s, sampleRate); break;
                case Comb:
                case CombOdd: comb.process (io, numSamples, s, s.type == CombOdd, sampleRate); break;
                case Formant: formant.process (io, numSamples, s, sampleRate); break;
                default:      svf.process (left, right, numSamples, s, sampleRate); break;
            }
        }

        // Gain at one frequency for quiet signals and no drive, for the display. Full resonance is
        // shown a little below the point where it would be infinite.
        static double magnitude (const FilterSettings& settings, double hz, double sampleRate = 48000.0)
        {
            using C = std::complex<double>;
            const double cutoff = std::max (20.0, static_cast<double> (settings.cutoff)), res = std::clamp (static_cast<double> (settings.resonance), 0.0, 1.0);
            const C s (0.0, hz / cutoff);
            switch (settings.type)
            {
                case Ladder:
                {
                    const double k = std::min (3.94, static_cast<double> (LadderFilter::feedback (settings.resonance)));
                    const C pole = 1.0 + s;
                    return std::abs ((1.0 + 0.5 * k) / (pole * pole * pole * pole + k));
                }
                case Comb:
                case CombOdd:
                {
                    const bool odd = settings.type == CombOdd;
                    const double f = static_cast<double> (CombFilter::feedback (settings.resonance)), a = static_cast<double> (CombFilter::damping (sampleRate));
                    const double w = 6.283185307179586 * hz / sampleRate, loss = 1.0 - 2.0 * a * (1.0 - std::cos (w));
                    const double loop = (odd ? -f : f) * loss;
                    return std::sqrt (1.0 - f * f) / std::abs (1.0 - loop * std::polar (1.0, -w * static_cast<double> (CombFilter::delay (settings.cutoff, odd, sampleRate))));
                }
                case Formant:
                {
                    const auto centres = FormantFilter::frequencies (settings.cutoff);
                    const double k = static_cast<double> (FormantFilter::damping (settings.resonance));
                    const double level = static_cast<double> (FormantFilter::level (static_cast<float> (k)));
                    C sum;
                    for (size_t j = 0; j < centres.size(); ++j)
                    {
                        const C p (0.0, hz / static_cast<double> (centres[j]));
                        sum += static_cast<double> (FormantFilter::kGains[j]) * level * p / (p * p + k * p + 1.0);
                    }
                    return std::abs (sum);
                }
                default: break;
            }
            const double k = 2.0 - 2.0 * std::min (0.985, res);
            const C den = s * s + k * s + 1.0;
            switch (settings.type)
            {
                case LP24:  return std::abs (1.0 / (den * (s * s + 1.41421356 * s + 1.0)));
                case BP:    return std::abs (s * std::max (k, 0.25) / den);
                case HP:    return std::abs (s * s / den);
                case Notch: return std::abs ((s * s + 1.0) / den);
                default:    return std::abs (1.0 / den);
            }
        }

    private:
        double sampleRate = 48000.0;
        int kind = Notch;
        ZdfSvfFilter svf;
        LadderFilter ladder;
        CombFilter comb;
        FormantFilter formant;
    };
}
