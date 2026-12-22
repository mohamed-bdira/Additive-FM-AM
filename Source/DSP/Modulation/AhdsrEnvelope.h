#pragma once
#include <algorithm>
#include <cmath>

namespace cortexia
{
    // Attack / hold / decay / sustain / release with a shared curvature control. Each segment is a
    // one-pole glide towards a point beyond its end value: curve 0 is near-linear, 1 strongly
    // exponential, and the segment always lands exactly on its end value at the requested time.
    class AhdsrEnvelope
    {
    public:
        struct Settings { float attackMs, holdMs, decayMs, sustain, releaseMs, curve; };
        enum class Stage { Idle, Attack, Hold, Decay, Sustain, Release };

        void reset() noexcept { stage = Stage::Idle; value = 0.0f; }

        void setSettings (const Settings& s, double sampleRate) noexcept
        {
            settings = s;
            samplesPerMs = static_cast<float> (sampleRate * 0.001);
            shape = 0.01f + 6.0f * s.curve;
            sustainGlide = 1.0f - std::exp (-1.0f / (5.0f * samplesPerMs));
            updateRate();
        }

        // Starts from the current level, so retriggering never clicks.
        void noteOn() noexcept { beginSegment (Stage::Attack, 1.0f); }

        void noteOff() noexcept
        {
            if (stage != Stage::Idle && stage != Stage::Release)
                beginSegment (Stage::Release, 0.0f);
        }

        // Short fixed fade used when a voice is stolen.
        void fadeOut (float ms) noexcept
        {
            settings.releaseMs = ms;
            stage = Stage::Hold;
            beginSegment (Stage::Release, 0.0f);
            forcedRelease = true;
        }

        bool isActive() const noexcept { return stage != Stage::Idle; }
        bool isReleasing() const noexcept { return stage == Stage::Release; }
        Stage getStage() const noexcept { return stage; }
        float getValue() const noexcept { return value; }

        float next() noexcept
        {
            switch (stage)
            {
                case Stage::Idle:
                    return 0.0f;

                case Stage::Attack:
                case Stage::Decay:
                case Stage::Release:
                    value = overshoot + (value - overshoot) * rate;
                    if ((end >= start) ? value >= end - 1.0e-6f : value <= end + 1.0e-6f)
                        finishSegment();
                    return value;

                case Stage::Hold:
                    if (--holdSamples <= 0)
                        beginSegment (Stage::Decay, settings.sustain);
                    return value;

                case Stage::Sustain:
                    value += (settings.sustain - value) * sustainGlide;
                    return value;
            }
            return value;
        }

        float advance (int numSamples) noexcept
        {
            for (int i = 0; i < numSamples; ++i)
                next();
            return value;
        }

    private:
        void beginSegment (Stage s, float target) noexcept
        {
            stage = s;
            forcedRelease = false;
            start = value;
            end = target;
            overshoot = end + (end - start) / (std::exp (shape) - 1.0f);
            segmentShape = shape;
            updateRate();
            if (std::abs (end - start) < 1.0e-6f)
                finishSegment();
        }

        void finishSegment() noexcept
        {
            value = end;
            if (stage == Stage::Attack)
            {
                stage = Stage::Hold;
                holdSamples = static_cast<int> (settings.holdMs * samplesPerMs);
                if (holdSamples <= 0)
                    beginSegment (Stage::Decay, settings.sustain);
            }
            else if (stage == Stage::Decay)
                stage = Stage::Sustain;
            else if (stage == Stage::Release)
                stage = Stage::Idle;
        }

        // Called every sub-block too, so modulating a stage time takes effect mid-segment.
        void updateRate() noexcept
        {
            if (forcedRelease)
                return;
            const float ms = stage == Stage::Attack ? settings.attackMs
                           : stage == Stage::Decay  ? settings.decayMs : settings.releaseMs;
            rate = std::exp (-segmentShape / std::max (1.0f, ms * samplesPerMs));
        }

        Settings settings { 2.0f, 0.0f, 200.0f, 0.8f, 150.0f, 0.6f };
        Stage stage = Stage::Idle;
        float samplesPerMs = 48.0f, shape = 3.6f, segmentShape = 3.6f, sustainGlide = 0.004f;
        float value = 0.0f, start = 0.0f, end = 0.0f, overshoot = 0.0f, rate = 0.0f;
        int holdSamples = 0;
        bool forcedRelease = false;
    };
}
