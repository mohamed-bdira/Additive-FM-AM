#pragma once
#if defined (__AVX2__)
 #include <immintrin.h>
#elif defined (__aarch64__) || defined (_M_ARM64)
 #include <arm_neon.h>
#endif
#include <cstdint>
#include "DSP/Core/DspConstants.h"

// The innermost loop of Engine B, kept free of other dependencies so that each processor's version
// can be tested on its own.
namespace cortexia
{
    // The reference the vector versions are tested against, and the fallback for other processors
    inline void addBlendedPlain (const float* mipData, const int* frameOffset, int frameStride, const float* phase, const float* mix,
                                 const float* gain, float gainL, float gainR, float* left, float* right, int n) noexcept
    {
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
    }

    // Adds n samples to left/right, each read at phase[i] from a blend of two adjacent frames:
    // frameOffset[i] is the lower one, frameStride leads to the upper, mix[i] is the blend.
    // Blending the four neighbours first needs only one interpolation. n is a multiple of 8.
    inline void addBlended (const float* mipData, const int* frameOffset, int frameStride, const float* phase, const float* mix,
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
       #elif defined (__aarch64__) || defined (_M_ARM64)
        const auto two = vdupq_n_f32 (2.0f), three = vdupq_n_f32 (3.0f), four = vdupq_n_f32 (4.0f), five = vdupq_n_f32 (5.0f);
        alignas (16) std::int32_t index[4];

        for (int i = 0; i < n; i += 4)
        {
            const auto x = vmulq_n_f32 (vld1q_f32 (phase + i), static_cast<float> (kWavetableSize));
            const auto whole = vcvtq_s32_f32 (x);
            const auto f = vsubq_f32 (x, vcvtq_f32_s32 (whole));
            vst1q_s32 (index, vaddq_s32 (whole, vld1q_s32 (frameOffset + i)));

            const auto neighbours = [&] (int j)
            {
                const float* p = mipData + index[j] - 1;
                const auto below = vld1q_f32 (p);
                return vfmaq_n_f32 (below, vsubq_f32 (vld1q_f32 (p + frameStride), below), mix[i + j]);
            };
            // Four rows of a, b, c, d turned into one vector of each
            const auto r01 = vtrnq_f32 (neighbours (0), neighbours (1)), r23 = vtrnq_f32 (neighbours (2), neighbours (3));
            const auto a = vcombine_f32 (vget_low_f32 (r01.val[0]), vget_low_f32 (r23.val[0]));
            const auto b = vcombine_f32 (vget_low_f32 (r01.val[1]), vget_low_f32 (r23.val[1]));
            const auto c = vcombine_f32 (vget_high_f32 (r01.val[0]), vget_high_f32 (r23.val[0]));
            const auto d = vcombine_f32 (vget_high_f32 (r01.val[1]), vget_high_f32 (r23.val[1]));

            const auto cubic = vfmaq_f32 (vsubq_f32 (d, a), three, vsubq_f32 (b, c));
            const auto square = vsubq_f32 (vfmaq_f32 (vfmsq_f32 (vmulq_f32 (two, a), five, b), four, c), d);
            const auto inner = vfmaq_f32 (vsubq_f32 (c, a), f, vfmaq_f32 (square, f, cubic));
            const auto v = vmulq_f32 (vfmaq_f32 (b, vmulq_n_f32 (f, 0.5f), inner), vld1q_f32 (gain + i));
            vst1q_f32 (left + i, vfmaq_n_f32 (vld1q_f32 (left + i), v, gainL));
            vst1q_f32 (right + i, vfmaq_n_f32 (vld1q_f32 (right + i), v, gainR));
        }
       #else
        addBlendedPlain (mipData, frameOffset, frameStride, phase, mix, gain, gainL, gainR, left, right, n);
       #endif
    }
}
