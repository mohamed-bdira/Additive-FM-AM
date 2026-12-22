#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include "DSP/Core/DspConstants.h"

namespace cortexia
{
    struct VisualSnapshot
    {
        std::array<float, 256> timeWaveform {};              // two cycles of the latest note
        std::array<float, kMaxPartials> partialMags {};      // after warps, scaled by the amp envelope
        int activeVoices = 0;
        float cpuLoadPercent = 0.0f;
    };

    // Single producer (audio thread), single consumer (UI). Full means the UI is behind: drop.
    class VisualizationFifo
    {
    public:
        static constexpr int kCapacity = 8;

        void push (const VisualSnapshot& snapshot) noexcept
        {
            const auto scope = fifo.write (1);
            if (scope.blockSize1 > 0)
                buffer[static_cast<size_t> (scope.startIndex1)] = snapshot;
        }

        bool popLatest (VisualSnapshot& dest) noexcept
        {
            const int ready = fifo.getNumReady();
            if (ready <= 0)
                return false;
            const auto scope = fifo.read (ready);
            if (scope.blockSize2 > 0)
                dest = buffer[static_cast<size_t> (scope.startIndex2 + scope.blockSize2 - 1)];
            else if (scope.blockSize1 > 0)
                dest = buffer[static_cast<size_t> (scope.startIndex1 + scope.blockSize1 - 1)];
            return true;
        }

    private:
        juce::AbstractFifo fifo { kCapacity };
        std::array<VisualSnapshot, kCapacity> buffer {};
    };
}
