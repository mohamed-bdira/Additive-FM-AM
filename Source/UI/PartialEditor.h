#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace cortexia::ui
{
    // Draws Engine A's 512 partial amplitudes, the shape they morph to, or the spectral filter curve. Drag to draw,
    // right-drag to restore (1/k for partials, flat for the curve).
    class PartialEditor final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
    {
    public:
        enum class View { Harmonics, MorphTarget, FilterCurve };

        explicit PartialEditor (CortexiaAudioProcessor&);
        ~PartialEditor() override { stopTimer(); }

        void setView (View);
        void setShape (const std::function<float (int k)>&);    // fills whichever shape is shown, k from 1
        View getView() const noexcept { return view; }

        // Audio files: dropped here, or picked in a file chooser
        void importAudio (const juce::File&);
        void chooseAudio();
        bool isInterestedInFileDrag (const juce::StringArray&) override;
        void fileDragEnter (const juce::StringArray&, int, int) override { fileOver = true; repaint(); }
        void fileDragExit (const juce::StringArray&) override { fileOver = false; repaint(); }
        void filesDropped (const juce::StringArray&, int, int) override;

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;

        // Partials are squeezed towards the right so the audible low ones get most of the width.
        static float partialToX (float k) noexcept;    // k is 1-based and may be fractional; 0..1
        static float xToPartial (float x) noexcept;

    private:
        void timerCallback() override;
        const std::array<std::atomic<float>, kMaxPartials>& shape (bool morph) const noexcept { return morph ? processor.state.morphAmps : processor.state.partialAmps; }
        void setAmp (int index, float) noexcept;
        void drawTo (juce::Point<float> from, juce::Point<float> to, bool restore);
        void paintHarmonics (juce::Graphics&);
        void paintCurve (juce::Graphics&);

        CortexiaAudioProcessor& processor;
        View view = View::Harmonics;
        juce::Point<float> last;
        int hovered = -1;
        size_t shownHash = 0;
        bool fileOver = false;
        juce::String message;       // what the last import heard, until the next edit
        std::unique_ptr<juce::FileChooser> chooser;
    };
}
