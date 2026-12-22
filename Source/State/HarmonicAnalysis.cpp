#include "HarmonicAnalysis.h"
#include <juce_dsp/juce_dsp.h>
#include <vector>

namespace cortexia
{
    namespace
    {
        constexpr float kLowestPitch = 35.0f, kHighestPitch = 2500.0f, kUnpitchedFundamental = 55.0f;

        // YIN: the shortest lag whose normalised difference dips below a threshold. Returns 0 when
        // nothing repeats clearly enough.
        double findPeriod (const float* x, int available, double sampleRate)
        {
            const int maxLag = std::min (static_cast<int> (sampleRate / kLowestPitch), available / 2);
            const int minLag = std::max (2, static_cast<int> (sampleRate / kHighestPitch));
            const int window = std::min (available - maxLag, maxLag * 2);
            if (maxLag <= minLag + 2)
                return 0.0;

            std::vector<double> d (static_cast<size_t> (maxLag) + 1, 1.0);
            double sum = 0.0;
            for (int lag = 1; lag <= maxLag; ++lag)
            {
                double diff = 0.0;
                for (int i = 0; i < window; ++i)
                {
                    const double e = static_cast<double> (x[i] - x[i + lag]);
                    diff += e * e;
                }
                sum += diff;
                d[static_cast<size_t> (lag)] = sum > 0.0 ? diff * lag / sum : 1.0;
            }

            const auto at = [&d] (int lag) { return d[static_cast<size_t> (lag)]; };
            int best = 0;
            for (int lag = minLag; lag < maxLag; ++lag)
                if (at (lag) < 0.15)
                {
                    while (lag + 1 < maxLag && at (lag + 1) < at (lag))
                        ++lag;
                    best = lag;
                    break;
                }
            if (best == 0)
            {
                best = static_cast<int> (std::min_element (d.begin() + minLag, d.end() - 1) - d.begin());
                if (at (best) > 0.3)
                    return 0.0;
            }
            const double a = at (best - 1), b = at (best), c = at (best + 1), curve = a - 2.0 * b + c;
            return best + (std::abs (curve) > 1.0e-12 ? std::clamp (0.5 * (a - c) / curve, -0.5, 0.5) : 0.0);
        }
    }

    HarmonicSpectrum analyseHarmonics (const float* x, int numSamples, double sampleRate)
    {
        HarmonicSpectrum result;
        const int hop = static_cast<int> (sampleRate * 0.02);
        if (sampleRate < 8000.0 || numSamples < hop * 5 / 2)
            return result;

        // The loudest moment, then a little further on to leave the attack behind
        int loudest = 0;
        double peak = 0.0;
        for (int start = 0; start + hop <= numSamples; start += hop)
        {
            double energy = 0.0;
            for (int i = 0; i < hop; ++i)
                energy += static_cast<double> (x[start + i]) * static_cast<double> (x[start + i]);
            if (energy > peak * 1.05)
            {
                peak = energy;
                loudest = start;
            }
        }
        if (peak / hop < 1.0e-9)
            return result;
        const int wanted = static_cast<int> (sampleRate * 0.35);
        const int begin = std::clamp (loudest + 2 * hop, 0, std::max (0, numSamples - wanted));
        const int length = std::min (wanted, numSamples - begin);
        x += begin;

        const double period = findPeriod (x, length, sampleRate);
        result.pitched = period > 0.0;
        double f0 = result.pitched ? sampleRate / period : static_cast<double> (kUnpitchedFundamental);

        // Eight periods keep neighbouring harmonics apart under a Blackman-Harris window.
        constexpr int order = 16, fftSize = 1 << order;
        const int window = std::min ({ length, fftSize / 2, std::max (2048, static_cast<int> (8.5 * sampleRate / f0)) });
        const int frames = window < length ? 4 : 1;
        std::vector<float> power (static_cast<size_t> (fftSize / 2), 0.0f), data (static_cast<size_t> (fftSize) * 2);
        juce::dsp::FFT fft (order);
        for (int f = 0; f < frames; ++f)
        {
            std::fill (data.begin(), data.end(), 0.0f);
            const int offset = frames > 1 ? (length - window) * f / (frames - 1) : 0;
            for (int i = 0; i < window; ++i)
            {
                const double a = juce::MathConstants<double>::twoPi * i / window;
                const double w = 0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2.0 * a) - 0.01168 * std::cos (3.0 * a);
                data[static_cast<size_t> (i)] = x[offset + i] * static_cast<float> (w);
            }
            fft.performFrequencyOnlyForwardTransform (data.data(), true);
            for (size_t b = 0; b < power.size(); ++b)
                power[b] += data[b] * data[b];
        }

        const double binsPerHz = fftSize / sampleRate;
        const auto strongest = [&] (double hz, double reach, double& where)
        {
            const int from = std::max (1, static_cast<int> ((hz - reach) * binsPerHz)), to = std::min (fftSize / 2 - 1, static_cast<int> ((hz + reach) * binsPerHz) + 1);
            int best = from;
            for (int b = from; b <= to; ++b)
                if (power[static_cast<size_t> (b)] > power[static_cast<size_t> (best)])
                    best = b;
            where = best / binsPerHz;
            return from <= to ? std::sqrt (power[static_cast<size_t> (best)]) : 0.0f;
        };

        // Strong upper harmonics pin the fundamental down far better than the lag does.
        if (result.pitched)
            for (int pass = 0; pass < 2; ++pass)
            {
                double weighted = 0.0, weights = 0.0;
                for (int k = 1; k <= (pass == 0 ? 4 : 16) && f0 * k < sampleRate * 0.45; ++k)
                {
                    double where = 0.0;
                    const double w = static_cast<double> (strongest (f0 * k, 0.2 * f0, where)) * k;
                    weighted += w * where / k;
                    weights += w;
                }
                if (weights > 0.0)
                    f0 = weighted / weights;
            }
        result.fundamental = static_cast<float> (f0);

        float top = 0.0f;
        for (int k = 1; k <= kMaxPartials && f0 * k < sampleRate * 0.48; ++k)
        {
            double where = 0.0;
            const double reach = result.pitched ? std::clamp (0.004 * k * f0, 2.0 / binsPerHz, 0.35 * f0) : 0.5 * f0;
            const float a = strongest (f0 * k, reach, where);
            result.amps[static_cast<size_t> (k - 1)] = a;
            top = std::max (top, a);
        }
        if (top <= 0.0f)
            return result;
        for (int k = 0; k < kMaxPartials; ++k)
        {
            auto& a = result.amps[static_cast<size_t> (k)];
            a /= top;
            if (a > 2.5e-4f)
                result.count = k + 1;
            else
                a = 0.0f;
        }
        return result;
    }
}
