#pragma once
#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include "DSP/Core/DspConstants.h"
#include "DSP/Core/MathApprox.h"

namespace cortexia
{
    struct MsegNode
    {
        float time = 0.0f;          // 0..1 across the cycle
        float value = 0.0f;         // 0..1
        float curveTension = 0.0f;  // -1..1, bend of the segment that starts at this node
        bool operator== (const MsegNode& o) const noexcept
        {
            return juce::exactlyEqual (time, o.time) && juce::exactlyEqual (value, o.value)
                && juce::exactlyEqual (curveTension, o.curveTension);
        }
    };

    // Editable shape. Lives on the message thread; the audio thread only ever sees the MsegTable.
    struct MsegShape
    {
        static constexpr size_t kMaxNodes = 64;
        std::vector<MsegNode> nodes;

        static MsegShape triangle() { return { { { 0.0f, 0.0f, 0.0f }, { 0.5f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } } }; }
        static MsegShape sine()     { return { { { 0.0f, 0.5f, -0.211f }, { 0.25f, 1.0f, 0.211f }, { 0.5f, 0.5f, -0.211f },
                                                 { 0.75f, 0.0f, 0.211f }, { 1.0f, 0.5f, 0.0f } } }; }
        static MsegShape sawDown()  { return { { { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } } }; }
        static MsegShape sawUp()    { return { { { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 0.0f } } }; }
        static MsegShape square()   { return { { { 0.0f, 1.0f, 0.0f }, { 0.5f, 1.0f, 0.0f }, { 0.5f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } } }; }
        static MsegShape pluck()    { return { { { 0.0f, 1.0f, -0.7f }, { 1.0f, 0.0f, 0.0f } } }; }

        // Enforces the invariants the renderer relies on: 2..64 sorted, finite, clamped nodes
        // with the first at time 0 and the last at time 1.
        void sanitise()
        {
            for (auto& n : nodes)
            {
                n.time = math::isFinite (n.time) ? std::clamp (n.time, 0.0f, 1.0f) : 0.0f;
                n.value = math::isFinite (n.value) ? std::clamp (n.value, 0.0f, 1.0f) : 0.0f;
                n.curveTension = math::isFinite (n.curveTension) ? std::clamp (n.curveTension, -1.0f, 1.0f) : 0.0f;
            }
            if (nodes.size() > kMaxNodes)
                nodes.resize (kMaxNodes);
            if (nodes.size() < 2)
                *this = triangle();
            std::stable_sort (nodes.begin(), nodes.end(), [] (auto& a, auto& b) { return a.time < b.time; });
            nodes.front().time = 0.0f;
            nodes.back().time = 1.0f;
        }

        // tension 0 is a line; the sign picks which way the exponential bows.
        static float bend (float t, float tension) noexcept
        {
            if (std::abs (tension) < 1.0e-3f)
                return t;
            const float k = tension * 8.0f;
            return (std::exp (k * t) - 1.0f) / (std::exp (k) - 1.0f);
        }

        float evaluate (float t) const noexcept
        {
            size_t i = 0;
            while (i + 2 < nodes.size() && t >= nodes[i + 1].time)
                ++i;
            const auto& a = nodes[i];
            const auto& b = nodes[i + 1];
            const float len = b.time - a.time;
            if (len <= 1.0e-6f)
                return b.value;
            return math::lerp (a.value, b.value, bend (std::clamp ((t - a.time) / len, 0.0f, 1.0f), a.curveTension));
        }
    };

    // Rendered shape shared with the audio thread. Relaxed atomics compile to plain loads.
    class MsegTable
    {
    public:
        MsegTable() { render (MsegShape::triangle()); }

        void render (const MsegShape& shape) noexcept
        {
            for (int i = 0; i <= kMsegLutSize; ++i)
                lut[static_cast<size_t> (i)].store (shape.evaluate (static_cast<float> (i) / kMsegLutSize), std::memory_order_relaxed);
        }

        float lookup (float phase) const noexcept
        {
            const float p = std::clamp (phase, 0.0f, 1.0f) * kMsegLutSize;
            const int i = std::min (static_cast<int> (p), kMsegLutSize - 1);
            const float a = lut[static_cast<size_t> (i)].load (std::memory_order_relaxed);
            const float b = lut[static_cast<size_t> (i + 1)].load (std::memory_order_relaxed);
            return math::lerp (a, b, p - static_cast<float> (i));
        }

    private:
        std::array<std::atomic<float>, kMsegLutSize + 1> lut;
    };

    // Per-voice playback position over a MsegTable.
    class MsegLfo
    {
    public:
        enum Mode { Retrigger = 0, Free = 1, OneShot = 2 };

        void start (Mode m, float freePhase) noexcept { phase = m == Free ? freePhase : 0.0f; }

        float advance (const MsegTable& table, Mode m, float rateHz, float seconds) noexcept
        {
            const float out = table.lookup (phase);
            phase += rateHz * seconds;
            if (m == OneShot)
                phase = std::min (phase, 1.0f);
            else
                phase -= std::floor (phase);
            return out;
        }

        float getPhase() const noexcept { return phase; }

    private:
        float phase = 0.0f;
    };
}
