#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace cortexia::ui
{
    // The hub: partial bars at the back, the live waveform in front, and its recent past receding
    // between them. Painted through the editor's OpenGL context, once per display refresh.
    class NeuralVisualizer final : public juce::Component
    {
    public:
        explicit NeuralVisualizer (CortexiaAudioProcessor&);
        void paint (juce::Graphics&) override;
        void update();                     // pulls the newest snapshot; also called by tests

        const VisualSnapshot& getSnapshot() const noexcept { return latest; }

    private:
        static constexpr int kTraces = 22, kPoints = 128, kBars = 96;
        using Trace = std::array<float, kPoints>;

        CortexiaAudioProcessor& processor;
        VisualSnapshot latest;
        std::array<Trace, kTraces> history {};     // ring, newest at head
        int head = 0, idleFrames = 1000;
        float autoGain = 1.0f;
        std::array<float, kBars> bars {};
        juce::VBlankAttachment vblank;
    };
}
