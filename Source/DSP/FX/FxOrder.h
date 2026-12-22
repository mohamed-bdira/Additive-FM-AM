#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace cortexia
{
    enum class Fx : std::uint8_t { Distortion, Ott, Chorus, Delay, Reverb, Eq, Count };

    inline constexpr int kNumFx = static_cast<int> (Fx::Count);
    inline constexpr std::array<std::string_view, kNumFx> kFxNames { "distortion", "ott", "chorus", "delay", "reverb", "eq" };   // saved in presets

    // The order of the movable effects. Always holds each one exactly once, and fits in an atomic.
    class FxOrder
    {
    public:
        constexpr FxOrder() noexcept
        {
            for (int i = 0; i < kNumFx; ++i)
                put (i, static_cast<Fx> (i));
        }

        constexpr Fx operator[] (int position) const noexcept { return static_cast<Fx> ((packed >> (4 * position)) & 15u); }
        constexpr bool operator== (const FxOrder&) const noexcept = default;

        constexpr int positionOf (Fx fx) const noexcept
        {
            for (int i = 0; i < kNumFx; ++i)
                if ((*this)[i] == fx)
                    return i;
            return 0;
        }

        // Shifts the effects in between.
        constexpr void move (Fx fx, int to) noexcept
        {
            to = std::clamp (to, 0, kNumFx - 1);
            int at = positionOf (fx);
            for (; at < to; ++at) put (at, (*this)[at + 1]);
            for (; at > to; --at) put (at, (*this)[at - 1]);
            put (to, fx);
        }

        // Accepts any list: repeats are dropped, and effects it leaves out (a preset older than the
        // effect) go right behind the one they follow by default.
        template <typename List>
        static FxOrder fromList (const List& wanted) noexcept
        {
            std::array<Fx, kNumFx> list {};
            int n = 0;
            const auto find = [&] (Fx fx) { return static_cast<int> (std::find (list.begin(), list.begin() + n, fx) - list.begin()); };
            for (const Fx fx : wanted)
                if (static_cast<int> (fx) < kNumFx && find (fx) == n)
                    list[static_cast<size_t> (n++)] = fx;
            for (int i = 0; i < kNumFx; ++i)
                if (const auto fx = static_cast<Fx> (i); find (fx) == n)
                {
                    const int at = i == 0 ? 0 : find (static_cast<Fx> (i - 1)) + 1;
                    std::copy_backward (list.begin() + at, list.begin() + n, list.begin() + n + 1);
                    list[static_cast<size_t> (at)] = fx;
                    ++n;
                }
            FxOrder order;
            for (int i = 0; i < kNumFx; ++i)
                order.put (i, list[static_cast<size_t> (i)]);
            return order;
        }

    private:
        constexpr void put (int position, Fx fx) noexcept
        {
            packed = (packed & ~(15u << (4 * position))) | (static_cast<std::uint32_t> (fx) << (4 * position));
        }

        std::uint32_t packed = 0;
        static_assert (kNumFx <= 8);
    };
}
