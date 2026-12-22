#pragma once
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <memory>
#include <vector>
#include "DSP/Core/DspConstants.h"
#include "WavetableReader.h"

namespace cortexia
{
    // Immutable band-limited wavetable: 10 octave mips, each holding every frame. Built off the
    // audio thread, then only read.
    class MipmapWavetable
    {
    public:
        static constexpr int kStride = kWavetableSize + 4;   // 1 guard sample before, 3 after

        // samples holds numFrames consecutive cycles of kWavetableSize samples.
        MipmapWavetable (const float* samples, int numFramesToUse);

        // One pointer per frame. Where reuse[f] >= 0, frame f is copied ready-made from that frame of
        // previous, which makes editing one frame of a long table quick.
        MipmapWavetable (const std::vector<const float*>& frames, const MipmapWavetable* previous, const std::vector<int>& reuse);

        int getNumFrames() const noexcept { return numFrames; }

        // Points at phase 0 of frame 0; frames are kStride apart and [-1, kWavetableSize + 2] is readable.
        const float* getMip (int mip) const noexcept
        {
            return data.data() + static_cast<size_t> (mip) * static_cast<size_t> (numFrames * kStride) + 1;
        }

        static constexpr int harmonicsInMip (int mip) noexcept { return (kWavetableSize / 2) >> mip; }

        // Picks the richest mip whose top harmonic cannot fold back below 20 kHz. With oversampling
        // the headroom above 20 kHz is large, so nothing audible is lost.
        static int selectMip (float f0, float renderRate) noexcept
        {
            const float limit = std::max (renderRate * 0.5f, renderRate - 20000.0f);
            int mip = 0;
            while (mip < kWavetableMips - 1 && static_cast<float> (harmonicsInMip (mip)) * f0 > limit)
                ++mip;
            return mip;
        }

        // Catmull-Rom (cubic Hermite) read at a phase in [0, 1).
        static float read (const float* frame, float phase) noexcept
        {
            const float x = phase * static_cast<float> (kWavetableSize);
            const int i = static_cast<int> (x);
            const float f = x - static_cast<float> (i);
            const float a = frame[i - 1], b = frame[i], c = frame[i + 1], d = frame[i + 2];
            return b + 0.5f * f * (c - a + f * (2.0f * a - 5.0f * b + 4.0f * c - d + f * (3.0f * (b - c) + d - a)));
        }

    private:
        const float* row (int mip, int frame) const noexcept { return data.data() + static_cast<size_t> (mip * numFrames + frame) * static_cast<size_t> (kStride); }
        float* row (int mip, int frame) noexcept { return data.data() + static_cast<size_t> (mip * numFrames + frame) * static_cast<size_t> (kStride); }

        int numFrames;
        std::vector<float> data;
    };

    // Hands tables from the message thread to the audio thread without locks. The audio thread
    // publishes the table it is reading (a hazard pointer); the writer frees a retired table only
    // once it is neither current nor published.
    class WavetableSlot
    {
    public:
        void set (std::shared_ptr<const MipmapWavetable> next)
        {
            const juce::ScopedLock sl (writerLock);
            if (owned != nullptr)
                retired.push_back (std::move (owned));
            owned = std::move (next);
            current.store (owned.get());
            collectGarbageLocked();
        }

        std::shared_ptr<const MipmapWavetable> get() const
        {
            const juce::ScopedLock sl (writerLock);
            return owned;
        }

        void collectGarbage()
        {
            const juce::ScopedLock sl (writerLock);
            collectGarbageLocked();
        }

        // Audio thread, once per block. The result stays valid until the next call.
        const MipmapWavetable* acquire() noexcept
        {
            const MipmapWavetable* t = current.load();
            for (;;)
            {
                inUse.store (t);
                const auto* check = current.load();
                if (check == t)
                    return t;
                t = check;
            }
        }

    private:
        void collectGarbageLocked()
        {
            const auto* busy = inUse.load();
            std::erase_if (retired, [busy] (const auto& t) { return t.get() != busy; });
        }

        mutable juce::CriticalSection writerLock;
        std::shared_ptr<const MipmapWavetable> owned;
        std::vector<std::shared_ptr<const MipmapWavetable>> retired;
        std::atomic<const MipmapWavetable*> current { nullptr }, inUse { nullptr };
    };
}
