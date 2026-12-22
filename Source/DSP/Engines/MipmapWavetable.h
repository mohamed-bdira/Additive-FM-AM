#pragma once
#if defined (__AVX2__)
 #include <immintrin.h>
#endif
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <memory>
#include <vector>
#include "DSP/Core/DspConstants.h"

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

        // Adds n samples to left/right, each read at phase[i] from a blend of two adjacent frames:
        // frameOffset[i] is the lower one, frameStride leads to the upper, mix[i] is the blend.
        // Blending the four neighbours first needs only one interpolation. n is a multiple of 8.
        static void addBlended (const float* mipData, const int* frameOffset, int frameStride, const float* phase, const float* mix,
                                const float* gain, float gainL, float gainR, float* left, float* right, int n) noexcept
        {
           #if defined (__AVX2__)
            const auto size = _mm256_set1_ps (static_cast<float> (kWavetableSize)), half = _mm256_set1_ps (0.5f);
            const auto two = _mm256_set1_ps (2.0f), three = _mm256_set1_ps (3.0f), four = _mm256_set1_ps (4.0f), five = _mm256_set1_ps (5.0f);
            const auto gl = _mm256_set1_ps (gainL), gr = _mm256_set1_ps (gainR);
            alignas (32) int index[8];

            for (int i = 0; i < n; i += 8)
            {
                const auto x = _mm256_mul_ps (_mm256_loadu_ps (phase + i), size);
                const auto whole = _mm256_cvttps_epi32 (x);
                const auto f = _mm256_sub_ps (x, _mm256_cvtepi32_ps (whole));
                _mm256_store_si256 (reinterpret_cast<__m256i*> (index),
                                    _mm256_add_epi32 (whole, _mm256_loadu_si256 (reinterpret_cast<const __m256i*> (frameOffset + i))));

                const auto neighbours = [&] (int j)
                {
                    const float* lo = mipData + index[j] - 1;
                    const float* hi = mipData + index[j + 4] - 1;
                    const auto below = _mm256_insertf128_ps (_mm256_castps128_ps256 (_mm_loadu_ps (lo)), _mm_loadu_ps (hi), 1);
                    const auto above = _mm256_insertf128_ps (_mm256_castps128_ps256 (_mm_loadu_ps (lo + frameStride)), _mm_loadu_ps (hi + frameStride), 1);
                    const auto m = _mm256_insertf128_ps (_mm256_castps128_ps256 (_mm_broadcast_ss (mix + i + j)), _mm_broadcast_ss (mix + i + j + 4), 1);
                    return _mm256_fmadd_ps (_mm256_sub_ps (above, below), m, below);
                };
                const auto r0 = neighbours (0), r1 = neighbours (1), r2 = neighbours (2), r3 = neighbours (3);
                const auto t0 = _mm256_unpacklo_ps (r0, r1), t1 = _mm256_unpackhi_ps (r0, r1);
                const auto t2 = _mm256_unpacklo_ps (r2, r3), t3 = _mm256_unpackhi_ps (r2, r3);
                const auto a = _mm256_shuffle_ps (t0, t2, 0x44), b = _mm256_shuffle_ps (t0, t2, 0xee);
                const auto c = _mm256_shuffle_ps (t1, t3, 0x44), d = _mm256_shuffle_ps (t1, t3, 0xee);

                const auto cubic = _mm256_fmadd_ps (three, _mm256_sub_ps (b, c), _mm256_sub_ps (d, a));
                const auto square = _mm256_sub_ps (_mm256_fmadd_ps (four, c, _mm256_fnmadd_ps (five, b, _mm256_mul_ps (two, a))), d);
                const auto inner = _mm256_fmadd_ps (f, _mm256_fmadd_ps (f, cubic, square), _mm256_sub_ps (c, a));
                const auto v = _mm256_mul_ps (_mm256_fmadd_ps (_mm256_mul_ps (half, f), inner, b), _mm256_loadu_ps (gain + i));
                _mm256_storeu_ps (left + i, _mm256_fmadd_ps (v, gl, _mm256_loadu_ps (left + i)));
                _mm256_storeu_ps (right + i, _mm256_fmadd_ps (v, gr, _mm256_loadu_ps (right + i)));
            }
           #else
            for (int i = 0; i < n; ++i)
            {
                const float x = phase[i] * static_cast<float> (kWavetableSize);
                const int whole = static_cast<int> (x);
                const float f = x - static_cast<float> (whole);
                const float* p = mipData + frameOffset[i] + whole - 1;
                float q[4];
                for (int j = 0; j < 4; ++j)
                    q[j] = p[j] + (p[j + frameStride] - p[j]) * mix[i];
                const float v = gain[i] * (q[1] + 0.5f * f * (q[2] - q[0] + f * (2.0f * q[0] - 5.0f * q[1] + 4.0f * q[2] - q[3]
                                                                               + f * (3.0f * (q[1] - q[2]) + q[3] - q[0]))));
                left[i] += v * gainL;
                right[i] += v * gainR;
            }
           #endif
        }

    private:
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
