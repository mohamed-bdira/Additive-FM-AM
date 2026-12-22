#include "FactoryWavetables.h"
#include <cmath>
#include <functional>
#include "DSP/Core/DspConstants.h"

namespace cortexia::wavetables
{
    namespace
    {
        constexpr int kFrames = 64;
        constexpr double kPi2 = 6.283185307179586;
        using Cycle = std::function<double (double morph, double phase)>;

        double saw (double p)      { return 1.0 - 2.0 * (p - std::floor (p)); }
        double square (double p)   { return p - std::floor (p) < 0.5 ? 1.0 : -1.0; }
        double triangle (double p) { const double x = p + 0.25; return 1.0 - 4.0 * std::abs (x - std::floor (x) - 0.5); }
        double sine (double p)     { return std::sin (kPi2 * p); }

        double basicShapes (double m, double p)
        {
            const double x = m * 3.0;
            const double a[] { sine (p), triangle (p), saw (p), square (p) };
            const int i = std::min (static_cast<int> (x), 2);
            return a[i] + (a[i + 1] - a[i]) * (x - i);
        }

        double pulseWidth (double m, double p) { return p < 0.5 - 0.47 * m ? 1.0 : -1.0; }

        // Saw partials under a resonant hump that climbs from the 1st to the 48th harmonic.
        double harmonicSweep (double m, double p)
        {
            const double centre = std::pow (48.0, m);
            double sum = 0.0;
            for (int k = 1; k <= 96; ++k)
            {
                const double d = std::log2 (k / centre) * 2.2;
                sum += (0.15 / k + std::exp (-d * d) / std::sqrt (static_cast<double> (k))) * std::sin (kPi2 * k * p);
            }
            return sum;
        }

        // Three formants morphing through A, E, I, O, U, voiced for a fundamental near 110 Hz.
        double vowels (double m, double p)
        {
            static constexpr double formants[5][3] {
                { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
            const double x = m * 4.0;
            const int v = std::min (static_cast<int> (x), 3);
            double sum = 0.0;
            for (int k = 1; k <= 64; ++k)
            {
                double amp = 0.02;
                for (int f = 0; f < 3; ++f)
                {
                    const double centre = formants[v][f] + (formants[v + 1][f] - formants[v][f]) * (x - v);
                    const double d = (k * 110.0 - centre) / (70.0 + 40.0 * f);
                    amp += (f == 0 ? 1.0 : 0.6 / f) / (1.0 + d * d);
                }
                sum += amp / std::sqrt (static_cast<double> (k)) * std::sin (kPi2 * k * p + 0.7 * k);
            }
            return sum;
        }

        double fmGrowl (double m, double p)
        {
            const double inner = std::sin (kPi2 * 3.0 * p) * m * 2.0;
            return std::sin (kPi2 * p + (0.3 + 5.0 * m) * std::sin (kPi2 * p + inner));
        }

        double syncSaw (double m, double p) { return saw (p * (1.0 + 7.0 * m)); }

        double bell (double m, double p)
        {
            static constexpr int ratios[] { 1, 3, 7, 11, 17, 23, 31, 43 };
            double sum = 0.0;
            for (int i = 0; i < 8; ++i)
                sum += std::exp (-i * (2.2 - 2.0 * m)) * std::sin (kPi2 * ratios[i] * p);
            return sum;
        }

        double organ (double m, double p)
        {
            static constexpr int drawbars[] { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
            double sum = 0.0;
            for (int i = 0; i < 9; ++i)
                sum += std::clamp (m * 9.0 - i + 1.0, 0.0, 1.0) * std::pow (0.8, i) * std::sin (kPi2 * drawbars[i] * p);
            return sum;
        }

        // Comb-shaped spectrum with scattered but fixed phases: glassy, vocoder-like.
        double digitalComb (double m, double p)
        {
            const double spacing = 2.0 + 10.0 * m;
            double sum = 0.0;
            for (int k = 1; k <= 128; ++k)
            {
                const double comb = 0.5 + 0.5 * std::cos (kPi2 * (k - 1) / spacing);
                sum += comb * comb / std::pow (k, 0.8) * std::sin (kPi2 * (k * p + 0.6180339887 * k * k));
            }
            return sum;
        }

        double foldedSine (double m, double p) { return std::sin ((1.0 + 11.0 * m) * 1.5707963 * sine (p)); }

        struct Entry { const char* name; double (*fn) (double, double); };
        constexpr Entry kEntries[] {
            { "Basic Shapes", basicShapes }, { "Pulse Width", pulseWidth }, { "Harmonic Sweep", harmonicSweep },
            { "Vowels", vowels }, { "FM Growl", fmGrowl }, { "Sync Saw", syncSaw }, { "Folded Sine", foldedSine },
            { "Digital Comb", digitalComb }, { "Bell", bell }, { "Organ", organ } };
    }

    juce::StringArray getFactoryNames()
    {
        juce::StringArray names;
        for (const auto& e : kEntries)
            names.add (e.name);
        return names;
    }

    int indexOf (const juce::String& name) { return getFactoryNames().indexOf (name); }

    std::vector<float> generate (int index)
    {
        const auto& entry = kEntries[static_cast<size_t> (std::clamp (index, 0, static_cast<int> (std::size (kEntries)) - 1))];
        std::vector<float> out (static_cast<size_t> (kFrames * kWavetableSize));

        for (int f = 0; f < kFrames; ++f)
        {
            float* frame = out.data() + static_cast<size_t> (f) * static_cast<size_t> (kWavetableSize);
            float peak = 1.0e-6f;
            for (int i = 0; i < kWavetableSize; ++i)
            {
                frame[i] = static_cast<float> (entry.fn (static_cast<double> (f) / (kFrames - 1),
                                                         (i + 0.5) / kWavetableSize));
                peak = std::max (peak, std::abs (frame[i]));
            }
            for (int i = 0; i < kWavetableSize; ++i)
                frame[i] /= peak;
        }
        return out;
    }
}
