#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace cortexia::ui
{
    // Node editor for one MSEG. Drag nodes; double-click to add or remove one; drag a segment up or
    // down to bend it. Shift snaps to the grid.
    class MsegEditor final : public juce::Component, private juce::Timer
    {
    public:
        explicit MsegEditor (CortexiaAudioProcessor&);
        ~MsegEditor() override { stopTimer(); }

        void setIndex (int);
        int getIndex() const noexcept { return index; }
        void setShape (MsegShape);

        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

    private:
        void timerCallback() override;
        void commit();
        juce::Rectangle<float> plot() const;
        juce::Point<float> toScreen (float time, float value) const;
        int nodeAt (juce::Point<float>) const;
        int segmentAt (juce::Point<float>) const;

        CortexiaAudioProcessor& processor;
        int index = 0, node = -1, segment = -1;
        bool dragging = false;
        float dragTension = 0.0f;
        MsegShape shape;
    };
}
