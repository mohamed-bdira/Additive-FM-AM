#pragma once
#include <memory>
#include <vector>
#include "DSP/Core/DspConstants.h"

// What the wavetable editor does to a table. Nothing here keeps state: frames go in, new frames come out.
namespace cortexia::wavetables
{
    // One cycle of kWavetableSize samples, never changed once it is in a table
    using Frame = std::shared_ptr<const std::vector<float>>;
    using Frames = std::vector<Frame>;

    Frame makeFrame (std::vector<float> samples);
    Frames split (const std::vector<float>& consecutiveCycles);    // at least one frame, the last one padded
    std::vector<float> join (const Frames&);

    // Sine amplitudes and phases (radians); index 0 is the fundamental
    struct Harmonics
    {
        static constexpr int kCount = kWavetableSize / 2 - 1;
        std::vector<float> amps = std::vector<float> (static_cast<size_t> (kCount), 0.0f);
        std::vector<float> phases = std::vector<float> (static_cast<size_t> (kCount), 0.0f);
    };
    Harmonics analyse (const std::vector<float>& frame);
    std::vector<float> synthesise (const Harmonics&);              // scaled down if it would pass +-1

    enum class Shape { Sine, Triangle, Saw, Square, Pulse, Count };
    std::vector<float> makeShape (Shape);

    std::vector<float> normalise (std::vector<float>);             // peak to 1; silence stays silent
    std::vector<float> soften (const std::vector<float>&);         // rolls off the upper harmonics
    std::vector<float> invert (std::vector<float>);
    std::vector<float> alignToFundamental (const std::vector<float>&);    // starts where its fundamental does

    // Harmonic by harmonic, so nothing cancels on the way as it does in a crossfade
    std::vector<float> morph (const std::vector<float>& a, const std::vector<float>& b, float amount);
    // The same journey in a different number of steps. The first and last frame stay.
    Frames spread (const Frames&, int numFrames);

    // Consecutive cycles picked evenly along a recorded note, in step with its pitch. Empty if there is none.
    std::vector<float> framesFromRecording (const float* samples, int numSamples, double sampleRate, int maxFrames);
}
