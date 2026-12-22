#pragma once
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include "DSP/Core/DspConstants.h"
#include "State/ParameterIDs.h"

namespace cortexia
{
    // Serialised by name (see kModSourceNames), so entries may be appended but not renamed.
    enum class ModSource : std::uint8_t
    {
        None, Env1, Env2, Env3, Lfo1, Lfo2, Lfo3, Lfo4,
        Macro1, Macro2, Macro3, Macro4, Macro5, Macro6, Macro7, Macro8,
        Velocity, ModWheel, Aftertouch,
        Count
    };

    inline constexpr int kNumModSources = static_cast<int> (ModSource::Count);
    inline constexpr std::array<const char*, kNumModSources> kModSourceNames {
        "None", "Env1", "Env2", "Env3", "Lfo1", "Lfo2", "Lfo3", "Lfo4",
        "Macro1", "Macro2", "Macro3", "Macro4", "Macro5", "Macro6", "Macro7", "Macro8",
        "Velocity", "ModWheel", "Aftertouch" };

    struct ModSlot
    {
        ModSource source = ModSource::None;
        bool bipolar = false;
        std::int16_t dest = -1;    // params::Index
        float depth = 0.0f;        // -1..1 of the destination's full range

        bool isActive() const noexcept
        {
            return source != ModSource::None && dest >= 0 && dest < params::kCount && ! juce::exactlyEqual (depth, 0.0f);
        }
        bool operator== (const ModSlot& o) const noexcept
        {
            return source == o.source && bipolar == o.bipolar && dest == o.dest && juce::exactlyEqual (depth, o.depth);
        }
    };

    using ModSourceValues = std::array<float, kNumModSources>;

    // Each slot is one 64-bit atomic, so the audio thread can never see half of an edit.
    class ModulationMatrix
    {
    public:
        static_assert (sizeof (ModSlot) == sizeof (std::uint64_t));

        ModulationMatrix() { clear(); }

        void setSlot (int index, ModSlot s) noexcept
        {
            if (s.dest >= 0 && (s.dest >= params::kCount || ! params::isModulatable (s.dest)))
                s.dest = -1;
            s.depth = math::isFinite (s.depth) ? std::clamp (s.depth, -1.0f, 1.0f) : 0.0f;
            slots[static_cast<size_t> (index)].store (pack (s), std::memory_order_relaxed);
        }

        ModSlot getSlot (int index) const noexcept
        {
            return unpack (slots[static_cast<size_t> (index)].load (std::memory_order_relaxed));
        }

        void clear() noexcept
        {
            for (int i = 0; i < kMaxModSlots; ++i)
                setSlot (i, {});
        }

        // Finds the slot already linking the pair, or the first empty one. -1 when the matrix is full.
        int findOrAllocate (ModSource source, int dest) const noexcept
        {
            int empty = -1;
            for (int i = 0; i < kMaxModSlots; ++i)
            {
                const auto s = getSlot (i);
                if (s.source == source && s.dest == dest)
                    return i;
                if (empty < 0 && (s.source == ModSource::None || s.dest < 0))
                    empty = i;
            }
            return empty;
        }

        // Compact copy of the active slots, taken once per block on the audio thread.
        struct Active
        {
            std::array<ModSlot, kMaxModSlots> slots {};
            int count = 0;

            // values[] holds real units on entry and exit. The sum runs in each parameter's
            // normalised domain: identical to Base + sum (Source * Depth * Range) for linear
            // parameters, and musically even (octaves, not Hz) for logarithmic ones.
            void apply (const ModSourceValues& sources, std::array<float, params::kCount>& values) const noexcept
            {
                std::array<float, kMaxModSlots> sum;
                std::array<int, kMaxModSlots> dest;
                int numDests = 0;

                for (int i = 0; i < count; ++i)
                {
                    const auto& s = slots[static_cast<size_t> (i)];
                    float v = sources[static_cast<size_t> (s.source)];
                    if (s.bipolar)
                        v = v * 2.0f - 1.0f;

                    int d = 0;
                    while (d < numDests && dest[static_cast<size_t> (d)] != s.dest)
                        ++d;
                    if (d == numDests)
                    {
                        dest[static_cast<size_t> (d)] = s.dest;
                        sum[static_cast<size_t> (d)] = 0.0f;
                        ++numDests;
                    }
                    sum[static_cast<size_t> (d)] += v * s.depth;
                }

                for (int d = 0; d < numDests; ++d)
                {
                    const int index = dest[static_cast<size_t> (d)];
                    const auto& def = params::def (index);
                    auto& value = values[static_cast<size_t> (index)];
                    value = params::fromNormalised (def, params::toNormalised (def, value) + sum[static_cast<size_t> (d)]);
                }
            }
        };

        void collectActive (Active& out) const noexcept
        {
            out.count = 0;
            for (int i = 0; i < kMaxModSlots; ++i)
                if (const auto s = getSlot (i); s.isActive())
                    out.slots[static_cast<size_t> (out.count++)] = s;
        }

    private:
        static std::uint64_t pack (ModSlot s) noexcept
        {
            return static_cast<std::uint64_t> (s.source)
                 | (static_cast<std::uint64_t> (s.bipolar ? 1 : 0) << 8)
                 | (static_cast<std::uint64_t> (static_cast<std::uint16_t> (s.dest)) << 16)
                 | (static_cast<std::uint64_t> (std::bit_cast<std::uint32_t> (s.depth)) << 32);
        }

        static ModSlot unpack (std::uint64_t v) noexcept
        {
            ModSlot s;
            s.source = static_cast<ModSource> (v & 0xffu);
            s.bipolar = ((v >> 8) & 1u) != 0;
            s.dest = static_cast<std::int16_t> ((v >> 16) & 0xffffu);
            s.depth = std::bit_cast<float> (static_cast<std::uint32_t> (v >> 32));
            return s;
        }

        std::array<std::atomic<std::uint64_t>, kMaxModSlots> slots;
        static_assert (std::atomic<std::uint64_t>::is_always_lock_free);
    };
}
