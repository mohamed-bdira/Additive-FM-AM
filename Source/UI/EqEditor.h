#pragma once
#include "DSP/FX/ParametricEq.h"
#include "ModDragOverlay.h"

namespace cortexia::ui
{
    // The EQ's response with one draggable point per band: sideways for frequency, up and down for gain,
    // the mouse wheel for a bell's width. Modulation sources can be dropped on a point.
    class EqEditor final : public juce::Component, private juce::Timer
    {
    public:
        explicit EqEditor (CortexiaAudioProcessor&);
        ~EqEditor() override { stopTimer(); }

        void paint (juce::Graphics&) override;
        void resized() override;

        // One band's handle. Arrow keys move it, double-click resets it.
        class Point final : public juce::Component, public juce::DragAndDropTarget
        {
        public:
            Point (EqEditor&, int band);

            void paint (juce::Graphics&) override;
            void mouseEnter (const juce::MouseEvent&) override;
            void mouseExit (const juce::MouseEvent&) override;
            void mouseDown (const juce::MouseEvent&) override;
            void mouseDrag (const juce::MouseEvent&) override;
            void mouseUp (const juce::MouseEvent&) override;
            void mouseDoubleClick (const juce::MouseEvent&) override { resetBand(); }
            void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
            bool keyPressed (const juce::KeyPress&) override;
            void focusGained (FocusChangeType) override;
            void focusLost (FocusChangeType) override;

            bool isInterestedInDragSource (const SourceDetails&) override;
            void itemDragEnter (const SourceDetails&) override { hovering = true; repaint(); }
            void itemDragExit (const SourceDetails&) override { hovering = false; repaint(); }
            void itemDropped (const SourceDetails&) override;

        private:
            void showMenu();
            void resetBand();
            juce::RangedAudioParameter& param (int index) const;

            EqEditor& owner;
            const int band;
            bool hovering = false, dragging = false;
            juce::Point<float> grabbed;
        };

    private:
        friend class Point;
        struct BandParams { int freq, gain, q; const char* name; };     // q is -1 for the shelves
        static const std::array<BandParams, ParametricEq::kNumBands> bands;

        void timerCallback() override;
        void setActive (int band);
        void placePoints();
        juce::Rectangle<float> plot() const;
        juce::Point<float> positionOf (int band) const;

        CortexiaAudioProcessor& processor;
        std::array<float, 11> shown {};
        std::array<ModSource, ParametricEq::kNumBands> modulated {};
        int active = -1;
        juce::OwnedArray<Point> points;
    };
}
