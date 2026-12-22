#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

// Fast approximations for the audio thread. All are branch-free so loops over them vectorise.
namespace cortexia::math
{
    inline constexpr float kPi = 3.14159265358979323846f;
    inline constexpr float kTwoPi = 2.0f * kPi;

    // The build uses -ffast-math, which lets the compiler delete std::isfinite(). Test the bits.
    inline bool isFinite (float x) noexcept
    {
        return (std::bit_cast<std::uint32_t> (x) & 0x7f800000u) != 0x7f800000u;
    }

    // Pade tanh, clamped where it reaches +-1. Max error about 2.4e-2 near |x| = 1.6, exact slope at 0.
    inline float fastTanh (float x) noexcept
    {
        x = std::clamp (x, -3.0f, 3.0f);
        const float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    // sin (2*pi*cycles) for any cycle count. Max error below 1e-6 near zero cycles.
    inline float sinCycles (float cycles) noexcept
    {
        float t = cycles - std::floor (cycles + 0.5f);              // [-0.5, 0.5]
        const float a = std::abs (t);
        t = std::copysign (std::min (a, 0.5f - a), t);              // fold to [-0.25, 0.25]
        const float x = t * kTwoPi;
        const float x2 = x * x;
        return x * (1.0f + x2 * (-1.66666666e-1f + x2 * (8.33333072e-3f + x2 * (-1.98408328e-4f
                   + x2 * (2.75239711e-6f + x2 * -2.38683465e-8f)))));
    }

    inline float cosCycles (float cycles) noexcept { return sinCycles (cycles + 0.25f); }

    // 2^x, relative error below 1e-5 over the usable float range.
    inline float pow2 (float x) noexcept
    {
        x = std::clamp (x, -120.0f, 120.0f);
        const float fi = std::floor (x);
        const float f = x - fi;
        const float m = 1.0f + f * (0.693147180f + f * (0.240226507f + f * (0.0555041087f
                           + f * (0.00961812911f + f * (0.00133335581f + f * 0.000154035304f)))));
        return m * std::bit_cast<float> ((static_cast<std::int32_t> (fi) + 127) << 23);
    }

    // log2 (x) for x > 0, error below 2e-5.
    inline float log2 (float x) noexcept
    {
        const auto bits = std::bit_cast<std::uint32_t> (x);
        const float e = static_cast<float> (static_cast<std::int32_t> (bits >> 23) - 127);
        const float m = std::bit_cast<float> ((bits & 0x007fffffu) | 0x3f800000u);
        const float t = (m - 1.0f) / (m + 1.0f);
        const float t2 = t * t;
        return e + t * (2.88539129f + t2 * (0.961588f + t2 * (0.5958f + t2 * 0.32f)));
    }

    inline float dbToGain (float db) noexcept { return pow2 (db * 0.166096405f); }

    inline float semitonesToRatio (float semis) noexcept { return pow2 (semis * (1.0f / 12.0f)); }

    inline float midiToHz (float note) noexcept { return 440.0f * pow2 ((note - 69.0f) * (1.0f / 12.0f)); }

    inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }
}
