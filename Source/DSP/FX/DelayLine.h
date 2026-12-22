#pragma once
#include <algorithm>
#include <vector>

namespace cortexia
{
    // Power-of-two ring buffer with linear-interpolated reads. Allocates only in prepare().
    class DelayLine
    {
    public:
        void prepare (int maxDelay)
        {
            size_t size = 1;
            while (size < static_cast<size_t> (maxDelay) + 4)
                size <<= 1;
            data.assign (size, 0.0f);
            mask = size - 1;
            write = 0;
        }

        void clear() noexcept { std::fill (data.begin(), data.end(), 0.0f); }

        void push (float x) noexcept
        {
            write = (write + 1) & mask;
            data[write] = x;
        }

        // 0 returns the sample just pushed.
        float read (float delay) const noexcept
        {
            const auto d = static_cast<size_t> (delay);
            const float f = delay - static_cast<float> (d);
            const float a = data[(write - d) & mask], b = data[(write - d - 1) & mask];
            return a + (b - a) * f;
        }

        float readInt (size_t delay) const noexcept { return data[(write - delay) & mask]; }

    private:
        std::vector<float> data { 0.0f };
        size_t mask = 0, write = 0;
    };
}
