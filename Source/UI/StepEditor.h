#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace cortexia::ui
{
    // The arpeggiator's pattern: a bar per step for its level, and a lane below for its transpose.
    // Drag across either to draw. Double-click puts a step back to normal.
    class StepEditor final : public juce::Component, private juce::Timer
    {
    public:
        explicit StepEditor (CortexiaAudioProcessor&);
        ~StepEditor() override { stopTimer(); }

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;
        float laneTop() const noexcept { return static_cast<float> (getHeight()) * 0.62f; }
        float stepWidth() const noexcept { return static_cast<float> (getWidth()) / static_cast<float> (kArpSteps); }
        int stepAt (float x) const noexcept { return juce::jlimit (0, kArpSteps - 1, static_cast<int> (x / stepWidth())); }

        CortexiaAudioProcessor& processor;
        bool editingTranspose = false;
        juce::Point<float> last;
        size_t shownHash = 0;
    };
}
