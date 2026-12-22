#pragma once
#include "Panels.h"
#include "State/WavetableTools.h"

namespace cortexia::ui
{
    // Draws Engine B's table: the wave on the left, the same wave's harmonics on the right, all frames
    // below. The frame being edited is the one the Position knob points at, so it is also the one you hear.
    class WavetableEditor final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
    {
    public:
        explicit WavetableEditor (CortexiaAudioProcessor&);
        ~WavetableEditor() override;

        void open();
        void close();
        std::function<void (bool isOpen)> onToggle;
        std::function<void()> onSaved;

        int getNumFrames() const noexcept { return static_cast<int> (table.frames.size()); }
        int getFrame() const noexcept { return frame; }
        void selectFrame (int);

        // Each is one undo step
        void addFrame();                            // a copy of this one, right after it
        void deleteFrame();
        void moveFrame (int from, int to);
        void morphTo (int numFrames);
        void setShape (std::vector<float>, const juce::String& name);
        void process (const juce::String& name, const std::function<std::vector<float> (const std::vector<float>&)>&, bool allFrames);

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        bool isInterestedInFileDrag (const juce::StringArray&) override;
        void filesDropped (const juce::StringArray&, int, int) override;

    private:
        class WaveCanvas;
        class HarmonicCanvas;
        class FrameStrip;

        void timerCallback() override { refresh(); }
        void refresh();
        void replaceFrame (std::vector<float>);     // while drawing: the drag as a whole becomes the undo step
        void change (const juce::String& name, wavetables::Frames, int frameToShow);
        void setPosition (int index, int numFrames);
        void loadFile (const juce::File&);
        void showShapeMenu();
        void showProcessMenu();
        void showMorphMenu();
        void chooseFile();
        void saveFile();

        CortexiaAudioProcessor& processor;
        SynthState::WavetableSource table;          // as shown
        int frame = 0, shownRevision = -1;
        bool drawing = false;                       // the frame stays put even if Position is automated

        ParamToggle power;
        juce::Label name;
        juce::TextButton shape { "Shape" }, processing { "Process" }, load { "Load file" }, save { "Save as WAV" }, done { "Done" };
        juce::TextButton add { "Add" }, remove { "Delete" }, morph { "Morph" };
        std::unique_ptr<WaveCanvas> wave;
        std::unique_ptr<HarmonicCanvas> harmonics;
        std::unique_ptr<FrameStrip> strip;
        std::unique_ptr<juce::FileChooser> chooser;
    };
}
