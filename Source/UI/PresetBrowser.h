#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace cortexia::ui
{
    // Covers the panels under the header. Presets load as they are selected, so arrow keys audition
    // them one after another while you play.
    class PresetBrowser final : public juce::Component, private juce::ListBoxModel, private juce::Timer
    {
    public:
        explicit PresetBrowser (CortexiaAudioProcessor&);
        ~PresetBrowser() override;

        void open();
        void close();
        std::function<void()> onClose;

        void setSearch (const juce::String&);
        void setSection (int);                      // 0 = all, 1 = favourites, then the categories
        int getNumShown() const noexcept { return static_cast<int> (shown.size()); }
        void select (int row) { list.selectRow (row); }

        void paint (juce::Graphics&) override;
        void lookAndFeelChanged() override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;

    private:
        int getNumRows() override { return getNumShown(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        void selectedRowsChanged (int row) override;
        juce::String getNameForRow (int row) override;
        void timerCallback() override;

        void refresh();
        void toggleTag (const juce::String&);
        void showRowMenu (int row);
        const PresetManager::Info& info (int row) const;

        CortexiaAudioProcessor& processor;
        juce::TextEditor searchBox;
        juce::TextButton done { "Done" };
        juce::OwnedArray<juce::TextButton> sections, tags;
        juce::ListBox list;
        std::vector<int> shown;       // library indices
        juce::StringArray sectionNames;
        int section = 0;
        int justLoaded = -1;          // the click that selected this row has already loaded it
        juce::String playing;         // name of the preset the list last marked
    };
}
