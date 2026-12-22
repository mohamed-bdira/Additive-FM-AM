#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "CortexiaLookAndFeel.h"
#include "ModDragOverlay.h"
#include "MsegEditor.h"
#include "NeuralVisualizer.h"
#include "PartialEditor.h"
#include "PluginProcessor.h"

namespace cortexia::ui
{
    // Drop-down bound to a choice or integer parameter
    class ParamChoice final : public juce::ComboBox
    {
    public:
        ParamChoice (CortexiaAudioProcessor&, int paramIndex);
    private:
        std::unique_ptr<juce::ComboBoxParameterAttachment> attachment;
    };

    class ParamToggle final : public juce::ToggleButton
    {
    public:
        ParamToggle (CortexiaAudioProcessor&, int paramIndex, const juce::String& label, const juce::Colour&);
    private:
        std::unique_ptr<juce::ButtonParameterAttachment> attachment;
    };

    class Panel : public juce::Component
    {
    public:
        explicit Panel (CortexiaAudioProcessor& p) : processor (p) {}
        void paint (juce::Graphics&) override;

    protected:
        ModKnob& addKnob (int param, const juce::String& label, const juce::Colour&);
        static void layoutRow (juce::Rectangle<int>, std::initializer_list<juce::Component*>);

        CortexiaAudioProcessor& processor;
        juce::OwnedArray<ModKnob> knobs;
    };

    // Square button showing a curved arrow, pointing back (undo) or forward (redo)
    class ArrowButton final : public juce::Button
    {
    public:
        ArrowButton (const juce::String& title, bool pointsBack) : Button (title), back (pointsBack) {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
    private:
        const bool back;
    };

    // Pops up from the header: how far to go, what to keep, and the button itself, which stays
    // under the mouse so you can keep pressing it.
    class RandomizePanel final : public juce::Component
    {
    public:
        explicit RandomizePanel (CortexiaAudioProcessor&);
        void paint (juce::Graphics&) override;
        void resized() override;
    private:
        CortexiaAudioProcessor& processor;
        juce::TextButton go { "Randomize" };
        juce::Slider amount;
        juce::OwnedArray<juce::ToggleButton> keep;
    };

    // One theme as a specimen: its two engine waves on its own ground, labelled in its own ink.
    class ThemeSlide final : public juce::Button
    {
    public:
        explicit ThemeSlide (int index);
        void paintButton (juce::Graphics&, bool over, bool down) override;
    private:
        const Theme& theme;
    };

    class ThemePanel final : public juce::Component
    {
    public:
        explicit ThemePanel (std::function<void (int)> onPick);
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;       // up and down try the next one
    private:
        juce::OwnedArray<ThemeSlide> slides;
    };

    // A disc in the two engine colours, so it always shows the theme in use
    class ThemeButton final : public juce::Button
    {
    public:
        ThemeButton() : Button ("Theme") {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
    };

    class HeaderPanel final : public Panel, private juce::Timer
    {
    public:
        explicit HeaderPanel (CortexiaAudioProcessor&);
        ~HeaderPanel() override { stopTimer(); }
        void paint (juce::Graphics&) override;
        void resized() override;
        void setReadout (int voices, float cpu);
        std::function<void()> onBrowse;
        std::function<void (int)> onTheme;
    private:
        void timerCallback() override;
        juce::Component* getEditor();
        void showSaveDialog();
        juce::TextButton previous { "<" }, next { ">" }, name, save { "Save" }, random { "Random" }, panic { "Panic" };
        ArrowButton undo { "Undo", true }, redo { "Redo", false };
        juce::TextButton slotA { "A" }, slotB { "B" }, copy;
        ParamChoice quality, polyphony;
        ParamToggle mpe;
        ThemeButton themes;
        ModKnob &glide, &bend, &pan, &master;
        int voices = 0;
        float cpu = 0.0f;
    };

    class EngineAPanel final : public Panel
    {
    public:
        explicit EngineAPanel (CortexiaAudioProcessor&);
        void resized() override;
    private:
        void showShapeMenu();
        ParamToggle power;
        juce::TextButton harmonics { "Harmonics" }, morph { "Morph to" }, curve { "Filter curve" }, shapes { "Shape" };
        PartialEditor editor;
    };

    class HubPanel final : public Panel
    {
    public:
        explicit HubPanel (CortexiaAudioProcessor&);
        void resized() override;
        NeuralVisualizer visualizer;
    private:
        ParamChoice mixMode;
        juce::TextButton capture;
    };

    class WavetableView final : public juce::Component, private juce::Timer
    {
    public:
        explicit WavetableView (CortexiaAudioProcessor&);
        ~WavetableView() override { stopTimer(); }
        void paint (juce::Graphics&) override;
    private:
        void timerCallback() override;
        CortexiaAudioProcessor& processor;
        std::vector<std::vector<float>> frames;      // decimated for display
        int shownRevision = -1;
        float shownPosition = -1.0f;
    };

    class EngineBPanel final : public Panel, private juce::Timer
    {
    public:
        explicit EngineBPanel (CortexiaAudioProcessor&);
        ~EngineBPanel() override { stopTimer(); }
        void resized() override;
        void refreshTables();               // re-reads the folder of saved tables
        std::function<void()> onEdit;
    private:
        static constexpr int kFirstFile = 100, kLoad = 10000;       // menu ids; factory tables start at 1
        void loadFile (const juce::File&);
        juce::Array<juce::File> files;
        juce::TextButton edit { "Edit" };
        void timerCallback() override;
        void chooseFile();
        ParamToggle power;
        juce::ComboBox tables;
        WavetableView view;
        ParamChoice warpMode;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::String shownName;
    };

    // Magnitude response of filter 1 at its current settings
    class FilterCurve final : public juce::Component, private juce::Timer
    {
    public:
        explicit FilterCurve (CortexiaAudioProcessor&);
        ~FilterCurve() override { stopTimer(); }
        void paint (juce::Graphics&) override;
        void refresh();
    private:
        void timerCallback() override { refresh(); }
        CortexiaAudioProcessor& processor;
        std::array<float, 4> shown {};
    };

    // The two plain sources beside the engines
    class SourcePanel final : public Panel
    {
    public:
        explicit SourcePanel (CortexiaAudioProcessor&);
        void paint (juce::Graphics&) override;
        void resized() override;
    private:
        ParamChoice shape, octave;
        ParamToggle direct;
    };

    class FilterPanel final : public Panel
    {
    public:
        explicit FilterPanel (CortexiaAudioProcessor&);
        void paint (juce::Graphics&) override;
        void resized() override;
    private:
        ParamToggle power1, power2;
        ParamChoice type, scale, routing;
        FilterCurve response;
        void showType (int);
        std::unique_ptr<juce::ParameterAttachment> typeWatch;
    };

    class MacroPanel final : public Panel, private juce::Timer
    {
    public:
        explicit MacroPanel (CortexiaAudioProcessor&);
        ~MacroPanel() override { stopTimer(); }
        void resized() override;
    private:
        void timerCallback() override;
        void rename (int macro);
        juce::OwnedArray<ModSourcePill> pills;
    };

    // Envelopes / LFOs / Matrix / Effects, with every other modulation source kept in reach above
    class DeckPanel final : public Panel
    {
    public:
        explicit DeckPanel (CortexiaAudioProcessor&);
        void resized() override;
        void showPage (int);
    private:
        juce::OwnedArray<juce::TextButton> tabs;
        juce::OwnedArray<ModSourcePill> pills;
        juce::OwnedArray<juce::Component> pages;
    };
}
