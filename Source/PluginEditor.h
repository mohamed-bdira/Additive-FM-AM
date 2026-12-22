#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_opengl/juce_opengl.h>
#include "PluginProcessor.h"
#include "UI/Panels.h"
#include "UI/PresetBrowser.h"
#include "UI/WavetableEditor.h"

class CortexiaAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                           public juce::DragAndDropContainer,
                                           private juce::Timer
{
public:
    static constexpr int kWidth = 1280, kHeight = 800;

    explicit CortexiaAudioProcessorEditor (CortexiaAudioProcessor&);
    ~CortexiaAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void focusLost (FocusChangeType) override;

    void dragOperationStarted (const juce::DragAndDropTarget::SourceDetails&) override;
    void dragOperationEnded (const juce::DragAndDropTarget::SourceDetails&) override;

    cortexia::ui::DeckPanel& getDeck() noexcept { return deck; }
    cortexia::ui::PresetBrowser& getBrowser() noexcept { return browser; }
    cortexia::ui::WavetableEditor& getWavetableEditor() noexcept { return wavetableEditor; }
    cortexia::ui::HeaderPanel& getHeader() noexcept { return header; }
    cortexia::ui::NeuralVisualizer& getVisualizer() noexcept { return hub.visualizer; }

private:
    void timerCallback() override;
    void releaseTypedNotes();
    void followTheme();

    CortexiaAudioProcessor& processor;
    int shownTheme = (cortexia::ui::theme::load(), cortexia::ui::theme::current());     // before anything takes a colour
    cortexia::ui::CortexiaLookAndFeel lookAndFeel;
    juce::OpenGLContext openGl;

    juce::Component content;    // laid out at 1280 x 800, scaled to fit the window
    cortexia::ui::HeaderPanel header;
    cortexia::ui::EngineAPanel engineA;
    cortexia::ui::HubPanel hub;
    cortexia::ui::EngineBPanel engineB;
    cortexia::ui::SourcePanel sources;
    cortexia::ui::FilterPanel filters;
    cortexia::ui::MacroPanel macros;
    cortexia::ui::DeckPanel deck;
    cortexia::ui::WavetableEditor wavetableEditor;
    cortexia::ui::PresetBrowser browser;
    cortexia::ui::ModDragOverlay overlay { content };
    juce::TooltipWindow tooltips { this, 600 };

    // Computer keyboard playing: note number per held key, -1 when up
    std::array<int, 17> typedNotes;
    int typingOctave = 4;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CortexiaAudioProcessorEditor)
};
